/**
 * =====================================================================
 * 以太网通讯驱动 (W5500 TCP Client)
 * =====================================================================
 */

#include "ethernet_driver.h"
#include "w5500.h"
#include "network_config.h"

#include "stm32f1xx_hal.h"
#include <string.h>
#include <stdio.h>

static Ethernet_Config_t g_eth_config = {0};
static Ethernet_Conn_Info_t g_eth_info = {0};
static Ethernet_Conn_State_t g_eth_state = ETH_CONN_DISCONNECTED;

static Ethernet_StateCallback_t g_state_callback = NULL;
static Ethernet_RxCallback_t g_rx_callback = NULL;

static uint8_t g_eth_initialized = 0;
static uint32_t g_last_reconnect_time = 0;

#define ETH_RX_TIMEOUT_DEFAULT_MS  50u
#define ETH_IDLE_TIMEOUT           60000u
#define ETH_RECONNECT_INTERVAL      3000u

/* 简单解析 IPv4 "a.b.c.d" */
static void ParseIPv4(const char *ip, uint8_t out[4])
{
    unsigned int a=0,b=0,c=0,d=0;
    if (!ip) { out[0]=out[1]=out[2]=out[3]=0; return; }
    (void)sscanf(ip, "%u.%u.%u.%u", &a, &b, &c, &d);
    out[0] = (uint8_t)(a & 0xFFu);
    out[1] = (uint8_t)(b & 0xFFu);
    out[2] = (uint8_t)(c & 0xFFu);
    out[3] = (uint8_t)(d & 0xFFu);
}

static void Ethernet_UpdateState(Ethernet_Conn_State_t new_state)
{
    if (g_eth_state == new_state) return;
    g_eth_state = new_state;
    if (g_state_callback) {
        g_state_callback(new_state);
    }
    printf("[ETH] State=%d\r\n", new_state);
}

Ethernet_Status_t Ethernet_Init(const Ethernet_Config_t *config,
                                 Ethernet_StateCallback_t state_callback,
                                 Ethernet_RxCallback_t rx_callback)
{
    if (!config) return ETHERNET_ERR_PARAM;
    if (strlen(config->server_ip) == 0 || config->server_port == 0) return ETHERNET_ERR_PARAM;

    memcpy(&g_eth_config, config, sizeof(Ethernet_Config_t));
    g_state_callback = state_callback;
    g_rx_callback = rx_callback;

    memset(&g_eth_info, 0, sizeof(g_eth_info));
    g_eth_info.remote_port = g_eth_config.server_port;

    g_eth_initialized = 1;
    g_eth_info.state = ETH_CONN_DISCONNECTED;
    Ethernet_UpdateState(ETH_CONN_DISCONNECTED);

    return ETHERNET_OK;
}

Ethernet_Status_t Ethernet_Connect(const char *server_ip, uint16_t server_port)
{
    if (!server_ip || server_port == 0 || !g_eth_initialized) return ETHERNET_ERR_PARAM;

    strncpy(g_eth_config.server_ip, server_ip, sizeof(g_eth_config.server_ip) - 1);
    g_eth_config.server_port = server_port;

    if (W5500_Init() != W5500_OK) {
        printf("[ETH] W5500 init failed\r\n");
        return ETHERNET_ERR_INIT;
    }

    uint8_t dip[4] = {0};
    ParseIPv4(g_eth_config.server_ip, dip);

    if (W5500_TCP_Connect((uint8_t)IAP_ETH_SOCKET_ID, dip, g_eth_config.server_port, (uint16_t)IAP_ETH_LOCAL_PORT) != W5500_OK) {
        Ethernet_UpdateState(ETH_CONN_DISCONNECTED);
        g_eth_info.last_error = ETHERNET_ERR_CONNECT;
        return ETHERNET_ERR_CONNECT;
    }

    /* 连接成功 */
    strncpy(g_eth_info.remote_ip, g_eth_config.server_ip, sizeof(g_eth_info.remote_ip) - 1);
    g_eth_info.remote_port = g_eth_config.server_port;
    g_eth_info.last_activity = HAL_GetTick();
    g_eth_info.total_sent = 0;
    g_eth_info.total_recv = 0;
    g_eth_info.reconnect_count = 0;
    Ethernet_UpdateState(ETH_CONN_CONNECTED);

    return ETHERNET_OK;
}

