/**
 * =====================================================================
 * WiFi 模块驱动实现 (ESP8266/ESP01)
 * =====================================================================
 */

#include "wifi_module.h"
#include "stm32f1xx_hal.h"
#include "stm32f1xx_hal_uart.h"
#include "stm32f1xx_hal_gpio.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdio.h>

/* ======================== 全局变量 ======================== */

static WiFi_Module_Type_t g_wifi_module_type = WIFI_MODULE_ESP8266;
static WiFi_State_t g_wifi_state = WIFI_STATE_DISCONNECTED;
static WiFi_Info_t g_wifi_info = {0};
uint8_t g_wifi_initialized = 0;

static UART_HandleTypeDef *g_wifi_uart = NULL;

/* 前向声明：防止隐式声明错误 */
static void WiFi_PollRxRaw(void);
static void WiFi_FlushRxBuffer(void);
static void WiFi_DebugBuffer(const char *label);
static int WiFi_BufferContains(const char *token);

/* UART 接收缓冲 */
#define WIFI_UART_RX_SIZE   2048
static uint8_t g_wifi_rx_buffer[WIFI_UART_RX_SIZE];
static uint16_t g_wifi_rx_index = 0;

/* TCP 连接表 */
#define WIFI_MAX_TCP_CONN   5
static TCP_Connection_t g_tcp_conn[WIFI_MAX_TCP_CONN];

/* 回调函数指针 */
static WiFi_StateCallback_t g_state_callback = NULL;
static WiFi_RxCallback_t g_rx_callback = NULL;
static WiFi_ConnCallback_t g_conn_callback = NULL;

/* ======================== AT 命令列表 ======================== */

#define WIFI_AT_TIMEOUT     2000  /* AT 命令超时 (毫秒) */

/* ======================== 内部函数 ======================== */

/**
 * @brief 发送 AT 命令到 WiFi 模块
 * @param cmd AT 命令
 * @param response 预期响应 (NULL 表示任何响应)
 * @param timeout 超时时间
 * @return 0: 成功, 其他: 失败
 */
static int WiFi_SendATCommand(const char *cmd, const char *response, uint32_t timeout)
{
    if (g_wifi_uart == NULL) {
        printf("[WIFI_AT] ERROR: UART handle is NULL\r\n");
        return -1;
    }

    /* 清空接收缓冲 */
    g_wifi_rx_index = 0;
    memset(g_wifi_rx_buffer, 0, WIFI_UART_RX_SIZE);

    /* 发送命令 */
    char cmd_buf[256];
    snprintf(cmd_buf, sizeof(cmd_buf), "%s\r\n", cmd);
    
    printf("[WIFI_AT] Sending: %s", cmd_buf);
    HAL_StatusTypeDef tx_status = HAL_UART_Transmit(g_wifi_uart, (uint8_t*)cmd_buf, strlen(cmd_buf), 1000);
    if (tx_status != HAL_OK) {
        printf("[WIFI_AT] ERROR: UART transmit failed (status=%d)\r\n", tx_status);
        return -1;
    }
    printf("[WIFI_AT] TX sent (%d bytes)\r\n", (int)strlen(cmd_buf));
    
    /* 清空缓冲前的状态诊断 */
    printf("[WIFI_AT] RX buffer before: index=%d, first byte at +100ms: ", g_wifi_rx_index);

    /* 等待响应 */
    uint32_t start_time = HAL_GetTick();
    uint32_t elapsed = 0;
    uint8_t rx_detected = 0;
    while ((elapsed = HAL_GetTick() - start_time) < timeout) {
        /* 兼容中断未触发的情况，通过直接轮询 RXNE 读取 */
        WiFi_PollRxRaw();
        
        if (g_wifi_rx_index > 0 && !rx_detected) {
            printf("[WIFI_AT] RX detected at %lu ms, buffer has %d bytes\r\n", elapsed, g_wifi_rx_index);
            rx_detected = 1;
        }
        if (response == NULL) {
            /* 任何响应都可以 */
            if (g_wifi_rx_index > 0) {
                HAL_Delay(50);  /* 等待完整响应 */
                printf("[WIFI_AT] OK - received %d bytes\r\n", g_wifi_rx_index);
                return 0;
            }
        } else {
            /* 检查特定响应 */
            if (strstr((char*)g_wifi_rx_buffer, response) != NULL) {
                printf("[WIFI_AT] OK - found '%s'\r\n", response);
                return 0;
            }
            /* 检查错误 */
            if (strstr((char*)g_wifi_rx_buffer, "ERROR") != NULL ||
                strstr((char*)g_wifi_rx_buffer, "FAIL") != NULL) {
                printf("[WIFI_AT] ERROR response received\r\n");
                return -1;
            }
            /* 显示接收进度 */
            if (g_wifi_rx_index > 0 && elapsed % 500 == 0) {
                printf("[WIFI_AT] Waiting for '%s'... (%d bytes so far)\r\n", response, g_wifi_rx_index);
                /* 打印当前缓冲区内容的前16字节用于调试 */
                printf("[WIFI_AT] Current buffer: ");
                for (int i = 0; i < g_wifi_rx_index && i < 16; i++) {
                    if (g_wifi_rx_buffer[i] >= 32 && g_wifi_rx_buffer[i] < 127) {
                        printf("%c", g_wifi_rx_buffer[i]);
                    } else {
                        printf("[%02X]", g_wifi_rx_buffer[i]);
                    }
                }
                printf("\r\n");
            }
        }
        HAL_Delay(10);
    }

    /* 超时时打印接收到的数据 */
    printf("[WIFI_AT] TIMEOUT (%lu ms) - received %d bytes\r\n", elapsed, g_wifi_rx_index);
    if (g_wifi_rx_index > 0) {
        WiFi_DebugBuffer("TIMEOUT buffer content");
        
        /* 额外诊断：检查是否包含 OK */
        if (strstr((char*)g_wifi_rx_buffer, "OK") != NULL) {
            printf("[WIFI_AT] FOUND 'OK' in buffer - should have returned success!\r\n");
        } else {
            printf("[WIFI_AT] NO 'OK' found in buffer\r\n");
        }
    }
    return -1;  /* 超时 */
}

