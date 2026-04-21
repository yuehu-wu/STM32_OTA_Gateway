/**
 * =====================================================================
 * UART 与协议通讯驱动
 * =====================================================================
 * 
 * 支持多个通讯接口的统一通讯框架
 * 可用接口: UART、WiFi (via UART)、以太网 (via WiFi TCP)
 */

#ifndef __COMM_INTERFACE_H
#define __COMM_INTERFACE_H

#include <stdint.h>
#include <stddef.h>

/* ======================== 通讯接口类型 ======================== */

typedef enum {
    COMM_UART = 0,          /* 直接 UART (115200 baud) */
    COMM_WIFI_UART,         /* WiFi 模块 via UART (ESP8266/ESP01) */
    COMM_ETHERNET,          /* 以太网 via WiFi TCP 转接 */
    COMM_INTERFACE_MAX
} Comm_Interface_t;

/* ======================== 通讯状态 ======================== */

typedef enum {
    COMM_OK = 0,
    COMM_ERR_INIT,
    COMM_ERR_TX,
    COMM_ERR_RX,
    COMM_ERR_TIMEOUT,
    COMM_ERR_INVALID,
} Comm_Status_t;

/* ======================== 通讯帧结构体 ======================== */

/**
 * 协议帧格式（按字节序列）：
 *  - 2字节: 包头 (固定 0xAA 0xBB)
 *  - 2字节: 命令 (u16, 大端)
 *  - 2字节: 总长度 total_len (u16, 大端) = 2+2+2+N+4+2
 *  - N字节: 数据区 payload
 *  - 4字节: 保留 reserved (固定填0)
 *  - 2字节: CRC16 (MODBUS，多项式0xA001)，对“从包头开始到reserved结束”的所有字节计算
 */
#define COMM_MAX_FRAME_SIZE     2048
#define COMM_FRAME_HEADER_1     0xAA
#define COMM_FRAME_HEADER_2     0xBB

typedef struct {
    uint16_t cmd;           /* 命令码 */
    const uint8_t *data;    /* 指向payload（仅解析/发送时使用，不拷贝时可为外部缓冲） */
    uint16_t data_len;      /* payload长度N */
} Comm_Frame_t;

typedef struct {
    uint16_t cmd;
    uint16_t data_len;
    uint8_t data[COMM_MAX_FRAME_SIZE];
} Comm_FrameBuf_t;

/* ======================== 通讯回调函数 ======================== */

/**
 * @brief 接收数据回调函数
 * @param interface 接口类型
 * @param frame 接收到的帧
 */
typedef void (*Comm_RxCallback_t)(Comm_Interface_t interface, const Comm_Frame_t *frame);

/**
 * @brief 连接状态变化回调
 * @param interface 接口类型
 * @param connected 连接状态 (1=已连接, 0=已断开)
 */
typedef void (*Comm_StatusCallback_t)(Comm_Interface_t interface, uint8_t connected);

/* ======================== 通讯配置结构体 ======================== */

typedef struct {
    Comm_Interface_t interface;     /* 接口类型 */
    uint32_t baud_rate;             /* 波特率 (仅 UART 有效) */
    Comm_RxCallback_t rx_callback;  /* 接收回调 */
    Comm_StatusCallback_t status_callback;  /* 状态回调 */
} Comm_Config_t;

/* ======================== 公共函数原型 ======================== */

/**
 * @brief 初始化通讯系统
 * @param config 通讯配置
 * @return COMM_OK 成功, 其他为失败
 */
Comm_Status_t Comm_Init(const Comm_Config_t *config);

/**
 * @brief 发送通讯帧
 * @param interface 接口类型
 * @param frame 帧数据
 * @return COMM_OK 成功, 其他为失败
 */
Comm_Status_t Comm_SendFrame(Comm_Interface_t interface, const Comm_Frame_t *frame);

/**
 * @brief 接收通讯帧 (阻塞, 带超时)
 * @param interface 接口类型
 * @param frame 输出帧缓冲
 * @param timeout_ms 超时时间 (毫秒)
 * @return COMM_OK 成功, 其他为失败
 */
Comm_Status_t Comm_RecvFrame(Comm_Interface_t interface, Comm_FrameBuf_t *frame, uint32_t timeout_ms);

/**
 * @brief 创建通讯帧
 * @param cmd 命令码
 * @param data 数据指针
 * @param data_len 数据长度
 * @param frame 输出帧缓冲
 * @return COMM_OK 成功, 其他为失败
 */
Comm_Status_t Comm_CreateFrame(uint16_t cmd, const uint8_t *data, uint16_t data_len, uint8_t *out_buf, uint16_t *out_len);

/**
 * @brief 校验通讯帧 CRC16
 * @param frame 帧数据
 * @return 1: 有效, 0: 无效
 */
uint8_t Comm_VerifyFrame(const Comm_Frame_t *frame);

/**
 * @brief 获取接口连接状态
 * @param interface 接口类型
 * @return 1: 已连接, 0: 未连接
 */
uint8_t Comm_IsConnected(Comm_Interface_t interface);

/**
 * @brief 获取接口注册状态
 * @param interface 接口类型
 * @return 1: 已注册, 0: 未注册
 */
uint8_t Comm_IsRegistered(Comm_Interface_t interface);

/**
 * @brief UART 接收中断处理
 * @param data 接收到的字节
 */
void Comm_UART_RxIRQ(uint8_t data);

/**
 * @brief WiFi 或以太网接收处理 (需要定期调用)
 */
void Comm_Network_Process(void);

void Comm_Process_OTA_Stream(void);

/**
 * @brief 注册所有通讯接口
 * @return COMM_OK 成功, 其他为失败
 */
Comm_Status_t Comm_RegisterAllInterfaces(void);

#endif /* __COMM_INTERFACE_H */
