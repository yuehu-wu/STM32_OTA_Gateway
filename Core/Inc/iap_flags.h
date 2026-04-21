#ifndef __IAP_FLAGS_H
#define __IAP_FLAGS_H

#include <stdint.h>

typedef enum {
    IAP_SLOT_A = 0,
    IAP_SLOT_B = 1,
} IAP_Slot_t;

typedef struct {
    uint32_t magic;          /* 0x49504150 = 'IPAP' */
    uint16_t version;        /* 0x0001 */
    uint8_t active_slot;     /* IAP_Slot_t */
    uint8_t pending_copy;    /* 1: boot需要把active_slot搬运到运行区 */
    uint32_t image_size;     /* 当前active_slot镜像大小 */
    uint32_t image_crc32;    /* 当前active_slot镜像CRC32 */
    uint32_t boot_count;
    uint32_t reserved[5];
    uint32_t crc32;          /* 对前面所有字段计算CRC32 */
} IAP_Flags_t;

/* 读取/写入标志区（内部FLASH参数区） */
int IAP_Flags_Read(IAP_Flags_t *out);
int IAP_Flags_Write(const IAP_Flags_t *in);
void IAP_Flags_SetDefaults(IAP_Flags_t *f);
int IAP_Flags_IsValid(const IAP_Flags_t *f);

#endif /* __IAP_FLAGS_H */