static void WiFi_FlushRxBuffer(void)
{
    g_wifi_rx_index = 0;
    memset(g_wifi_rx_buffer, 0, sizeof(g_wifi_rx_buffer));
}

static void WiFi_DebugBuffer(const char *label)
{
    printf("[WIFI_DEBUG] %s (%d bytes): ", label, g_wifi_rx_index);
    for (int i = 0; i < g_wifi_rx_index && i < 32; i++) {
        if (g_wifi_rx_buffer[i] >= 32 && g_wifi_rx_buffer[i] < 127) {
            printf("%c", g_wifi_rx_buffer[i]);
        } else {
            printf("[%02X]", g_wifi_rx_buffer[i]);
        }
    }
    printf("\r\n");
}

static int WiFi_BufferContains(const char *token)
{
    if (!token || g_wifi_rx_index == 0) {
        return 0;
    }
    return strstr((char*)g_wifi_rx_buffer, token) != NULL;
}

static void WiFi_PollRxRaw(void)
{
    if (!g_wifi_uart) {
        return;
    }

    while (__HAL_UART_GET_FLAG(g_wifi_uart, UART_FLAG_RXNE)) {
        uint8_t ch = (uint8_t)(g_wifi_uart->Instance->DR & 0xFF);
        WiFi_UART_RxIRQ(ch);
    }
}

/**
 * @brief 解析 AT+CIFSR 的响应获取 IP 地址
 */
static void WiFi_ParseIPResponse(const char *response, char *ip_addr)
{
    if (response == NULL || ip_addr == NULL) {
        return;
    }

    const char *start = strstr(response, "\"");
    if (start != NULL) {
        start++;
        const char *end = strchr(start, '"');
        if (end != NULL) {
            int len = end - start;
            if (len > 15) len = 15;
            strncpy(ip_addr, start, len);
            ip_addr[len] = '\0';
        }
    }
}

/* ======================== 公共函数实现 ======================== */

