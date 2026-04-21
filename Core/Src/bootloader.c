#include "bootloader.h"
#include "iap_flash_layout.h"
#include "iap_flags.h"
#include "iap_image.h"
#include "comm_interface.h"
#include "w25q64.h"
#include "wifi_module.h"
#include "stm32f1xx_hal.h"
#include <string.h>
#include <stdio.h>

/* ======================== 结构体与全局变量 ======================== */
typedef struct {
    uint8_t  in_ota;
    IAP_Slot_t slot;
    uint32_t expect_size;
    uint32_t expect_crc32;
    uint32_t written;
} OtaCtx_t;

static OtaCtx_t g_ota = {0};

/* 引用在 comm_interface.c 中定义的全局变量 */
extern uint8_t g_ota_conn_id;
extern uint8_t g_wifi_initialized;
extern UART_HandleTypeDef huart1;
extern UART_HandleTypeDef huart2;

/* ======================== 内部 Flash 操作 (搬运使用) ======================== */

static int flash_erase_run_region(uint32_t run_addr, uint32_t bytes)
{
    const uint32_t page_size = 1024u; 
    uint32_t pages = (bytes + page_size - 1u) / page_size;
    uint32_t page_error = 0;
    HAL_FLASH_Unlock();
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_PGERR | FLASH_FLAG_WRPERR);
    FLASH_EraseInitTypeDef erase = { .TypeErase = FLASH_TYPEERASE_PAGES, .PageAddress = run_addr, .NbPages = pages };
    if (HAL_FLASHEx_Erase(&erase, &page_error) != HAL_OK) { HAL_FLASH_Lock(); return -1; }
    HAL_FLASH_Lock();
    return 0;
}

static int flash_program_run_region(uint32_t run_addr, const uint8_t *data, uint32_t len)
{
    HAL_FLASH_Unlock();
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_PGERR | FLASH_FLAG_WRPERR);
    for (uint32_t i = 0; i < len; i += 2) {
        uint16_t half = data[i];
        if (i + 1 < len) half |= (uint16_t)data[i + 1] << 8;
        else half |= 0xFF00u;
        if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD, run_addr + i, half) != HAL_OK) { HAL_FLASH_Lock(); return -1; }
    }
    HAL_FLASH_Lock();
    return 0;
}

static int copy_slot_to_run(IAP_Slot_t slot, uint32_t run_addr, uint32_t image_size)
{
    uint8_t buf[512];
    uint32_t remaining = image_size;
    uint32_t src = (slot == IAP_SLOT_B ? IAP_SLOT_B_BASE : IAP_SLOT_A_BASE) + IAP_IMAGE_HDR_SIZE;
    uint32_t dst = run_addr;
    if (flash_erase_run_region(dst, image_size) != 0) return -1;
    while (remaining > 0) {
        uint32_t chunk = remaining > sizeof(buf) ? sizeof(buf) : remaining;
        if (W25Q64_Read(src, buf, chunk) != W25Q64_OK) return -1;
        if (flash_program_run_region(dst, buf, chunk) != 0) return -1;
        src += chunk; dst += chunk; remaining -= chunk;
    }
    return 0;
}

/* ======================== 跳转函数 ======================== */

//void Boot_JumpToApp(uint32_t app_base)
//{
//    uint32_t sp = *(volatile uint32_t *)(app_base);
//    uint32_t pc = *(volatile uint32_t *)(app_base + 4);
//    if ((sp & 0x2FFE0000u) != 0x20000000u) return;
//    HAL_DeInit();
//	__HAL_RCC_APB1_FORCE_RESET();
//    __HAL_RCC_APB1_RELEASE_RESET();
//    __HAL_RCC_APB2_FORCE_RESET();
//    __HAL_RCC_APB2_RELEASE_RESET();

//    HAL_NVIC_DisableIRQ(USART1_IRQn);
//    HAL_NVIC_DisableIRQ(USART2_IRQn);
//    __disable_irq();
//    SysTick->CTRL = 0; SysTick->LOAD = 0; SysTick->VAL = 0;
//    for (int i = 0; i < 8; i++) { NVIC->ICER[i] = 0xFFFFFFFF; NVIC->ICPR[i] = 0xFFFFFFFF; }
//    SCB->VTOR = app_base;
//    __set_MSP(sp);
//    ((void (*)(void))pc)();
//}
void Boot_JumpToApp(uint32_t app_base)
{
    uint32_t sp = *(volatile uint32_t *)(app_base + 0u);
    uint32_t pc = *(volatile uint32_t *)(app_base + 4u);

    /* Stack must point to SRAM; Reset vector must be Thumb code. */
    if ((sp & 0x2FFE0000u) != 0x20000000u) return;
    if ((pc & 0x1u) == 0u) return;

    __disable_irq();

    /* Stop SysTick from boot context. */
    SysTick->CTRL = 0u;
    SysTick->LOAD = 0u;
    SysTick->VAL  = 0u;

    /* Disable and clear all external IRQs. */
    for (uint32_t i = 0; i < 8u; i++) {
        NVIC->ICER[i] = 0xFFFFFFFFu;
        NVIC->ICPR[i] = 0xFFFFFFFFu;
    }
    /* Clear system exception pendings that NVIC ICPR cannot clear. */
    SCB->ICSR = SCB_ICSR_PENDSTCLR_Msk | SCB_ICSR_PENDSVCLR_Msk;

    /* Restore thread mode to privileged + MSP. */
    __set_CONTROL(0u);
    __set_PSP(0u);
    __ISB();

    SCB->VTOR = app_base;
    __set_MSP(sp);
    __DSB();
    __ISB();

    ((void (*)(void))pc)();
}
/* ======================== 主引导逻辑 ======================== */

