/**
 * =====================================================================
 * WiFi 模块驱动 (ESP8266/ESP01)
 * =====================================================================
 * 
 * 支持 ESP8266 和 ESP01 模块
 * 通讯接口: UART (115200 baud by default)
 * 功能: WiFi 连接、TCP/IP 通讯、OTA 升级
 */

#ifndef __WIFI_MODULE_H
#define __WIFI_MODULE_H

#include <stdint.h>
#include <stddef.h>
#include "stm32f1xx_hal.h"

/* ======================== ESP8266 硬件引脚定义 ======================== */

#define ESP8266_RST_PORT     GPIOB
#define ESP8266_RST_PIN      GPIO_PIN_0
#define ESP8266_CH_PD_PORT   GPIOB
#define ESP8266_CH_PD_PIN    GPIO_PIN_1

/* ======================== WiFi 模块类型 ======================== */

/* ======================== WiFi 模块类型 ======================== */

typedef enum {
    WIFI_MODULE_ESP01 = 0,      /* ESP01 (512KB Flash) */
    WIFI_MODULE_ESP8266,        /* ESP8266 (4MB Flash) */
} WiFi_Module_Type_t;

/* ======================== WiFi 状态 ======================== */

typedef enum {
    WIFI_STATE_DISCONNECTED = 0,
    WIFI_STATE_CONNECTING,
    WIFI_STATE_CONNECTED,
    WIFI_STATE_IP_ASSIGNED,
} WiFi_State_t;

/* ======================== WiFi 操作状态 ======================== */

typedef enum {
    WIFI_OK = 0,
    WIFI_ERR_INIT,
    WIFI_ERR_UART,
    WIFI_ERR_AT_CMD,
    WIFI_ERR_TIMEOUT,
    WIFI_ERR_PARAM,
    WIFI_ERR_CONNECT,
} WiFi_Status_t;

/* ======================== WiFi 配置结构体 ======================== */

typedef struct {
    WiFi_Module_Type_t module_type;
    uint32_t uart_baud;         /* UART 波特率 */
    char ssid[32];              /* WiFi SSID */
    char password[64];          /* WiFi 密码 */
    char server_ip[16];         /* 服务器 IP */
    uint16_t server_port;       /* 服务器端口 */
} WiFi_Config_t;

/* ======================== WiFi 连接信息 ======================== */

typedef struct {
    WiFi_State_t state;         /* 连接状态 */
    char ip_addr[16];           /* 本地 IP */
    char gateway[16];           /* 网关 */
    char netmask[16];           /* 子网掩码 */
    uint8_t signal_strength;    /* 信号强度 (0-100) */
} WiFi_Info_t;

/* ======================== TCP 连接结构体 ======================== */

typedef struct {
    uint8_t connection_id;      /* 连接 ID (0-4) */
    uint8_t connected;          /* 连接状态 */
    char remote_ip[16];         /* 远程 IP */
    uint16_t remote_port;       /* 远程端口 */
    uint32_t total_sent;        /* 总发送字节数 */
    uint32_t total_recv;        /* 总接收字节数 */
} TCP_Connection_t;

/* ======================== 回调函数 ======================== */

/**
 * @brief WiFi 连接状态变化回调
 * @param state 新状态
 * @param signal_strength 信号强度 (0-100)
 */
typedef void (*WiFi_StateCallback_t)(WiFi_State_t state, uint8_t signal_strength);

/**
 * @brief TCP 数据接收回调
 * @param conn_id 连接 ID
 * @param data 接收数据
 * @param len 数据长度
 */
typedef void (*WiFi_RxCallback_t)(uint8_t conn_id, const uint8_t *data, uint16_t len);

/**
 * @brief TCP 连接状态变化回调
 * @param conn_id 连接 ID
 * @param connected 连接状态 (1=连接, 0=断开)
 */
typedef void (*WiFi_ConnCallback_t)(uint8_t conn_id, uint8_t connected);

/* ======================== 公共函数原型 ======================== */

/**
 * @brief 初始化 WiFi 模块
 * @param config WiFi 配置
 * @param state_callback 状态变化回调
 * @param rx_callback 数据接收回调
 * @param conn_callback 连接状态回调
 * @return WIFI_OK 成功, 其他为失败
 */
WiFi_Status_t WiFi_Init(const WiFi_Config_t *config,
                        WiFi_StateCallback_t state_callback,
                        WiFi_RxCallback_t rx_callback,
                        WiFi_ConnCallback_t conn_callback);

/**
 * @brief 获取 WiFi 模块信息
 * @param info 输出 WiFi 信息
 * @return WIFI_OK 成功, 其他为失败
 */
WiFi_Status_t WiFi_GetInfo(WiFi_Info_t *info);

/**
 * @brief 连接到 WiFi 网络
 * @param ssid WiFi SSID
 * @param password WiFi 密码
 * @return WIFI_OK 成功, 其他为失败
 */
WiFi_Status_t WiFi_Connect(const char *ssid, const char *password);

/**
 * @brief 断开 WiFi 连接
 * @return WIFI_OK 成功, 其他为失败
 */
WiFi_Status_t WiFi_Disconnect(void);

/**
 * @brief 创建 TCP 连接
 * @param conn_id 连接 ID (0-4, 由驱动分配)
 * @param remote_ip 远程 IP
 * @param remote_port 远程端口
 * @return WIFI_OK 成功, 其他为失败
 */
WiFi_Status_t WiFi_TCP_Connect(uint8_t *conn_id, const char *remote_ip, uint16_t remote_port);

/**
 * @brief 断开 TCP 连接
 * @param conn_id 连接 ID
 * @return WIFI_OK 成功, 其他为失败
 */
WiFi_Status_t WiFi_TCP_Close(uint8_t conn_id);

/**
 * @brief 发送 TCP 数据
 * @param conn_id 连接 ID
 * @param data 数据指针
 * @param len 数据长度
 * @return WIFI_OK 成功, 其他为失败
 */
WiFi_Status_t WiFi_TCP_Send(uint8_t conn_id, const uint8_t *data, uint16_t len);

/**
 * @brief 获取 TCP 连接信息
 * @param conn_id 连接 ID
 * @param info 输出连接信息
 * @return WIFI_OK 成功, 其他为失败
 */
WiFi_Status_t WiFi_TCP_GetInfo(uint8_t conn_id, TCP_Connection_t *info);

/**
 * @brief 处理 WiFi 模块的后台事件
 * 需要定期调用 (如每 10ms 或在定时器中)
 */
void WiFi_Process(void);

/**
 * @brief 处理 WiFi 模块的 UART 接收
 * @param data 接收到的字节
 */
void WiFi_UART_RxIRQ(uint8_t data);

/**
 * @brief 重启 WiFi 模块
 * @return WIFI_OK 成功, 其他为失败
 */
WiFi_Status_t WiFi_Reset(void);

/**
 * @brief 获取 WiFi 当前连接状态
 * @return WiFi_State_t 当前状态
 */
WiFi_State_t WiFi_GetState(void);

/**
 * @brief 设置 WiFi 模块工作模式
 * @param mode 1=STA, 2=AP, 3=STA+AP
 * @return WIFI_OK 成功, 其他为失败
 */
WiFi_Status_t WiFi_SetMode(uint8_t mode);

/**
 * @brief 获取 WiFi 扫描结果 (附近可用网络)
 * @param networks 网络列表缓冲区 (输出)
 * @param max_count 最多返回的网络数
 * @return 实际返回的网络数, 或负数表示错误
 */
int WiFi_ScanNetworks(char networks[16][32], uint8_t max_count);

#endif /* __WIFI_MODULE_H */
