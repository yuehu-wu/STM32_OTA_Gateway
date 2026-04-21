/**
 * =====================================================================
 * IAP-OTA 项目 - 编译前准备清单
 * =====================================================================
 */

/* ======================== 文件完整性检查 ======================== */

✓ 驱动程序文件 (MDK-ARM/Interface/):
  ✓ w25q64.h/c               W25Q64 Flash 驱动
  ✓ comm_interface.h/c       UART 通讯接口
  ✓ wifi_module.h/c          WiFi 模块驱动
  ✓ ethernet_driver.h/c      以太网驱动

✓ 项目配置文件:
  ✓ IAP-OTA-Project.uvprojx  Keil 项目配置
  ✓ Core/Src/main.c          主程序 (已更新初始化)
  ✓ Core/Inc/main.h          主头文件

✓ 文档文件:
  ✓ INTEGRATION_GUIDE.h       集成指南
  ✓ PROJECT_SUMMARY.h        项目总结
  ✓ QUICK_REFERENCE.h        快速参考
  ✓ MAIN_INIT_NOTES.h        初始化说明
  ✓ 此文件                    编译检查清单

/* ======================== 编译前配置检查 ======================== */

□ 包含路径设置
  在 Keil Project Options 中:
  └─ C/C++ → Include Paths
     └─ 添加: .\Interface     (或相对路径指向 Interface 目录)
     └─ 或   ../MDK-ARM/Interface

□ 项目文件组检查
  在 Keil Project 中:
  └─ Interface 分组包含所有 .h 和 .c 文件
  └─ 确保不遗漏任何驱动文件

□ 编译器设置 ✓
  └─ ARM Compiler v5.06 (已配置)
  └─ 优化级别: -O2 (平衡速度和大小)
  └─ 警告级别: Level 3 (推荐)

/* ======================== 代码检查 ======================== */

main.c 的关键内容:
✓ 包含新增驱动头文件
✓ MX_UART1_Init() - UART1 初始化 + RX 中断
✓ MX_UART2_Init() - UART2 初始化
✓ MX_SPI2_Init() - SPI2 初始化
✓ System_Init_All() - 初始化 W25Q64、通讯、WiFi、以太网
✓ System_Process() - 后台处理
✓ HAL_UART_RxCpltCallback() - 中断处理
✓ fputc() - printf 重定向
✓ 主循环处理通讯命令

GPIO 配置检查:
✓ PA9 (UART1 TX)  - AF_PP 输出
✓ PA10 (UART1 RX) - 浮空输入
✓ PA2 (UART2 TX)  - AF_PP 输出
✓ PA3 (UART2 RX)  - 浮空输入
✓ PA5 (SPI1 CLK)  - AF_PP 输出
✓ PA6 (SPI1 MISO) - AF_PP 输出
✓ PA7 (SPI1 MOSI) - AF_PP 输出
✓ PA4 (W25Q64 CS) - GPIO PP 输出（初始化为高）

时钟配置检查:
✓ USART1 时钟已启用
✓ USART2 时钟已启用
✓ SPI1 时钟已启用
✓ GPIO 端口时钟已启用

/* ======================== 预期编译结果 ======================== */

编译输出应该如下:
  Compiling w25q64.c...
  Compiling comm_interface.c...
  Compiling wifi_module.c...
  Compiling ethernet_driver.c...
  Compiling main.c...
  ...
  Linking...
  "...IAP-OTA-Project.axf"
  --strict --summary_all --info summarysizes --info totals --info sizes --info veneers --list "IAP-OTA-Project.map" -o IAP-OTA-Project.axf
  Program Size: Code=XXXX RO-data=XXXX RW-data=XXXX ZI-data=XXXX
  Done

错误会导致编译失败，例如:
  ✗ Error: L6200E: Symbol ... undefined in ...
    → 表示缺少文件或函数定义
  ✗ Error: C3866: struct initializer needs curly braces
    → 语法错误，检查初始化代码

/* ======================== 第一次编译调试建议 ======================== */

如果编译成功但功能异常:

□ 检查中断是否启用
  → 确保 NVIC 中断优先级已设置
  → 检查 stm32f1xx_it.c 是否有相应中断处理

□ 检查时钟频率
  → SystemClock_Config() 应该输出 72MHz
  → UART 波特率 = 时钟 / 16 / 分频系数

