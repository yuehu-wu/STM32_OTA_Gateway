/**
 * =====================================================================
 * 以太网通讯驱动 (via WiFi TCP)
 * =====================================================================
 * 
 * 通过 WiFi 模块的 TCP 连接实现以太网通讯
 * 支持多个并发连接
 */

#ifndef __ETHERNET_DRIVER_H
#define __ETHERNET_DRIVER_H

#include <stdint.h>
#include <stddef.h>

/* ======================== 以太网状态 ======================== */

typedef enum {
    ETHERNET_OK = 0,
    ETHERNET_ERR_INIT,
    ETHERNET_ERR_WIFI,
    ETHERNET_ERR_CONNECT,
    ETHERNET_ERR_TIMEOUT,
    ETHERNET_ERR_PARAM,
} Ethernet_Status_t;

/* ======================== 以太网连接状态 ======================== */

typedef enum {
    ETH_CONN_DISCONNECTED = 0,
    ETH_CONN_CONNECTING,
    ETH_CONN_CONNECTED,
} Ethernet_Conn_State_t;

/* ======================== 以太网配置结构体 ======================== */

typedef struct {
    char server_ip[16];         /* 服务器 IP */
    uint16_t server_port;       /* 服务器端口 */
    uint32_t rx_timeout_ms;     /* 接收超时 */
    uint32_t tx_timeout_ms;     /* 发送超时 */
} Ethernet_Config_t;

/* ======================== 以太网连接信息 ======================== */

typedef struct {
    Ethernet_Conn_State_t state;
    char local_ip[16];          /* 本地 IP */
    char remote_ip[16];         /* 远程 IP */
    uint16_t remote_port;       /* 远程端口 */
    uint32_t total_sent;        /* 总发送字节 */
    uint32_t total_recv;        /* 总接收字节 */
    uint32_t last_activity;     /* 最后活动时间戳 */
    uint32_t reconnect_count;   /* 重连次数 */
    uint32_t last_error;        /* 最后错误代码 */
} Ethernet_Conn_Info_t;

/* ======================== 回调函数 ======================== */

/**
 * @brief 连接状态变化回调
 * @param state 新状态
 */
typedef void (*Ethernet_StateCallback_t)(Ethernet_Conn_State_t state);

/**
 * @brief 数据接收回调
 * @param data 接收数据
 * @param len 数据长度
 */
typedef void (*Ethernet_RxCallback_t)(const uint8_t *data, uint16_t len);

/* ======================== 公共函数原型 ======================== */

/**
 * @brief 初始化以太网驱动
 * @param config 以太网配置
 * @param state_callback 状态变化回调
 * @param rx_callback 数据接收回调
 * @return ETHERNET_OK 成功, 其他为失败
 */
Ethernet_Status_t Ethernet_Init(const Ethernet_Config_t *config,
                                Ethernet_StateCallback_t state_callback,
                                Ethernet_RxCallback_t rx_callback);

/**
 * @brief 连接到以太网服务器
 * @param server_ip 服务器 IP
 * @param server_port 服务器端口
 * @return ETHERNET_OK 成功, 其他为失败
 */
Ethernet_Status_t Ethernet_Connect(const char *server_ip, uint16_t server_port);

/**
 * @brief 断开以太网连接
 * @return ETHERNET_OK 成功, 其他为失败
 */
Ethernet_Status_t Ethernet_Disconnect(void);

/**
 * @brief 发送数据
 * @param data 数据指针
 * @param len 数据长度
 * @return ETHERNET_OK 成功, 其他为失败
 */
Ethernet_Status_t Ethernet_Send(const uint8_t *data, uint16_t len);

/**
 * @brief 接收数据 (阻塞, 带超时)
 * @param buffer 接收缓冲区
 * @param max_len 最大接收长度
 * @param timeout_ms 超时时间
 * @return 实际接收长度, 负数表示错误
 */
int Ethernet_Recv(uint8_t *buffer, uint16_t max_len, uint32_t timeout_ms);

/**
 * @brief 获取连接信息
 * @param info 输出连接信息
 * @return ETHERNET_OK 成功, 其他为失败
 */
Ethernet_Status_t Ethernet_GetInfo(Ethernet_Conn_Info_t *info);

/**
 * @brief 获取连接状态
 * @return 连接状态
 */
Ethernet_Conn_State_t Ethernet_GetState(void);

/**
 * @brief 处理以太网后台事件
 * 需要定期调用
 */
void Ethernet_Process(void);

/**
 * @brief 保活检测 (心跳)
 * @return ETHERNET_OK 连接正常, 其他表示连接可能已断开
 */
Ethernet_Status_t Ethernet_KeepAlive(void);

/**
 * @brief 重新连接
 * @return ETHERNET_OK 成功, 其他为失败
 */
Ethernet_Status_t Ethernet_Reconnect(void);

#endif /* __ETHERNET_DRIVER_H */
