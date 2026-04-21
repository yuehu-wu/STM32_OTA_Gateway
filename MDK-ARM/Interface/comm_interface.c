/**
 * =====================================================================
 * UART / 网络通讯驱动实现 (OTA 逻辑对齐版)
 * =====================================================================
 */

#include "comm_interface.h"
#include "stm32f1xx_hal.h"
#include "w25q64.h"
#include "wifi_module.h"
#include "iap_flash_layout.h" 
#include "iap_flags.h"   // 必须包含此头文件来操作标志位
#include "iap_image.h"
#include <string.h>
#include <stdio.h>

/* ======================== 环形缓冲区 ======================== */
#define RING_BUFFER_SIZE 2048
typedef struct {
    uint8_t buffer[RING_BUFFER_SIZE];
    volatile uint16_t head;
    volatile uint16_t tail;
} RingBuffer_t;

static RingBuffer_t g_uart_rb = {0};

/* ======================== 全局与静态变量 ======================== */
uint8_t g_ota_conn_id = 0; 
static uint8_t g_frame_buffer[512]; 

// 用于跨指令记录固件信息
static uint32_t g_ota_expect_size = 0;
static uint32_t g_ota_expect_crc = 0;

/* ======================== 工具函数 ======================== */
static uint32_t be32_load(const uint8_t *p) {
    return (uint32_t)((p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]);
}