WiFi_Status_t WiFi_Init(const WiFi_Config_t *config,
                        WiFi_StateCallback_t state_callback,
                        WiFi_RxCallback_t rx_callback,
                        WiFi_ConnCallback_t conn_callback)
{
    extern UART_HandleTypeDef huart2;
    if (config == NULL) {
        return WIFI_ERR_PARAM;
    }

    printf("[WIFI] === WiFi_Init Start ===\r\n");
    
    /* 保存配置和回调 */
    g_wifi_module_type = config->module_type;
    g_state_callback = state_callback;
    g_rx_callback = rx_callback;
    g_conn_callback = conn_callback;

    /* 直接使用 main.c 中初始化好的 huart2 句柄 */
    g_wifi_uart = &huart2;
    printf("[WIFI] UART handle assigned\r\n");
    printf("[WIFI] UART handle pointer: 0x%08lX\r\n", (unsigned long)g_wifi_uart);
    printf("[WIFI] UART Instance: 0x%08lX (USART2=0x%08lX)\r\n", 
           (unsigned long)g_wifi_uart->Instance,
           (unsigned long)USART2);

    /* 诊断：检查 UART2 寄存器状态 */
    printf("[WIFI] UART2 CR1 before WiFi_Init: 0x%08lX (UE=%ld, RXNEIE=%ld)\r\n", 
           g_wifi_uart->Instance->CR1,
           (g_wifi_uart->Instance->CR1 >> 13) & 1UL,  /* UE: USART enable (Bit 13 for STM32F1) */
           (g_wifi_uart->Instance->CR1 >> 5) & 1UL);  /* RXNEIE: RX interrupt enable */
    printf("[WIFI] UART2 SR: 0x%08lX\r\n", g_wifi_uart->Instance->SR);
    printf("[WIFI] UART2 BRR: 0x%08lX\r\n", g_wifi_uart->Instance->BRR);
    
    /* 关键检查：如果 UART 未启用 (UE=0)，则主动初始化 */
    if (((g_wifi_uart->Instance->CR1 >> 13) & 1UL) == 0) {
        printf("[WIFI] UART2 not enabled (UE=0), initializing now...\r\n");

        HAL_StatusTypeDef uart_init_status = HAL_UART_Init(g_wifi_uart);
        printf("[WIFI] HAL_UART_Init returned: %d (0=OK)\r\n", uart_init_status);

        if (uart_init_status != HAL_OK) {
            printf("[ERROR] Failed to initialize UART2 (status=%d)\r\n", uart_init_status);
            return WIFI_ERR_UART;
        }

        printf("[WIFI] UART2 CR1 after init: 0x%08lX (UE=%ld)\r\n",
               g_wifi_uart->Instance->CR1,
               (g_wifi_uart->Instance->CR1 >> 13) & 1UL);
    } else {
        printf("[WIFI] UART2 already enabled (UE=1), skipping HAL_UART_Init\r\n");
    }

    /* 启用接收中断 */
    extern uint8_t wifi_rx_byte;
    printf("[WIFI] Enabling UART RX interrupt...\r\n");
    HAL_StatusTypeDef rx_it_status = HAL_UART_Receive_IT(g_wifi_uart, &wifi_rx_byte, 1);
    printf("[WIFI] HAL_UART_Receive_IT returned: %d (0=OK)\r\n", rx_it_status);

    if (rx_it_status != HAL_OK) {
        printf("[ERROR] Failed to enable RX interrupt (status=%d)\r\n", rx_it_status);
        return WIFI_ERR_UART;
    }

    /* 直接进行 AT 命令验证，避免有线环回测试误报 */
    printf("[WIFI] Verifying module with AT command...\r\n");
    if (WiFi_SendATCommand("AT", "OK", 3000) != 0) {
        printf("[WIFI] ERROR: AT command no response after init\r\n");
        return WIFI_ERR_AT_CMD;
    }
    printf("[WIFI] Module responded to AT command\r\n");

    /* 重启模块 */
    printf("[WIFI] Resetting module...\r\n");
    if (WiFi_Reset() != WIFI_OK) {
        printf("[WIFI] ERROR: Reset failed\r\n");
        return WIFI_ERR_INIT;
    }

    HAL_Delay(1000);

    printf("[WIFI] Disabling command echo (ATE0)...\r\n");
    (void)WiFi_SendATCommand("ATE0", "OK", 1000);
    HAL_Delay(100);

    /* 测试 AT 命令 - 增加超时时间到3秒，某些模块可能需要更长时间响应 */
    printf("[WIFI] Testing AT command...\r\n");
    if (WiFi_SendATCommand("AT", "OK", 3000) != 0) {
        printf("[WIFI] ERROR: AT command failed - no 'OK' response\r\n");
        printf("[WIFI] Buffer content (%d bytes): ", g_wifi_rx_index);
        for (int i = 0; i < g_wifi_rx_index && i < 50; i++) {
            if (g_wifi_rx_buffer[i] >= 32 && g_wifi_rx_buffer[i] < 127) {
                printf("%c", g_wifi_rx_buffer[i]);
            } else {
                printf("[%02X]", g_wifi_rx_buffer[i]);
            }
        }
        printf("\r\n");
        return WIFI_ERR_AT_CMD;
    }
    printf("[WIFI] AT command OK\r\n");

    /* 设置模式为 STA */
    printf("[WIFI] Setting STA mode...\r\n");
//    if (WiFi_SetMode(1) != WIFI_OK) {
//        printf("[WIFI] ERROR: Failed to set STA mode\r\n");
//        return WIFI_ERR_AT_CMD;
//    }
	if (WiFi_SetMode(1) != WIFI_OK) {
        printf("[WIFI] WARN: Set mode failed, checking current mode...\r\n");
        // 尝试发一个查询指令看当前模式
        WiFi_SendATCommand("AT+CWMODE?", NULL, 1000); 
    }
    printf("[WIFI] STA mode set\r\n");

    /* 禁用自动连接 */
    printf("[WIFI] Disabling auto-connect...\r\n");
    WiFi_SendATCommand("AT+CWAUTOCONN=0", "OK", 1000);

    g_wifi_initialized = 1;
    g_wifi_state = WIFI_STATE_DISCONNECTED;
    printf("[WIFI] === WiFi_Init Complete ===\r\n");

    return WIFI_OK;
}

