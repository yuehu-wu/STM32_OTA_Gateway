#ifndef __NETWORK_CONFIG_H
#define __NETWORK_CONFIG_H

/*
 * 默认网络参数：你需要按自己局域网修改。
 * 要求：PC服务器与设备在同一网段（至少能路由到）。
 */

/* PC 服务器（目标） */
#ifndef IAP_ETH_SERVER_IP
#define IAP_ETH_SERVER_IP        "192.168.1.100"
#endif

#ifndef IAP_ETH_SERVER_PORT
#define IAP_ETH_SERVER_PORT      8080
#endif

/* W5500 本地（设备侧） */
#ifndef IAP_ETH_LOCAL_IP
#define IAP_ETH_LOCAL_IP         "192.168.1.50"
#endif

#ifndef IAP_ETH_SUBNET_MASK
#define IAP_ETH_SUBNET_MASK      "255.255.255.0"
#endif

#ifndef IAP_ETH_GATEWAY
#define IAP_ETH_GATEWAY           "0.0.0.0"
#endif

/* 本地端口（源端口） */
#ifndef IAP_ETH_LOCAL_PORT
#define IAP_ETH_LOCAL_PORT       5000
#endif

/* 只使用一个 socket */
#ifndef IAP_ETH_SOCKET_ID
#define IAP_ETH_SOCKET_ID        0
#endif

/* 设备 MAC（随便起一个即可，建议和同网段其他设备不冲突） */
#define IAP_ETH_MAC0  0x00
#define IAP_ETH_MAC1  0x08
#define IAP_ETH_MAC2  0xDC
#define IAP_ETH_MAC3  0x00
#define IAP_ETH_MAC4  0x00
#define IAP_ETH_MAC5  0x01

#endif /* __NETWORK_CONFIG_H */

