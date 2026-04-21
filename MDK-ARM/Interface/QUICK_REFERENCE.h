/**
 * =====================================================================
 * IAP-OTA 项目 - 快速参考卡
 * =====================================================================
 * 
 * 快速查询新增功能和接口
 */

/* ======================== 新增驱动模块 ======================== */

│ 模块名 │ 文件 │ 功能 │ 行数 │
├────────┼──────┼──────┼──────┤
│ W25Q64 │ w25q64.h/c │ 外部 Flash 驱动 │ ~750 │
│ 通讯 │ comm_interface.h/c │ 统一通讯接口 │ ~850 │
│ WiFi │ wifi_module.h/c │ WiFi 模块驱动 │ ~900 │
│ 以太网 │ ethernet_driver.h/c │ 以太网驱动 │ ~700 │


/* ======================== 核心 API 速查 ======================== */

W25Q64 Flash:
  W25Q64_Init()                  → 初始化 Flash
  W25Q64_Read(addr, buf, len)    → 读取数据
  W25Q64_Write(addr, buf, len)   → 写入数据
  W25Q64_SectorErase(addr)       → 擦除 4KB
  W25Q64_ReadID(info)            → 读取芯片 ID

UART 通讯:
  Comm_Init(config)              → 初始化通讯
  Comm_CreateFrame(...)          → 创建帧
  Comm_SendFrame(iface, frame)   → 发送帧
  Comm_RecvFrame(iface, ...)     → 接收帧
  Comm_VerifyFrame(frame)        → 校验帧

WiFi 模块:
  WiFi_Init(config, ...)         → 初始化 WiFi
  WiFi_Connect(ssid, pwd)        → 连接网络
  WiFi_TCP_Connect(&id, ...)     → TCP 连接
  WiFi_TCP_Send(id, data, len)   → 发送数据
  WiFi_GetState()                → 获取状态

以太网:
  Ethernet_Init(config, ...)     → 初始化以太网
  Ethernet_Connect(ip, port)     → 连接服务器
  Ethernet_Send(data, len)       → 发送数据
  Ethernet_Recv(buf, len, ...)   → 接收数据


/* ======================== 硬件引脚映射 ======================== */

UART1 (调试/主通讯):
  PA9  → TX (发送)
  PA10 → RX (接收)
  波特率: 115200

UART2 (WiFi 模块):
  PA2  → TX
  PA3  → RX
  波特率: 115200

SPI2 (W25Q64):
  PB13 → CLK (时钟)
  PB14 → MISO (接收)
  PB15 → MOSI / CS (发送/芯片选)
  频率: ≤50MHz


/* ======================== 命令码定义 ======================== */

0x0001 - HEARTBEAT        心跳包
0x0002 - INFO_REQUEST     设备信息查询
0x0003 - INFO_RESPONSE    设备信息响应
0x0010 - OTA_START        OTA 开始
0x0011 - OTA_DATA         OTA 数据包
0x0012 - OTA_FINISH       OTA 完成
0x0013 - OTA_VERIFY       OTA 校验
0x0014 - OTA_STATUS       OTA 状态查询
0x0015 - OTA_BOOTLOADER   进入 Bootloader


/* ======================== 通讯帧格式 ======================== */

[Header: 2B] [CMD: 2B] [LEN: 2B] [Data: NB] [Res: 4B] [CRC: 2B] [Footer: 2B]
[0xAA, 0xBB] [...] [...] [...] [0x00] [0xXXXX] [0xCC, 0xDD]


/* ======================== 接口类型 ======================== */

COMM_UART        = 0  /* 直接 UART 通讯 */
COMM_WIFI_UART   = 1  /* 通过 WiFi UART 通讯 */
COMM_ETHERNET    = 2  /* 以太网通讯 */


/* ======================== WiFi 连接状态 ======================== */

WIFI_STATE_DISCONNECTED  = 0
WIFI_STATE_CONNECTING    = 1
WIFI_STATE_CONNECTED     = 2
WIFI_STATE_IP_ASSIGNED   = 3


/* ======================== 以太网连接状态 ======================== */

ETH_CONN_DISCONNECTED = 0
ETH_CONN_CONNECTING   = 1
ETH_CONN_CONNECTED    = 2


/* ======================== W25Q64 指令集 ======================== */

