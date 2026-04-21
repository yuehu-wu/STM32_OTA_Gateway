/**
 * =====================================================================
 * IAP-OTA 项目 - main.c 初始化完成说明
 * =====================================================================
 * 
 * 2026-03-17 版本更新
 */

/* ======================== 主要更新内容 ======================== */

✅ 已在 main.c 中添加完整初始化:

1. 新增头文件
   └─ #include "w25q64.h"
   └─ #include "comm_interface.h"
   └─ #include "wifi_module.h"
   └─ #include "ethernet_driver.h"

2. 时钟和外设初始化函数
   └─ MX_UART1_Init() - UART1 (115200, RX 中断)
   └─ MX_UART2_Init() - UART2 WiFi 模块 (115200)
   └─ MX_SPI2_Init() - SPI2 W25Q64 (18MHz)

3. 系统初始化函数
   └─ System_Init_All() - 初始化 W25Q64、UART、WiFi、以太网
   └─ System_Process() - 后台处理函数

4. GPIO 配置
   └─ PA9/PA10 - UART1 (TX/RX)
   └─ PA2/PA3 - UART2 (TX/RX)
   └─ PB13/PB14/PB15 - SPI2 (CLK/MISO/MOSI)
   └─ PB15 - W25Q64 CS (GPIO 输出)

5. 中断处理
   └─ HAL_UART_RxCpltCallback() - UART 接收中断
   └─ fputc() - printf 重定向到 UART1

/* ======================== 初始化序列 ======================== */

main() 执行顺序:
  1. HAL_Init() - HAL 库初始化
  2. SystemClock_Config() - 系统时钟配置 (72MHz)
  3. MX_GPIO_Init() - GPIO 初始化 (包括 UART、SPI 引脚)
  4. MX_UART1_Init() - UART1 初始化
  5. MX_UART2_Init() - UART2 初始化
  6. MX_SPI2_Init() - SPI2 初始化
  7. System_Init_All() - 初始化所有驱动和系统
  8. 主循环 - 处理通讯和事件

/* ======================== 系统状态和命令处理 ======================== */

初始化完成后:

✓ W25Q64 Flash 被识别并初始化
✓ UART1 处于接收中断模式，等待命令
✓ WiFi 模块初始化 (如果硬件连接)
✓ 以太网驱动初始化 (如果 WiFi 连接)

主循环功能:
├─ 接收 UART 通讯帧
├─ 解析和执行命令:
│  ├─ 0x0001: HEARTBEAT
│  ├─ 0x0010: OTA_START
│  └─ 0x0015: OTA_BOOTLOADER
├─ 处理后台事件 (WiFi、以太网等)
└─ 每5秒打印系统状态

/* ======================== 编译和调试 ======================== */

编译:
  1. 在 Keil 中打开 IAP-OTA-Project.uvprojx
  2. 点击 "Build Project" 完全重新编译
  3. 应该没有错误 (可能有警告)

如果编译错误:
  ✗ 提示找不到头文件
    → 确保 Interface 目录已添加到包含路径
    → 检查文件是否在 Interface/ 目录下

烧写和测试:
  1. 连接 STLink v2 到开发板
  2. 点击 "Download" 或 Flash → Download
  3. 打开串口助手 (COM 口 115200 baud)
  4. 应该看到初始化消息

预期输出:
  ================== IAP-OTA System Init ==================
  [INIT] Initializing W25Q64 Flash...
  [OK] W25Q64 initialized successfully
    - JEDEC ID: 0xEF4017
    - Capacity: 8 MB
    - Total Pages: 32768
  [INIT] Initializing UART Communication...
  [OK] UART Communication initialized
  [INIT] Initializing WiFi Module...
  [OK] WiFi module initialized
  [INIT] Initializing Ethernet Driver...
  [OK] Ethernet driver initialized
  ========================================================
  [INFO] System initialization completed
  
  [TEST] Creating test communication frame...
  [OK] Frame created successfully (CRC16=0xXXXX)
  
  [INFO] System ready. Waiting for commands...

/* ======================== 功能验证 ======================== */

测试 W25Q64:
  ✓ 初始化消息显示 JEDEC ID: 0xEF4017
  ✓ 系统状态中 Flash Busy 状态正确

测试 UART 通讯:
  1. 用串口助手发送 HEARTBEAT 帧 (cmd=0x0001)
  2. 应该在终端看到 "[RX] Received frame" 消息

测试系统状态:
  ✓ 每5秒输出 [STATUS] 消息
  ✓ 显示正常运行时间、连接状态、Flash 状态

/* ======================== 主要函数详解 ======================== */

System_Init_All():
  ├─ 初始化 W25Q64 Flash
  │  └─ 读取并验证 JEDEC ID
  ├─ 初始化 UART 通讯接口
  │  └─ 设置为 COMM_UART 模式
  ├─ 初始化 WiFi 模块
  │  └─ 读取配置 (SSID/密码)
  └─ 初始化以太网驱动
     └─ 配置服务器 IP 和端口

System_Process():
  ├─ Comm_Network_Process() - 处理通讯事件
  ├─ WiFi_Process() - 处理 WiFi 事件
  ├─ Ethernet_Process() - 处理以太网事件
  └─ 监控连接状态变化

主循环处理:
  ├─ System_Process() - 每10ms 处理后台事件
  ├─ Comm_RecvFrame() - 等待接收通讯帧 (100ms 超时)
  ├─ 命令处理 - 根据命令码执行相应操作
  └─ 状态输出 - 每5秒输出系统状态

/* ======================== 后续定制 ======================== */

需要修改的部分:

1. WiFi 配置 (System_Init_All 函数):
   strcpy(wifi_config.ssid, "MyWiFi");        // 改为实际 SSID
   strcpy(wifi_config.password, "password");  // 改为实际密码

2. 以太网服务器配置 (System_Init_All 函数):
   strcpy(eth_config.server_ip, "192.168.1.100");  // 改为实际 IP
   eth_config.server_port = 8080;                  // 改为实际端口

3. 命令处理 (main 函数的 while 循环):
   case 0x0010:  // OTA_START
       // TODO: 实现实际的 OTA 升级逻辑

4. OTA 流程集成 (TODO):
   ├─ 接收固件数据
   ├─ 写入 W25Q64 或内部 Flash
   ├─ 校验固件完整性
   └─ 重启进入 Bootloader

/* ======================== 调试建议 ======================== */

1. 使用 printf() 输出调试信息
   printf("[DEBUG] Variable = 0x%02X\r\n", variable);

2. 检查 W25Q64 连接
   → 在 System_Init_All 中查看 JEDEC ID
   → ID 应该是 0xEF4017

3. UART 通讯测试
   → 从串口助手发送测试帧
   → 查看接收回调是否被触发

4. WiFi 连接调试
   → 检查 UART2 是否正常通讯
   → 查看 AT 命令响应

5. 性能监控
   → 定期检查堆内存使用
   → 监控任务堆栈
   → 检查是否有内存泄漏

/* ======================== 问题排查 ======================== */

问题: 串口没有输出
解决:
  ✓ 检查 UART1 波特率是否为 115200
  ✓ 确认 PA9(TX) 的连接正确
  ✓ 检查 USB-TTL 转接器

问题: W25Q64 初始化失败
解决:
  ✓ 检查 SPI 时钟频率 (18MHz)
  ✓ 验证 CS 脚连接 (PB15)
  ✓ 检查 VCC 电源 (3.3V)

问题: 编译错误:找不到头文件
解决:
  ✓ 确保 Interface/ 目录在 Keil 包含路径中
  ✓ 检查文件是否存在于该目录
  ✓ 重新加载项目

*/