static uint16_t le16_load(const uint8_t *p) {
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static void RingBuffer_Write(RingBuffer_t *rb, uint8_t data) {
    uint16_t next_head = (rb->head + 1) % RING_BUFFER_SIZE;
    if (next_head != rb->tail) {
        rb->buffer[rb->head] = data;
        rb->head = next_head;
    }
}

static uint8_t RingBuffer_Read(RingBuffer_t *rb, uint8_t *data) {
    if (rb->head == rb->tail) return 0;
    *data = rb->buffer[rb->tail];
    rb->tail = (rb->tail + 1) % RING_BUFFER_SIZE;
    return 1;
}

static uint16_t RingBuffer_GetCount(RingBuffer_t *rb) {
    if (rb->head >= rb->tail) return rb->head - rb->tail;
    return RING_BUFFER_SIZE - (rb->tail - rb->head);
}

static uint16_t Comm_CalcCRC16(const uint8_t *data, uint16_t length) {
    uint16_t crc = 0xFFFF;
    for (uint16_t i = 0; i < length; i++) {
        crc ^= data[i];
        for (uint8_t j = 0; j < 8; j++) {
            if (crc & 0x0001) crc = (crc >> 1) ^ 0xA001;
            else crc >>= 1;
        }
    }
    return crc;
}

/* ======================== 核心协议解析 ======================== */

void Comm_Process_OTA_Stream(void)
{
    uint16_t count = RingBuffer_GetCount(&g_uart_rb);
    if (count < 12) return;

    // 1. 找包头 BB AA
    if (g_uart_rb.buffer[g_uart_rb.tail] != 0xBB || 
        g_uart_rb.buffer[(g_uart_rb.tail + 1) % RING_BUFFER_SIZE] != 0xAA) {
        uint8_t drop;
        RingBuffer_Read(&g_uart_rb, &drop);
        return;
    }

    // 2. 读长度
    uint16_t len_idx = (g_uart_rb.tail + 4) % RING_BUFFER_SIZE;
    uint16_t len_H_idx = (g_uart_rb.tail + 5) % RING_BUFFER_SIZE;
    uint16_t total_frame_len = (uint16_t)(g_uart_rb.buffer[len_idx] | (g_uart_rb.buffer[len_H_idx] << 8));

    if (total_frame_len < 12 || total_frame_len > 512) {
        uint8_t drop; RingBuffer_Read(&g_uart_rb, &drop);
        return;
    }

    if (count < total_frame_len) return;

    // 3. 校验数据
    for (uint16_t i = 0; i < total_frame_len; i++) {
        RingBuffer_Read(&g_uart_rb, &g_frame_buffer[i]);
    }

    if (Comm_CalcCRC16(g_frame_buffer, total_frame_len - 2) != le16_load(&g_frame_buffer[total_frame_len - 2])) {
        printf("[Comm] CRC ERROR!\r\n");
        return;
    }

    uint16_t command = le16_load(&g_frame_buffer[2]);
    uint16_t payload_len = total_frame_len - 12;
    uint8_t *payload_data = &g_frame_buffer[6];

    /* ======================== OTA 业务处理 ======================== */
    switch (command) {
        case 0x0010: // OTA_BEGIN
        {
            g_ota_expect_size = be32_load(&payload_data[1]);
            g_ota_expect_crc = be32_load(&payload_data[5]);
            
            printf("[OTA] BEGIN: Size=%lu, CRC=0x%08X\r\n", g_ota_expect_size, g_ota_expect_crc);

            // 擦除 W25Q64 上的 A 区 (根据大小擦除足够块)
            uint32_t bytes_to_erase = g_ota_expect_size + IAP_IMAGE_HDR_SIZE;
            (void)IAP_Image_EraseSlot(IAP_SLOT_A, bytes_to_erase);
            
            // 写入镜像头信息到 W25Q64
            IAP_ImageHeader_t h = {0};
            h.image_size = g_ota_expect_size;
            h.image_crc32 = g_ota_expect_crc;
            (void)IAP_Image_WriteHeader(IAP_SLOT_A, &h);

            WiFi_TCP_Send(g_ota_conn_id, (uint8_t*)"ACK_START\r\n", 11);
            break;
        }

        case 0x0011: // OTA_DATA
        {
            uint32_t offset = be32_load(payload_data);
            uint8_t *fw_ptr = payload_data + 4;
            uint16_t fw_len = payload_len - 4;

            // 写入 W25Q64 (使用偏移写入)
            (void)IAP_Image_WriteData(IAP_SLOT_A, offset, fw_ptr, fw_len);
            
            WiFi_TCP_Send(g_ota_conn_id, (uint8_t*)"ACK_DATA\r\n", 10);
            break;
        }

        case 0x0012: // OTA_END
        {
            printf("[OTA] END received. Verifying W25Q64...\r\n");
            
            uint32_t sz = 0, crc = 0;
            // 校验存入 W25Q64 的固件是否完整
            if (IAP_Image_Verify(IAP_SLOT_A, &sz, &crc) == 0) {
                printf("[OTA] Verify OK! Setting Flags...\r\n");
                
                // --- 关键修复：正确写入 Bootloader 识别的标志位 ---
                IAP_Flags_t f;
                IAP_Flags_Read(&f); // 先读出当前结构
                
                f.active_slot = (uint8_t)IAP_SLOT_A; // 指定 A 区有新固件
                f.pending_copy = 1;                  // 告诉 Bootloader 开机要搬运
                f.image_size = sz;
                f.image_crc32 = crc;
                
                if (IAP_Flags_Write(&f) == 0) {
                    printf("[OTA] Flags Write Success!\r\n");
                } else {
                    printf("[OTA] ERROR: Flags Write Failed!\r\n");
                }
            } else {
                printf("[OTA] ERROR: Verification failed in W25Q64!\r\n");
            }

            WiFi_TCP_Send(g_ota_conn_id, (uint8_t*)"ACK_END\r\n", 9);
            
            printf("[OTA] System will reset in 1s...\r\n");
            HAL_Delay(1000);
            NVIC_SystemReset();
            break;
        }
    }
}

/* ======================== 外部接口 ======================== */
void Comm_UART_RxIRQ(uint8_t data) {
    RingBuffer_Write(&g_uart_rb, data);
}

Comm_Status_t Comm_Init(const Comm_Config_t *config) {
    memset(&g_uart_rb, 0, sizeof(g_uart_rb));
    return COMM_OK;
}



///**
// * =====================================================================
// * UART / 网络通讯驱动实现 (OTA 专用版)
// * =====================================================================
// */

//#include "comm_interface.h"
//#include "stm32f1xx_hal.h"
//#include "w25q64.h"
//#include "wifi_module.h"
//#include "iap_flash_layout.h" 
//#include <string.h>
//#include <stdio.h>
//#include <stdlib.h>

///* ======================== 环形缓冲区定义 ======================== */
//#define RING_BUFFER_SIZE 2048
//typedef struct {
//    uint8_t buffer[RING_BUFFER_SIZE];
//    volatile uint16_t head;
//    volatile uint16_t tail;
//} RingBuffer_t;

//static RingBuffer_t g_uart_rb = {0};

///* ======================== 全局变量 ======================== */
///* 定义全局连接 ID，用于在协议解析中回复 ACK */
//uint8_t g_ota_conn_id = 0; 

///* 暂存从环形缓冲区解析出来的一整帧 */
//static uint8_t g_frame_buffer[512]; 

///* ======================== 内部辅助函数 ======================== */

//// 大端读取 32 位 (用于解析 Python 发来的 Size 和 Offset)
//static uint32_t be32_load(const uint8_t *p) {
//    return (uint32_t)((p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]);
//}

//// 小端读取 16 位 (用于解析协议头里的 Command 和 Length)
//static uint16_t le16_load(const uint8_t *p) {
//    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
//}

//// 环形缓冲区操作
//static void RingBuffer_Write(RingBuffer_t *rb, uint8_t data) {
//    uint16_t next_head = (rb->head + 1) % RING_BUFFER_SIZE;
//    if (next_head != rb->tail) {
//        rb->buffer[rb->head] = data;
//        rb->head = next_head;
//    }
//}

//static uint8_t RingBuffer_Read(RingBuffer_t *rb, uint8_t *data) {
//    if (rb->head == rb->tail) return 0;
//    *data = rb->buffer[rb->tail];
//    rb->tail = (rb->tail + 1) % RING_BUFFER_SIZE;
//    return 1;
//}

//static uint16_t RingBuffer_GetCount(RingBuffer_t *rb) {
//    if (rb->head >= rb->tail) return rb->head - rb->tail;
//    return RING_BUFFER_SIZE - (rb->tail - rb->head);
//}

//// CRC16-MODBUS 计算
//static uint16_t Comm_CalcCRC16(const uint8_t *data, uint16_t length) {
//    uint16_t crc = 0xFFFF;
//    for (uint16_t i = 0; i < length; i++) {
//        crc ^= data[i];
//        for (uint8_t j = 0; j < 8; j++) {
//            if (crc & 0x0001) crc = (crc >> 1) ^ 0xA001;
//            else crc >>= 1;
//        }
//    }
//    return crc;
//}

///* ======================== 核心 OTA 协议状态机 ======================== */

///**
// * @brief 处理 OTA 数据流（在 Boot_Main 循环中调用）
// */
//void Comm_Process_OTA_Stream(void)
//{
//    uint16_t count;
//    uint8_t byte1, byte2, drop;
//    uint16_t total_frame_len;
//    uint16_t calc_crc, frame_crc;
//    uint16_t command, payload_len;
//    uint8_t *payload_data;

//    count = RingBuffer_GetCount(&g_uart_rb);
//    if (count < 12) return; // 协议帧最短为 12 字节

//    // 1. 寻找包头 0xBB 0xAA (对应 Python 脚本中的 0xAABB)
//    byte1 = g_uart_rb.buffer[g_uart_rb.tail];
//    byte2 = g_uart_rb.buffer[(g_uart_rb.tail + 1) % RING_BUFFER_SIZE];

//    if (byte1 != 0xBB || byte2 != 0xAA) {
//        RingBuffer_Read(&g_uart_rb, &drop); // 弹出 1 字节继续找
//        return;
//    }

//    // 2. 解析长度 (第 4,5 字节)
//    uint16_t len_idx = (g_uart_rb.tail + 4) % RING_BUFFER_SIZE;
//    uint16_t len_H_idx = (g_uart_rb.tail + 5) % RING_BUFFER_SIZE;
//    total_frame_len = (uint16_t)(g_uart_rb.buffer[len_idx] | (g_uart_rb.buffer[len_H_idx] << 8));

//    if (total_frame_len < 12 || total_frame_len > 512) {
//        RingBuffer_Read(&g_uart_rb, &drop); 
//        return;
//    }

//    if (count < total_frame_len) return; // 数据包还没收全，等待

//    // 3. 提取整帧并校验 CRC
//    for (uint16_t i = 0; i < total_frame_len; i++) {
//        RingBuffer_Read(&g_uart_rb, &g_frame_buffer[i]);
//    }

//    calc_crc = Comm_CalcCRC16(g_frame_buffer, total_frame_len - 2);
//    frame_crc = le16_load(&g_frame_buffer[total_frame_len - 2]);

//    if (calc_crc != frame_crc) {
//        printf("[Comm] CRC ERROR! Skip Frame.\r\n");
//        return;
//    }

//    // 4. 解析命令和数据内容
//    command = le16_load(&g_frame_buffer[2]);
//    payload_len = total_frame_len - 12; // 减去 6(头) + 4(保留) + 2(CRC)
//    payload_data = &g_frame_buffer[6];

//    /* ======================== 业务指令处理 ======================== */
//    switch (command) {
//        case 0x0010: // IAP_CMD_OTA_BEGIN
//        {
//            uint32_t fw_size = be32_load(&payload_data[1]); // 跳过 1 字节 slot
//            uint32_t fw_crc32 = be32_load(&payload_data[5]);
//            
//            printf("[OTA] BEGIN: Size=%lu, CRC32=0x%08X\r\n", fw_size, fw_crc32);
//            
//            // 擦除 W25Q64 A 区 (简单演示，实际应根据 fw_size 循环擦除)
//            W25Q64_SectorErase(IAP_SLOT_A_BASE);
//            W25Q64_SectorErase(IAP_SLOT_A_BASE + 4096); 
//            
//            // 重要：回复 Python 脚本
//            WiFi_TCP_Send(g_ota_conn_id, (uint8_t*)"ACK_START\r\n", 11);
//            break;
//        }

//        case 0x0011: // IAP_CMD_OTA_DATA
//        {
//            uint32_t offset = be32_load(payload_data); // 前4字节是偏移量
//            uint8_t *pure_data = payload_data + 4;     // 第5字节开始才是固件内容
//            uint16_t pure_len = payload_len - 4;

//            // 写入 W25Q64 (基地址 + 头部偏移 + 当前包偏移)
//            W25Q64_Write(IAP_SLOT_A_BASE + IAP_IMAGE_HDR_SIZE + offset, pure_data, pure_len);
//            
//            // 重要：回复 ACK 驱动 Python 发下一包
//            WiFi_TCP_Send(g_ota_conn_id, (uint8_t*)"ACK_DATA\r\n", 10);
//            break;
//        }

//        case 0x0012: // IAP_CMD_OTA_END
//        {
//            printf("[OTA] END. Writing Flags to Internal Flash...\r\n");
//            
//            // 在这里写入参数区标志 (此处为简化伪代码，需根据你的 iap_flags.c 实现)
//            // IAP_Flags_Write(...); 

//            WiFi_TCP_Send(g_ota_conn_id, (uint8_t*)"ACK_END\r\n", 9);
//            
//            printf("[OTA] Update Finished! Rebooting...\r\n");
//            HAL_Delay(1000);
//            NVIC_SystemReset();
//            break;
//        }
//        
//        default:
//            printf("[Comm] Unknown Command: 0x%04X\r\n", command);
//            break;
//    }
//}

///* ======================== 数据入口 ======================== */

///**
// * @brief 供 UART2 (WiFi) 接收中断调用的函数
// */
//void Comm_UART_RxIRQ(uint8_t data)
//{
//    RingBuffer_Write(&g_uart_rb, data);
//}

///**
// * @brief 供主循环调用的初始化函数
// */
//Comm_Status_t Comm_Init(const Comm_Config_t *config)
//{
//    g_uart_rb.head = 0;
//    g_uart_rb.tail = 0;
//    return COMM_OK;
//}