//void Boot_Main(void)
//{
//    uint8_t conn_id;
//    IAP_Flags_t f;

//    printf("\r\n========================================\r\n");
//    printf("[BOOT] IAP Bootloader Start\r\n");
//    printf("========================================\r\n");

//    /* 1. 初始化基础硬件 */
//    (void)W25Q64_Init();
//    (void)Comm_Init(NULL);

//    /* 2. WiFi 联网逻辑 (ESP-01) */
//    printf("[BOOT] Initializing WiFi (ESP-01)...\r\n");
//    WiFi_Config_t wifi_cfg = { .module_type = WIFI_MODULE_ESP01, .uart_baud = 115200 };
//    strcpy(wifi_cfg.ssid, "myssid");
//    strcpy(wifi_cfg.password, "yy020214");

//    if (WiFi_Init(&wifi_cfg, NULL, NULL, NULL) == WIFI_OK) {
//        printf("[OK] WiFi Base Init Done.\r\n");
//        HAL_UART_Transmit(&huart2, (uint8_t*)"+++", 3, 100); 
//        HAL_Delay(1100);

//        printf("[BOOT] Connecting to AP: %s...\r\n", wifi_cfg.ssid);
//        if (WiFi_Connect(wifi_cfg.ssid, wifi_cfg.password) == WIFI_OK) {
//            WiFi_Info_t info;
//            WiFi_GetInfo(&info);
//            printf("[OK] IP Obtained: %s\r\n", info.ip_addr);

//            printf("[BOOT] Connecting to PC Server 172.20.10.4:8080...\r\n");
//            // 这里传入 conn_id 的地址
//            if (WiFi_TCP_Connect(&conn_id, "172.20.10.4", 8080) == WIFI_OK) {
//                // 关键修复：赋值给全局变量，供回复 ACK 使用
//                g_ota_conn_id = conn_id; 
//                g_wifi_initialized = 1;
//                printf("[OK] NetAssist Connected! ID=%d\r\n", g_ota_conn_id);
//                
//                WiFi_TCP_Send(g_ota_conn_id, (uint8_t*)"STM32 Bootloader is ONLINE!\r\n", 29);
//				HAL_Delay(200); 
//                
//                /* ----------------------------------------------------------------
//                 * 核心：OTA 监控主循环
//                 * ---------------------------------------------------------------- */
//                printf("[BOOT] Entering OTA Monitoring Mode...\r\n");
//                uint32_t last_heartbeat = HAL_GetTick();
//                
//                while(1) {
//                    // 1. 处理 WiFi 原始数据 (+IPD 剥离)
//                    WiFi_Process(); 
//                    
//                    // 2. 解析协议帧 (寻找 0x55 0xAA) 并执行 OTA 读写逻辑
//                    Comm_Process_OTA_Stream(); 
//                    
//                    // 可选：每 5 秒在串口打印一个心跳，证明 Bootloader 没死机
//                    if (HAL_GetTick() - last_heartbeat > 5000) {
//                        printf("[BOOT] Still Waiting for commands...\r\n");
//                        last_heartbeat = HAL_GetTick();
//                    }
//                    
//                    /* 注意：升级成功的重启逻辑在 Comm_Process_OTA_Stream 的 IAP_CMD_OTA_END 中处理 */
//                }
//            } else {
//                printf("[FAIL] Cannot reach PC Server. Check IP/Firewall.\r\n");
//            }
//        } else {
//            printf("[FAIL] WiFi Connect Failed.\r\n");
//        }
//    }

//    /* 3. 如果 WiFi 失败或未进入循环，则执行常规跳转流程 */
//    printf("\r\n[BOOT] Proceeding to Normal Boot...\r\n");
//    IAP_Flags_Read(&f);
//    if (f.pending_copy) {
//        IAP_Slot_t slot = (f.active_slot == (uint8_t)IAP_SLOT_B) ? IAP_SLOT_B : IAP_SLOT_A;
//        uint32_t sz = 0, crc = 0;
//        if (IAP_Image_Verify(slot, &sz, &crc) == 0) {
//            printf("[BOOT] Pending Copy Detected. Copying to Run Area...\r\n");
//            if (copy_slot_to_run(slot, IAP_RUN_BASE, sz) == 0) {
//                f.pending_copy = 0;
//                IAP_Flags_Write(&f);
//                printf("[OK] Copy Success.\r\n");
//            }
//        }
//    }