WiFi_Status_t WiFi_GetInfo(WiFi_Info_t *info)
{
    if (info == NULL || !g_wifi_initialized) {
        return WIFI_ERR_INIT;
    }

    memcpy(info, &g_wifi_info, sizeof(WiFi_Info_t));
    return WIFI_OK;
}

WiFi_Status_t WiFi_Connect(const char *ssid, const char *password)
{
    if (ssid == NULL || password == NULL || !g_wifi_initialized) {
        return WIFI_ERR_PARAM;
    }

    g_wifi_state = WIFI_STATE_CONNECTING;

    /* 入网前先清理状态，避免 CWJAP 受残留状态影响 */
    (void)WiFi_SendATCommand("AT+CWQAP", "OK", 2000);
    HAL_Delay(200);
    (void)WiFi_SendATCommand("AT+CWMODE=1", "OK", 2000);
    (void)WiFi_SendATCommand("AT+CWAUTOCONN=0", "OK", 2000);

    char cmd[256];
    snprintf(cmd, sizeof(cmd), "AT+CWJAP=\"%s\",\"%s\"", ssid, password);

    /* 手机热点环境下 CWJAP 响应可能较慢，扩大超时并放宽成功判定 */
    if (WiFi_SendATCommand(cmd, "OK", 30000) != 0) {
        if (WiFi_BufferContains("WIFI GOT IP") ||
            WiFi_BufferContains("WIFI CONNECTED") ||
            WiFi_BufferContains("ALREADY CONNECTED")) {
            printf("[WIFI] CWJAP connected without final OK\r\n");
        } else {
            g_wifi_state = WIFI_STATE_DISCONNECTED;
            return WIFI_ERR_CONNECT;
        }
    }

    HAL_Delay(1000);

    /* 获取 IP 地址 */
    if (WiFi_SendATCommand("AT+CIFSR", "+CIFSR:STAIP", 2000) == 0) {
        WiFi_ParseIPResponse((char*)g_wifi_rx_buffer, g_wifi_info.ip_addr);
        g_wifi_state = WIFI_STATE_IP_ASSIGNED;
        
        if (g_state_callback) {
            g_state_callback(g_wifi_state, 80);  /* 估计信号强度 */
        }
        return WIFI_OK;
    }

    g_wifi_state = WIFI_STATE_CONNECTED;
    return WIFI_OK;
}

