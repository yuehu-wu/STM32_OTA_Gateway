#ifndef __IAP_IMAGE_H
#define __IAP_IMAGE_H

#include <stdint.h>
#include "iap_flags.h"

typedef struct {
    uint32_t magic;      /* 0x494D4748 = 'IMGH' */
    uint16_t hdr_ver;    /* 0x0001 */
    uint16_t rsv0;
    uint32_t image_size; /* bin大小 */
    uint32_t image_crc32;
    uint32_t build_id;   /* 可由上位机填写 */
    uint32_t rsv1[10];
    uint32_t hdr_crc32;  /* 对header前面字段CRC32 */
} IAP_ImageHeader_t;

int IAP_Image_ReadHeader(IAP_Slot_t slot, IAP_ImageHeader_t *out);
int IAP_Image_WriteHeader(IAP_Slot_t slot, const IAP_ImageHeader_t *in);
int IAP_Image_EraseSlot(IAP_Slot_t slot, uint32_t bytes);
int IAP_Image_WriteData(IAP_Slot_t slot, uint32_t offset, const uint8_t *data, uint32_t len);
int IAP_Image_Verify(IAP_Slot_t slot, uint32_t *out_size, uint32_t *out_crc32);

#endif /* __IAP_IMAGE_H */