□ 检查外设复位
  → UART、SPI 是否被正确复位和初始化
  → GPIO 是否正确配置

□ 内存可用性
  → 内部 RAM: 20KB (STM32F103C8)
  → 驱动程序对象占用 < 5KB
  → 应用程序足够的堆栈空间

/* ======================== 硬件连接验证 ======================== */

连接检查:
□ UART1 (PA9/PA10)
  ├─ PA9 → USB-TTL TX
  ├─ PA10 ← USB-TTL RX
  └─ GND → USB-TTL GND

□ UART2 (PA2/PA3) - WiFi 模块
  ├─ PA2 → ESP8266 RX
  ├─ PA3 ← ESP8266 TX
  ├─ GND → ESP8266 GND
  └─ 3.3V ← ESP8266 VCC (需要稳压)

□ SPI1 (PA5/6/7) - W25Q64
  ├─ PA5 → W25Q64 CLK
  ├─ PA6 ← W25Q64 MISO
  ├─ PA7 → W25Q64 MOSI/CS
  ├─ PA4 → W25Q64 CS (GPIO输出，初始化为高)
  ├─ GND → W25Q64 GND
  └─ 3.3V → W25Q64 VCC

□ 调试器连接
  ├─ STLink SWD → STM32F103 SWD 接口
  └─ 确保连接稳固

/* ======================== 第一次烧写步骤 ======================== */

1. 编译项目 (Build)
   └─ Ctrl+F7 或 Project → Build Target

2. 检查输出窗口没有错误
   └─ 应该显示 "Done" 或成功消息

3. 连接开发板和 STLink

4. 烧写程序
   └─ Flash → Download
   └─ 或 Ctrl+F8
   └─ 应该显示 "Downloaded successfully"

5. 打开串口监视器
   └─ 波特率: 115200
   └─ 数据位: 8
   └─ 停止位: 1
   └─ 无奇偶校验

6. 重启开发板或按复位按钮
   └─ 应该看到初始化消息

预期看到的输出:
  ================== IAP-OTA System Init ==================
  [INIT] Initializing W25Q64 Flash...
  [OK] W25Q64 initialized successfully
    - JEDEC ID: 0xEF4017
    - Capacity: 8 MB
    - Total Pages: 32768
  ...

如果没有输出:
  ✗ 检查 UART 连接
  ✗ 检查波特率设置
  ✗ 检查是否进入 main 函数

仅显示垃圾字符:
  ✗ 波特率不匹配
  → 改为 9600 或其他速率测试

/* ======================== 后续开发步骤 ======================== */

编译并烧写成功后:

□ 第1阶段: 验证基础功能
  ├─ 通讯测试 (UART 发送/接收)
  ├─ W25Q64 读写测试
  └─ WiFi 连接测试 (如果有模块)

□ 第2阶段: 集成 OTA 流程
  ├─ 实现固件下载功能
  ├─ 集成 IAP 管理器
  └─ 测试完整 OTA 升级

□ 第3阶段: 可靠性增强
  ├─ 添加故障恢复
  ├─ 集成看门狗
  └─ 性能优化

□ 第4阶段: PC 工具开发
  ├─ 开发上位机程序
  ├─ 实现固件管理工具
  └─ 自动化测试脚本

/* ======================== 快速命令参考 ======================== */

Keil 快捷键:
  F6     - 全量编译
  F7     - 增量编译
  F8     - 烧写程序
  F5     - 调试模式
  Ctrl+K - 打开 Build Output

常用菜单:
  Project → Build Target
  Flash → Download
  Debug → Start/Stop Debugger
  View → Debug Windows

/* ======================== 联系方式和帮助 ======================== */

问题诊断步骤:
1. 检查编译日志是否有错误
2. 查看 main.c 的初始化代码
3. 验证硬件连接
4. 使用调试器断点调试
5. 查看各个驱动的头文件注释

常见问题解决:
✗ 编译错误 → 检查文件包含路径
✗ 烧写失败 → 检查调试器连接
✗ 运行异常 → 使用 printf 调试
✗ 通讯问题 → 验证波特率和引脚

附加资源:
├─ INTEGRATION_GUIDE.h - 详细集成说明
├─ QUICK_REFERENCE.h   - API 快速查询
└─ PROJECT_SUMMARY.h   - 项目完整文档

*/