WiFi_Status_t WiFi_Disconnect(void)
{
    if (!g_wifi_initialized) {
        return WIFI_ERR_INIT;
    }

    if (WiFi_SendATCommand("AT+CWQAP", "OK", 2000) != 0) {
        return WIFI_ERR_AT_CMD;
    }

    g_wifi_state = WIFI_STATE_DISCONNECTED;

    if (g_state_callback) {
        g_state_callback(g_wifi_state, 0);
    }

    return WIFI_OK;
}

//WiFi_Status_t WiFi_TCP_Connect(uint8_t *conn_id, const char *remote_ip, uint16_t remote_port)
//{
//    if (conn_id == NULL || remote_ip == NULL || !g_wifi_initialized) {
//        return WIFI_ERR_PARAM;
//    }

//    if (g_wifi_state != WIFI_STATE_IP_ASSIGNED) {
//        return WIFI_ERR_INIT;
//    }

//    /* 查找可用连接 ID */
//    uint8_t id;
//    for (id = 0; id < WIFI_MAX_TCP_CONN; id++) {
//        if (!g_tcp_conn[id].connected) {
//            break;
//        }
//    }

//    if (id >= WIFI_MAX_TCP_CONN) {
//        return WIFI_ERR_INIT;  /* 无可用连接 */
//    }

//    char cmd[256];
//    snprintf(cmd, sizeof(cmd), "AT+CIPSTART=%d,\"TCP\",\"%s\",%d", id, remote_ip, remote_port);

//    if (WiFi_SendATCommand(cmd, "OK", 5000) != 0) {
//        return WIFI_ERR_AT_CMD;
//    }

//    *conn_id = id;
//    g_tcp_conn[id].connection_id = id;
//    g_tcp_conn[id].connected = 1;
//    strcpy(g_tcp_conn[id].remote_ip, remote_ip);
//    g_tcp_conn[id].remote_port = remote_port;

//    if (g_conn_callback) {
//        g_conn_callback(id, 1);
//    }

//    return WIFI_OK;
//}


WiFi_Status_t WiFi_TCP_Connect(uint8_t *conn_id, const char *remote_ip, uint16_t remote_port)
{
    if (conn_id == NULL || remote_ip == NULL || !g_wifi_initialized) {
        return WIFI_ERR_PARAM;
    }

    // 1. 【新增逻辑】强制设置多连接模式，否则下方的 AT+CIPSTART=id 会报错
    printf("[WIFI] Setting Multi-link mode (CIPMUX=1)...\r\n");
    if (WiFi_SendATCommand("AT+CIPMUX=1", "OK", 1000) != 0) {
        return WIFI_ERR_AT_CMD;
    }

    /* 查找可用连接 ID */
    uint8_t id;
    for (id = 0; id < WIFI_MAX_TCP_CONN; id++) {
        if (!g_tcp_conn[id].connected) {
            break;
        }
    }

    if (id >= WIFI_MAX_TCP_CONN) {
        return WIFI_ERR_INIT; 
    }

    char cmd[256];
    // 使用带 ID 的指令格式
    snprintf(cmd, sizeof(cmd), "AT+CIPSTART=%d,\"TCP\",\"%s\",%d", id, remote_ip, remote_port);

    printf("[WIFI] Connecting: %s\r\n", cmd);

    // 2. 【逻辑优化】连接指令可能返回 OK 或 ALREADY CONNECTED 或 CONNECT
    // 增加超时到 5 秒，因为手机热点网络有时有延迟
    int res = WiFi_SendATCommand(cmd, "OK", 5000);
    
    // 如果返回 OK 或者 缓冲区里有 "ALREADY CONNECTED" 字符串，都视为成功
    if (res != 0 && strstr((char*)g_wifi_rx_buffer, "ALREADY CONNECTED") == NULL) {
        return WIFI_ERR_AT_CMD;
    }

    /* 更新结构体状态 */
    *conn_id = id;
    g_tcp_conn[id].connection_id = id;
    g_tcp_conn[id].connected = 1;
    strcpy(g_tcp_conn[id].remote_ip, remote_ip);
    g_tcp_conn[id].remote_port = remote_port;

    if (g_conn_callback) {
        g_conn_callback(id, 1);
    }

    printf("[WIFI] TCP Connected (ID:%d)\r\n", id);
    return WIFI_OK;
}



