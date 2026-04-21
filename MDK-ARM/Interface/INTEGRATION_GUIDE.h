/**
 * =====================================================================
 * IAP-OTA 项目 - 完整通讯架构集成指南
 * =====================================================================
 * 
 * 本文档说明如何在 IAP-OTA 项目中集成 WiFi、以太网和 W25Q64 模块
 * 
 * 作者: GitHub Copilot
 * 日期: 2026-03-17
 */

/* ======================== 项目架构总览 ======================== 

┌─────────────────────────────────────────────────────────────┐
│                    IAP-OTA 三层通讯架构                      │
└─────────────────────────────────────────────────────────────┘

                        应用层 (Application)
                        ├─ OTA 升级管理
                        ├─ 固件版本管理
                        └─ 设备状态报告

                        通讯接口层 (Comm Interface)
        ┌───────────────────┼───────────────────┐
        │                   │                   │
      UART            WiFi (TCP)           以太网 (TCP)
     115200           WiFi 模块             转发模块
                    (ESP8266/ESP01)      (via WiFi)

        │                   │                  │
        └───────────────────┼──────────────────┘
                            │
                      协议层 (Protocol)
                      ├─ 帧格式: [Header|CMD|LEN|DATA|Reserved|CRC16|Footer]
                      ├─ CRC16-MODBUS 校验
                      └─ 命令码: 0x0001-0x0014


外部存储 (External Storage)
        │
     W25Q64 (8MB)
    SPI Flash
    (可选OTA固件存储)

*/

/* ======================== 文件清单 ======================== 

Interface/ 目录下的新驱动程序:

1. w25q64.h/c
   - W25Q64 SPI Flash 驱动
   - 功能: 读写擦除, 容量检测, 状态管理
   
2. comm_interface.h/c
   - 统一通讯接口层
   - 支持: UART, WiFi (TCP), 以太网 (TCP)
   - 功能: 帧打包/解包, CRC16 校验, 多接口管理

3. wifi_module.h/c
   - WiFi 模块 (ESP8266/ESP01) 驱动
   - 接口: UART (115200 baud)
   - 功能: 连接管理, TCP 连接, 信号强度检测

4. ethernet_driver.h/c
   - 以太网驱动 (基于 WiFi TCP)
   - 功能: 连接管理, 数据收发, 状态监控

*/

/* ======================== 快速开始 ======================== 

步骤 1: 初始化系统
--------

#include "w25q64.h"
#include "wifi_module.h"
#include "ethernet_driver.h"
#include "comm_interface.h"

int main(void) {
    HAL_Init();
    SystemClock_Config();
    MX_GPIO_Init();
    MX_USART1_UART_Init();
    MX_USART2_UART_Init();
    MX_SPI2_Init();
    
    // 初始化 W25Q64
    if (W25Q64_Init() != W25Q64_OK) {
        printf("W25Q64 init failed\r\n");
    }
    
    // 初始化 UART 通讯
    Comm_Config_t uart_config = {
        .interface = COMM_UART,
        .baud_rate = 115200,
        .rx_callback = NULL,
        .status_callback = NULL,
    };
    if (Comm_Init(&uart_config) != COMM_OK) {
        printf("UART init failed\r\n");
    }
    
    // 主循环
    while(1) {
        // 处理后台事件
        Comm_Network_Process();
        Ethernet_Process();
        
        HAL_Delay(10);
    }
}


步骤 2: 配置 WiFi (可选)
--------

// WiFi 初始化
WiFi_Config_t wifi_config = {
    .module_type = WIFI_MODULE_ESP8266,
    .uart_baud = 115200,
    .ssid = "MyWiFi",
    .password = "password123",
    .server_ip = "192.168.1.100",
    .server_port = 8080,
};

WiFi_Status_t status = WiFi_Init(&wifi_config, 
                                  wifi_state_callback, 
                                  wifi_rx_callback, 
                                  wifi_conn_callback);

if (status == WIFI_OK) {
    // 连接 WiFi
    WiFi_Connect("MyWiFi", "password123");
    HAL_Delay(5000);
    
    // 创建 TCP 连接
    uint8_t conn_id;
    WiFi_TCP_Connect(&conn_id, "192.168.1.100", 8080);
}


步骤 3: 配置以太网 (可选)
--------

Ethernet_Config_t eth_config = {
    .server_ip = "192.168.1.100",
    .server_port = 8080,
    .rx_timeout_ms = 5000,
    .tx_timeout_ms = 5000,
};

if (Ethernet_Init(&eth_config, 
                  ethernet_state_callback, 
                  ethernet_rx_callback) == ETHERNET_OK) {
    // 连接到服务器
    Ethernet_Connect("192.168.1.100", 8080);
}


步骤 4: 发送/接收数据
--------

// 创建通讯帧
uint8_t data[256] = {...};
Comm_Frame_t frame;
Comm_CreateFrame(0x0001, data, 10, &frame);

// 通过 UART 发送
Comm_SendFrame(COMM_UART, &frame);

// 接收数据
Comm_Frame_t recv_frame;
if (Comm_RecvFrame(COMM_UART, &recv_frame, 1000) == COMM_OK) {
    printf("Received: cmd=0x%04X, len=%d\r\n", 
           recv_frame.cmd, recv_frame.len);
}

// 通过以太网发送
Ethernet_Send((uint8_t*)&frame, sizeof(frame));

// 通过以太网接收
uint8_t rx_buf[512];
int len = Ethernet_Recv(rx_buf, sizeof(rx_buf), 1000);

*/