//    printf("[BOOT] Jump to APP @ 0x%08lX\r\n", (unsigned long)IAP_RUN_BASE);
//    HAL_Delay(100);
//    Boot_JumpToApp(IAP_RUN_BASE);
//    
//    while (1) { } // 理论不可达
//}



void Boot_Main(void)
{
    printf("\r\n========================================\r\n");
    printf("[BOOT] IAP Bootloader Start\r\n");
    printf("========================================\r\n");

    /* 1. 基础硬件初始化 */
    (void)W25Q64_Init();
    (void)Comm_Init(NULL);

    /* ========================================================
     * 核心修改 1：开机第一件事，先查标志位！(最高优先级)
     * ======================================================== */
    IAP_Flags_t f;
    IAP_Flags_Read(&f);
    printf("[BOOT] Flags: pending=%u slot=%u size=%lu crc=0x%08lX\r\n",
           (unsigned)f.pending_copy, (unsigned)f.active_slot,
           (unsigned long)f.image_size, (unsigned long)f.image_crc32);
    
    // 如果发现有待搬运的新固件
    if (f.pending_copy == 1) {
        printf("[BOOT] Pending OTA Update Detected!\r\n");
        IAP_Slot_t slot = (f.active_slot == (uint8_t)IAP_SLOT_B) ? IAP_SLOT_B : IAP_SLOT_A;
        uint32_t sz = 0, crc = 0;
        
        // 校验 W25Q64 中的固件
        if (IAP_Image_Verify(slot, &sz, &crc) == 0) {
            printf("[BOOT] Copying Firmware from W25Q64 to Run Area...\r\n");
            // 实施搬运
            if (copy_slot_to_run(slot, IAP_RUN_BASE, sz) == 0) {
                printf("[BOOT] Copy Success! Clearing flags...\r\n");
                // 搬运成功，清除标志位
                f.pending_copy = 0;
                IAP_Flags_Write(&f);
            } else {
                printf("[BOOT] ERROR: Copy Failed!\r\n");
            }
        } else {
            printf("[BOOT] ERROR: W25Q64 Image Verification Failed!\r\n");
            // 校验失败也清除标志位，防止无限死循环搬运
            f.pending_copy = 0;
            IAP_Flags_Write(&f);
        }
        
        // 搬运完毕，直接跳过 WiFi 初始化，直接跳转 APP！
        goto JUMP_TO_APP; 
    }

    /* No pending copy: allow entering OTA monitoring mode. */
    printf("[BOOT] No pending updates. Initializing WiFi for OTA Monitor...\r\n");
    WiFi_Config_t wifi_cfg = { .module_type = WIFI_MODULE_ESP01, .uart_baud = 115200 };
    strcpy(wifi_cfg.ssid, "myssid");
    strcpy(wifi_cfg.password, "yy020214");

    if (WiFi_Init(&wifi_cfg, NULL, NULL, NULL) == WIFI_OK) {
        HAL_UART_Transmit(&huart2, (uint8_t*)"+++", 3, 100);
        HAL_Delay(1000);

        if (WiFi_Connect(wifi_cfg.ssid, wifi_cfg.password) == WIFI_OK) {
            uint8_t conn_id;
            if (WiFi_TCP_Connect(&conn_id, "172.20.10.4", 8080) == WIFI_OK) {
                g_ota_conn_id = conn_id;
                g_wifi_initialized = 1;
                printf("[OK] NetAssist/Python Connected!\r\n");
                WiFi_TCP_Send(g_ota_conn_id, (uint8_t*)"STM32 Bootloader is ONLINE!\r\n", 29);
                printf("[BOOT] Entering OTA Monitoring Mode...\r\n");
                while (1) {
                    WiFi_Process();
                    Comm_Process_OTA_Stream();
                }
            } else {
                printf("[BOOT] TCP Server unreachable. Skipping OTA.\r\n");
            }
        }
    }

JUMP_TO_APP:
    printf("\r\n[BOOT] Jump to APP @ 0x%08lX\r\n", (unsigned long)IAP_RUN_BASE);
    HAL_Delay(100);

    /* Debug: confirm app vector table after OTA copy */
    {
        uint32_t app_sp = *(volatile uint32_t *)IAP_RUN_BASE;
        uint32_t app_pc = *(volatile uint32_t *)(IAP_RUN_BASE + 4u);
        printf("[BOOT] APP VectorTable: SP=0x%08lX PC=0x%08lX\r\n",
               (unsigned long)app_sp, (unsigned long)app_pc);
    }

    Boot_JumpToApp(IAP_RUN_BASE);
}