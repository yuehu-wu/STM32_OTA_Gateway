/**
 * IAP/OTA Flash layout definition
 *
 * 5大区：
 *  - BOOT区    : MCU内部FLASH（bootloader）
 *  - 参数区    : MCU内部FLASH（标志/参数）
 *  - 运行区    : MCU内部FLASH（当前运行APP）
 *  - A存储区   : 外部FLASH（W25Q64）存放APP镜像A
 *  - B存储区   : 外部FLASH（W25Q64）存放APP镜像B
 *
 * 注意：MCU/容量可变，以下为默认示例（STM32F103 + 外部8MB）。
 *      你可以只改宏定义即可迁移到其它MCU。
 */

#ifndef __IAP_FLASH_LAYOUT_H
#define __IAP_FLASH_LAYOUT_H

#include <stdint.h>

/* ===================== 内部FLASH（示例） ===================== */

/* 内部Flash起始 */
#ifndef IAP_INT_FLASH_BASE
#define IAP_INT_FLASH_BASE            (0x08000000u)
#endif

/* BOOT区大小（给boot加入W5500/网络/搬运逻辑预留） */
#ifndef IAP_BOOT_SIZE
#define IAP_BOOT_SIZE                 (24u * 1024u)
#endif

/* 参数区大小（示例4KB） */
#ifndef IAP_PARAM_SIZE
#define IAP_PARAM_SIZE                (4u * 1024u)
#endif

/* 运行区起始地址 */
#define IAP_RUN_BASE                  (IAP_INT_FLASH_BASE + IAP_BOOT_SIZE + IAP_PARAM_SIZE)

/* 参数区起始地址 */
#define IAP_PARAM_BASE                (IAP_INT_FLASH_BASE + IAP_BOOT_SIZE)

/* ===================== 外部FLASH（W25Q64 8MB） ===================== */

/* 外部Flash起始偏移（W25Q64地址从0开始） */
#ifndef IAP_EXT_FLASH_BASE
#define IAP_EXT_FLASH_BASE            (0x00000000u)
#endif

/* 镜像槽布局（A/B各 3MB，剩余空间可留给日志/配置） */
#ifndef IAP_SLOT_SIZE
#define IAP_SLOT_SIZE                 (3u * 1024u * 1024u)
#endif

#define IAP_SLOT_A_BASE               (IAP_EXT_FLASH_BASE + 0u)
#define IAP_SLOT_B_BASE               (IAP_EXT_FLASH_BASE + IAP_SLOT_SIZE)

/* 槽内镜像头（固定放在槽起始） */
#define IAP_IMAGE_HDR_SIZE            (64u)

/* ===================== 通信命令定义（示例） ===================== */

/* 你可以按需扩展/对齐上位机协议 */
#define IAP_CMD_HEARTBEAT             (0x0001u)
#define IAP_CMD_ENTER_PERMA_WAIT      (0x0015u) /* boot等待时收到则进入永久等待模式 */

#define IAP_CMD_OTA_BEGIN             (0x0010u)
#define IAP_CMD_OTA_DATA              (0x0011u)
#define IAP_CMD_OTA_END               (0x0012u)
#define IAP_CMD_OTA_QUERY             (0x0013u)
#define IAP_CMD_OTA_SET_ACTIVE_SLOT   (0x0014u)

#endif /* __IAP_FLASH_LAYOUT_H */

