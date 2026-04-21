# IAP-OTA-Project（A/B 冗余 + 远程升级）

## 目标形态（对应你的描述）

- **boot + app** 两套程序（boot可裸机、app演示“RTOS任务”）
- **三种通讯方式**：UART、ETH(wip+tcp)、WiFi(SPI+OTA)（本仓库里已抽象出统一帧协议；ETH/WiFi链路保留接口，便于接入）
- **协议帧格式**：包头2字节 + 命令2字节 + 总长度2字节 + 数据N字节 + 保留4字节 + CRC16(2字节)
- **FLASH分区 5大区**：BOOT区 / 参数区 / 运行区 / A存储区 / B存储区
- **boot流程**：
  - 上电等待若干秒
  - 等待期间如果收到上位机指令 → 进入永久等待模式，接收 `app.bin`（写入A/B存储区）
  - 等待超时 → 根据参数区标志 `pending_copy`，把A或B搬运到运行区，并跳转运行区执行APP

## 代码落点（关键文件）

- **协议帧（UART侧已可用）**：`MDK-ARM/Interface/comm_interface.h/.c`
- **FLASH分区宏**：`Core/Inc/iap_flash_layout.h`
- **参数/标志区（内部FLASH）**：`Core/Inc/iap_flags.h`、`Core/Src/iap_flags.c`
- **A/B镜像槽（外部W25Q64）**：`Core/Inc/iap_image.h`、`Core/Src/iap_image.c`
- **bootloader主流程**：`Core/Inc/bootloader.h`、`Core/Src/bootloader.c`
- **APP两任务打印（演示）**：`Core/Src/app_tasks.c`（用 `tiny_rtos` 做“任务调度演示”）

## 如何在 Keil 里区分编译 boot / app

这个工程目前通过 **编译宏** 区分入口：

- **boot**：定义宏 `IAP_BUILD_BOOTLOADER`
- **app**：不定义该宏

建议你在 Keil 建两个 Target：

- **Target: Boot**：定义 `IAP_BUILD_BOOTLOADER`，链接地址从 `0x08000000` 开始（BOOT区）
- **Target: App**：不定义 `IAP_BUILD_BOOTLOADER`，链接地址改到 `IAP_RUN_BASE`（运行区）

> 运行区起始地址默认在 `Core/Inc/iap_flash_layout.h` 的 `IAP_RUN_BASE`。
>
> 对于 **STM32F103C8T6（64KB Flash / 20KB RAM）**，已提供两份 scatter 文件：
> - `MDK-ARM/scatter_boot_f103c8.sct`：boot 16KB（`0x08000000`，长度 `0x4000`）
> - `MDK-ARM/scatter_app_f103c8.sct`：app 44KB（`0x08005000`，长度 `0xB000`）

## OTA命令（boot永久等待模式，最小可用集合）

- **`IAP_CMD_OTA_BEGIN (0x0010)`** payload：
  - `slot(1B)`：0=A，1=B
  - `image_size(4B, BE)`
  - `image_crc32(4B, BE)`
- **`IAP_CMD_OTA_DATA (0x0011)`** payload：
  - `offset(4B, BE)`
  - `data(...)`
- **`IAP_CMD_OTA_END (0x0012)`**：无payload；boot会校验外部镜像CRC32，校验OK则写入参数区并置 `pending_copy=1`
- **`IAP_CMD_ENTER_PERMA_WAIT (0x0015)`**：boot等待阶段收到则直接进入永久等待