/* ======================== 硬件连接 ======================== 

UART1 (调试和主通讯)
├─ TX: PA9
├─ RX: PA10
└─ 波特率: 115200

UART2 (WiFi 模块)
├─ TX: PA2  
├─ RX: PA3
└─ 波特率: 115200

SPI2 (W25Q64 Flash)
├─ CLK: PB13
├─ MOSI: PB15
├─ MISO: PB14
├─ CS: PB15 (GPIO, 输出)
└─ 频率: 最高 50MHz

WiFi 模块 (ESP8266/ESP01) - 连接到 UART2
├─ GND: GND
├─ 3.3V: 3.3V (注: 需要稳定电源)
├─ TX: UART2 RX
├─ RX: UART2 TX
└─ 特压: 复位脚 + 0.1uF 电容

W25Q64 模块 - 连接到 SPI2
├─ GND: GND
├─ VCC: 3.3V
├─ CS: PB15
├─ CLK: PB13
├─ MOSI: PB15
└─ MISO: PB14

*/

/* ======================== 通讯协议格式 ======================== 

帧结构:
┌─────────┬────────────┬─────────┬────────────┬──────────┬──────────┐
│ Header  │ Command    │ Length  │   Data     │ Reserved │ CRC16    │
│ 2 bytes │ 2 bytes    │ 2 bytes │ N bytes    │ 4 bytes  │ 2 bytes  │
│ 0xAABB  │ 0x0000     │ 0x00N   │ ...        │ 0x00     │ 0xXXXX   │
└─────────┴────────────┴─────────┴────────────┴──────────┴──────────┘

命令码 (Command):
├─ 0x0001: HEARTBEAT - 心跳包
├─ 0x0002: INFO_REQUEST - 设备信息查询
├─ 0x0003: INFO_RESPONSE - 设备信息响应
├─ 0x0010: OTA_START - OTA 开始
├─ 0x0011: OTA_DATA - OTA 数据包
├─ 0x0012: OTA_FINISH - OTA 完成
├─ 0x0013: OTA_VERIFY - OTA 校验
├─ 0x0014: OTA_STATUS - OTA 状态查询
└─ 0x0015: OTA_BOOTLOADER - 进入 Bootloader 模式

CRC16-MODBUS:
├─ 多项式: 0xA001
├─ 初值: 0xFFFF
└─ 包含: Header + CMD + Length + Data + Reserved

*/

/* ======================== Flash W25Q64 分区建议 ======================== 

总容量: 8MB (0x800000)

┌──────────────────────────────────────────────────────────┐
│ STM32F103 内部 Flash (64KB - 用于 Bootloader/App)       │
├──────────┬──────────────────────────────────────────────┤
│ Addr     │ 内容                                          │
├──────────┼──────────────────────────────────────────────┤
│ 0x00000  │ Bootloader (16KB)                            │
│ 0x04000  │ 参数区 (4KB) - flash_partition.h 中定义    │
│ 0x05000  │ 运行区 (12KB) - 临时数据                    │
└──────────┴──────────────────────────────────────────────┘

┌──────────────────────────────────────────────────────────┐
│ W25Q64 外部 Flash (8MB - 可选 OTA 固件存储)             │
├──────────┬──────────────────────────────────────────────┤
│ Addr     │ 内容                                          │
├──────────┼──────────────────────────────────────────────┤
│ 0x000000 │ OTA Download Area A (2MB)                   │
│ 0x200000 │ OTA Download Area B (2MB)                   │
│ 0x400000 │ Firmware History (2MB)                      │
│ 0x600000 │ User Data (2MB)                             │
└──────────┴──────────────────────────────────────────────┘

*/

/* ======================== 错误处理最佳实践 ======================== 

// 1. 总是检查函数返回值
if (W25Q64_Init() != W25Q64_OK) {
    // 处理错误
    printf("Init failed\r\n");
}

// 2. 对长时间操作使用超时
Comm_Status_t status = Comm_RecvFrame(COMM_UART, &frame, 5000); // 5秒超时
if (status == COMM_ERR_TIMEOUT) {
    // 处理超时
}

// 3. 定期检查连接状态
if (!Ethernet_GetState() == ETH_CONN_CONNECTED) {
    // 重新连接
    Ethernet_Reconnect();
}

// 4. 添加看门狗 (可选)
HAL_WWDG_Init(...)

// 5. 日志记录
printf("[COMM] Error: 0x%02X at %s:%d\r\n", error_code, __FILE__, __LINE__);

*/

/* ======================== 测试清单 ======================== 

□ UART 通讯测试
  └─ 发送/接收帧, CRC16 校验验证

□ W25Q64 测试
  └─ 读取 JEDEC ID, 页编程, 扇区擦除

□ WiFi 连接测试 (如果有模块)
  └─ AT 命令响应, WiFi 扫描, TCP 连接

□ 以太网通讯测试
  └─ 数据收发, 连接状态监控

□ 完整 OTA 流程测试
  └─ 固件下载, 验证, 切换启动

*/

#endif /* IAP_OTA_INTEGRATION_GUIDE */