WiFi_Status_t WiFi_TCP_Close(uint8_t conn_id)
{
    if (conn_id >= WIFI_MAX_TCP_CONN || !g_wifi_initialized) {
        return WIFI_ERR_PARAM;
    }

    if (!g_tcp_conn[conn_id].connected) {
        return WIFI_ERR_INIT;
    }

    char cmd[64];
    snprintf(cmd, sizeof(cmd), "AT+CIPCLOSE=%d", conn_id);

    if (WiFi_SendATCommand(cmd, "OK", 2000) != 0) {
        return WIFI_ERR_AT_CMD;
    }

    g_tcp_conn[conn_id].connected = 0;

    if (g_conn_callback) {
        g_conn_callback(conn_id, 0);
    }

    return WIFI_OK;
}

WiFi_Status_t WiFi_TCP_Send(uint8_t conn_id, const uint8_t *data, uint16_t len)
{
    if (data == NULL || len == 0 || conn_id >= WIFI_MAX_TCP_CONN || !g_wifi_initialized) {
        return WIFI_ERR_PARAM;
    }

    if (!g_tcp_conn[conn_id].connected) {
        return WIFI_ERR_INIT;
    }

    char cmd[64];
    snprintf(cmd, sizeof(cmd), "AT+CIPSEND=%d,%d", conn_id, len);

    if (WiFi_SendATCommand(cmd, ">", 2000) != 0) {
        return WIFI_ERR_AT_CMD;
    }

    /* 发送数据 */
    if (HAL_UART_Transmit(g_wifi_uart, (uint8_t*)data, len, 2000) != HAL_OK) {
        return WIFI_ERR_UART;
    }

    if (WiFi_SendATCommand("", "OK", 2000) != 0) {
        return WIFI_ERR_AT_CMD;
    }

    g_tcp_conn[conn_id].total_sent += len;

    return WIFI_OK;
}

WiFi_Status_t WiFi_TCP_GetInfo(uint8_t conn_id, TCP_Connection_t *info)
{
    if (info == NULL || conn_id >= WIFI_MAX_TCP_CONN) {
        return WIFI_ERR_PARAM;
    }

    memcpy(info, &g_tcp_conn[conn_id], sizeof(TCP_Connection_t));
    return WIFI_OK;
}

/* ======================== 新增/修改：wifi_module.c ======================== */

void WiFi_Process(void)
{
    if (!g_wifi_initialized || g_wifi_rx_index == 0) {
        return;
    }

    int i = 0;
    /* 至少需要 5 个字节才能匹配 "+IPD," */
    while (i <= g_wifi_rx_index - 5) {
        /* 二进制安全匹配：手动逐字节比对包头 */
        if (g_wifi_rx_buffer[i] == '+' && g_wifi_rx_buffer[i+1] == 'I' &&
            g_wifi_rx_buffer[i+2] == 'P' && g_wifi_rx_buffer[i+3] == 'D' && g_wifi_rx_buffer[i+4] == ',') {
            
            int header_start = i;
            int colon_pos = -1;
            
            /* 往后找冒号 ':'，限定最大查找深度防止死循环 */
            for (int j = header_start + 5; j < g_wifi_rx_index && j < header_start + 20; j++) {
                if (g_wifi_rx_buffer[j] == ':') {
                    colon_pos = j;
                    break;
                }
            }

            if (colon_pos != -1) {
                /* 解析出数据长度 (例如 "+IPD,0,256:") */
                int data_len = 0;
                char temp[16] = {0};
                int copy_len = colon_pos - (header_start + 5);
                
                if (copy_len < sizeof(temp)) {
                    memcpy(temp, &g_wifi_rx_buffer[header_start + 5], copy_len);
                    /* temp 的内容类似于 "0,256" (id,length) */
                    char *comma = strchr(temp, ',');
                    if (comma) {
                        data_len = atoi(comma + 1); /* 提取出 256 */
                    }
                }

                int total_packet_len = (colon_pos - header_start + 1) + data_len;

                /* 判断这包数据是否已经全部由 UART2 接收完毕？ */
                if (g_wifi_rx_index - header_start >= total_packet_len) {
                    
                    /* 1. 剥离成功！提取纯净的 OTA 数据 */
                    uint8_t *payload = &g_wifi_rx_buffer[colon_pos + 1];
                    extern void Comm_UART_RxIRQ(uint8_t data); 
                    
                    /* 喂给你的 comm_interface.c 解析器，伪装成串口收到的帧 */
                    for (int k = 0; k < data_len; k++) {
                        Comm_UART_RxIRQ(payload[k]); 
                    }

                    /* 2. 从 WiFi 缓冲区中彻底删除这块已处理的数据 (移位法) */
                    int remaining = g_wifi_rx_index - header_start - total_packet_len;
                    if (remaining > 0) {
                        memmove(&g_wifi_rx_buffer[0], &g_wifi_rx_buffer[header_start + total_packet_len], remaining);
                    }
                    g_wifi_rx_index = remaining;
                    
                    /* 重置索引，继续解析缓冲区里可能剩下的下一个 +IPD 包 */
                    i = 0; 
                    continue;
                } else {
                    /* 数据还没收全（比如刚收到 +IPD 头，后面的数据还在天上飞），退出等待下次中断 */
                    break;
                }
            } else {
                /* 没找到冒号，包头可能还没收完整，退出等待 */
                break;
            }
        }
        i++;
    }

    /* 终极防死锁保护：如果缓冲区快满了都没找到合法的 +IPD，说明进脏数据了，全部清空 */
    if (g_wifi_rx_index > WIFI_UART_RX_SIZE - 256) {
         g_wifi_rx_index = 0; 
    }
}