Ethernet_Status_t Ethernet_Disconnect(void)
{
    if (!g_eth_initialized) return ETHERNET_ERR_INIT;
    (void)W5500_TCP_Disconnect((uint8_t)IAP_ETH_SOCKET_ID);
    Ethernet_UpdateState(ETH_CONN_DISCONNECTED);
    memset(&g_eth_info, 0, sizeof(g_eth_info));
    return ETHERNET_OK;
}

Ethernet_Status_t Ethernet_Send(const uint8_t *data, uint16_t len)
{
    if (!g_eth_initialized || !data || len == 0) return ETHERNET_ERR_PARAM;
    if (g_eth_state != ETH_CONN_CONNECTED) return ETHERNET_ERR_INIT;

    if (W5500_TCP_Send((uint8_t)IAP_ETH_SOCKET_ID, data, len) != W5500_OK) {
        return ETHERNET_ERR_CONNECT;
    }

    g_eth_info.total_sent += len;
    g_eth_info.last_activity = HAL_GetTick();
    return ETHERNET_OK;
}

int Ethernet_Recv(uint8_t *buffer, uint16_t max_len, uint32_t timeout_ms)
{
    if (!g_eth_initialized || !buffer || max_len == 0) return -1;
    if (g_eth_state != ETH_CONN_CONNECTED) return -1;

    int n = W5500_TCP_Recv((uint8_t)IAP_ETH_SOCKET_ID, buffer, max_len, timeout_ms);
    if (n > 0) {
        g_eth_info.total_recv += (uint32_t)n;
        g_eth_info.last_activity = HAL_GetTick();
        if (g_rx_callback) {
            g_rx_callback((const uint8_t*)buffer, (uint16_t)n);
        }
    }
    return n;
}

Ethernet_Status_t Ethernet_GetInfo(Ethernet_Conn_Info_t *info)
{
    if (!info || !g_eth_initialized) return ETHERNET_ERR_PARAM;
    memcpy(info, &g_eth_info, sizeof(Ethernet_Conn_Info_t));
    info->state = g_eth_state;
    return ETHERNET_OK;
}

Ethernet_Conn_State_t Ethernet_GetState(void)
{
    return g_eth_state;
}

void Ethernet_Process(void)
{
    if (!g_eth_initialized) return;

    uint32_t now = HAL_GetTick();
    if (g_eth_state == ETH_CONN_CONNECTED) {
        if ((now - g_eth_info.last_activity) > ETH_IDLE_TIMEOUT) {
            Ethernet_UpdateState(ETH_CONN_DISCONNECTED);
            g_last_reconnect_time = now;
        }
        return;
    }

    if (g_eth_state != ETH_CONN_DISCONNECTED && g_eth_state != ETH_CONN_CONNECTING) {
        return;
    }

    if ((now - g_last_reconnect_time) > ETH_RECONNECT_INTERVAL) {
        g_last_reconnect_time = now;
        (void)Ethernet_Connect(g_eth_config.server_ip, g_eth_config.server_port);
    }
}

Ethernet_Status_t Ethernet_KeepAlive(void)
{
    uint8_t heartbeat = 0x00;
    return Ethernet_Send(&heartbeat, 1);
}

Ethernet_Status_t Ethernet_Reconnect(void)
{
    (void)Ethernet_Disconnect();
    HAL_Delay(50);
    return Ethernet_Connect(g_eth_config.server_ip, g_eth_config.server_port);
}