0x06 - WRITE_ENABLE      写使能
0x03 - READ_DATA         读数据
0x0B - FAST_READ         快速读
0x02 - PAGE_PROGRAM      页编程 (256B)
0x20 - SECTOR_ERASE      扇区擦除 (4KB)
0xD8 - BLOCK_ERASE       块擦除 (64KB)
0xC7 - CHIP_ERASE        整片擦除
0x9F - READ_JEDEC_ID     读 JEDEC ID


/* ======================== 常用错误码 ======================== */

W25Q64 错误:
  W25Q64_OK            = 0   成功
  W25Q64_ERR_INIT      = 1   初始化失败
  W25Q64_ERR_TIMEOUT   = 2   超时
  W25Q64_ERR_ID        = 3   ID 识别失败
  W25Q64_ERR_ADDR      = 4   地址错误
  W25Q64_ERR_WRITE     = 5   写入失败
  W25Q64_ERR_READ      = 6   读取失败

Comm 错误:
  COMM_OK              = 0   成功
  COMM_ERR_INIT        = 1   初始化失败
  COMM_ERR_TX          = 2   发送失败
  COMM_ERR_RX          = 3   接收失败
  COMM_ERR_TIMEOUT     = 4   超时
  COMM_ERR_INVALID     = 5   无效参数

WiFi 错误:
  WIFI_OK              = 0   成功
  WIFI_ERR_INIT        = 1   初始化失败
  WIFI_ERR_UART        = 2   UART 错误
  WIFI_ERR_AT_CMD      = 3   AT 命令错误
  WIFI_ERR_TIMEOUT     = 4   超时
  WIFI_ERR_PARAM       = 5   参数错误
  WIFI_ERR_CONNECT     = 6   连接失败

以太网错误:
  ETHERNET_OK          = 0   成功
  ETHERNET_ERR_INIT    = 1   初始化失败
  ETHERNET_ERR_WIFI    = 2   WiFi 错误
  ETHERNET_ERR_CONNECT = 3   连接失败
  ETHERNET_ERR_TIMEOUT = 4   超时
  ETHERNET_ERR_PARAM   = 5   参数错误


/* ======================== 初始化序列 ======================== */

1. HAL_Init()                    初始化 HAL
2. SystemClock_Config()          配置时钟
3. MX_GPIO_Init()                初始化 GPIO
4. MX_USART1_UART_Init()         初始化 UART1
5. MX_USART2_UART_Init()         初始化 UART2 (WiFi)
6. MX_SPI2_Init()                初始化 SPI2
7. W25Q64_Init()                 初始化 W25Q64
8. Comm_Init(...)                初始化通讯


/* ======================== 应用开发流程 ======================== */

Step 1: 接收 OTA 升级命令
Step 2: 根据接口类型 (UART/WiFi/以太网) 接收固件
Step 3: 写入 W25Q64 外部 Flash (可选) 或内部 Flash
Step 4: CRC16 校验固件完整性
Step 5: 更新版本信息到参数区
Step 6: 重启进入 Bootloader
Step 7: Bootloader 验证并切换固件


/* ======================== 调试技巧 ======================== */

• 使用 printf() 输出调试信息 (通过 UART1)
• 使用 W25Q64 的唯一 ID 标识不同的模块
• 定期检查 WiFi 信号强度
• 监控内存使用情况 (堆溢出)
• 设置看门狗防止卡死


/* ======================== 性能指标 ======================== */

W25Q64 写入速度:
  页编程: ~1 页/ms (256 字节)
  扇区擦除: 60-100 ms
  块擦除: 0.8-2 秒

UART 通讯:
  最大速率: 115200 baud ≈ 14.4 KB/s

WiFi 通讯 (ESP8266):
  TCP 吞吐量: 1-2 Mbps (实际)
  延迟: 10-50 ms

以太网 (通过 WiFi):
  依赖于 WiFi 质量


/* ======================== 灵感和参考 ======================== */

更多信息请查看:
  • w25q64.h - W25Q64 数据手册注解
  • comm_interface.h - 协议详细说明
  • wifi_module.h - ESP8266 AT 命令集
  • INTEGRATION_GUIDE.h - 完整集成指南
  • PROJECT_SUMMARY.h - 项目总体情况

*/