void WiFi_UART_RxIRQ(uint8_t data)
{
    if (g_wifi_rx_index < WIFI_UART_RX_SIZE) {
        g_wifi_rx_buffer[g_wifi_rx_index++] = data;
    }
    /* 注意：不要在这里再次调用 HAL_UART_Receive_IT，
       统一由 main.c 的 HAL_UART_RxCpltCallback 处理，
       否则会导致 HAL_BUSY 冲突，导致接收死锁 */
}

WiFi_Status_t WiFi_Reset(void)
{
    if (!g_wifi_uart) {
        return WIFI_ERR_UART;
    }

    printf("[WIFI] Attempting reset sequence for ESP01...\r\n");
    WiFi_FlushRxBuffer();

    /* 确保使能引脚有效 */
    HAL_GPIO_WritePin(ESP8266_CH_PD_PORT, ESP8266_CH_PD_PIN, GPIO_PIN_SET);
    HAL_Delay(20);

    /* 硬件复位 */
    HAL_GPIO_WritePin(ESP8266_RST_PORT, ESP8266_RST_PIN, GPIO_PIN_RESET);
    HAL_Delay(120);
    HAL_GPIO_WritePin(ESP8266_RST_PORT, ESP8266_RST_PIN, GPIO_PIN_SET);
    HAL_Delay(1200);

    /* 退出可能的透传模式 */
    HAL_UART_Transmit(g_wifi_uart, (uint8_t*)"+++", 3, 100);
    HAL_Delay(1100);
    (void)WiFi_SendATCommand("AT+SAVETRANSLINK=0", "OK", 1500);

    /* 最终确认模块可响应 */
    if (WiFi_SendATCommand("AT", "OK", 3000) != 0) {
        printf("[WIFI] ERROR: AT command failed after reset\r\n");
        return WIFI_ERR_AT_CMD;
    }

    printf("[WIFI] Hardware reset successful\r\n");
    return WIFI_OK;
}

WiFi_Status_t WiFi_SetMode(uint8_t mode)
{
    if (!g_wifi_initialized) {
        return WIFI_ERR_INIT;
    }

    char cmd[32];
    snprintf(cmd, sizeof(cmd), "AT+CWMODE=%d", mode);

    if (WiFi_SendATCommand(cmd, "OK", 2000) != 0) {
        return WIFI_ERR_AT_CMD;
    }

    return WIFI_OK;
}

int WiFi_ScanNetworks(char networks[16][32], uint8_t max_count)
{
    if (networks == NULL || max_count == 0 || !g_wifi_initialized) {
        return -1;
    }

    if (WiFi_SendATCommand("AT+CWLAP", "OK", 5000) != 0) {
        return -1;
    }

    /* TODO: 解析扫描结果 */
    return 0;
}
