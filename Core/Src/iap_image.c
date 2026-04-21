#include "iap_image.h"
#include "iap_flash_layout.h"
#include "w25q64.h"
#include <string.h>

static uint32_t crc32_ieee(const uint8_t *data, uint32_t len)
{
    uint32_t crc = 0xFFFFFFFFu;
    for (uint32_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (uint32_t j = 0; j < 8; j++) {
            uint32_t mask = (uint32_t)-(int32_t)(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

static uint32_t slot_base(IAP_Slot_t slot)
{
    return (slot == IAP_SLOT_B) ? IAP_SLOT_B_BASE : IAP_SLOT_A_BASE;
}

static uint32_t header_crc(const IAP_ImageHeader_t *h)
{
    return crc32_ieee((const uint8_t*)h, (uint32_t)(sizeof(IAP_ImageHeader_t) - sizeof(uint32_t)));
}

int IAP_Image_ReadHeader(IAP_Slot_t slot, IAP_ImageHeader_t *out)
{
    if (!out) return -1;
    if (W25Q64_Read(slot_base(slot), (uint8_t*)out, sizeof(*out)) != W25Q64_OK) return -1;
    if (out->magic != 0x494D4748u) return 1;
    if (out->hdr_ver != 0x0001u) return 1;
    if (out->hdr_crc32 != header_crc(out)) return 1;
    return 0;
}

int IAP_Image_WriteHeader(IAP_Slot_t slot, const IAP_ImageHeader_t *in)
{
    if (!in) return -1;
    IAP_ImageHeader_t tmp;
    memcpy(&tmp, in, sizeof(tmp));
    tmp.magic = 0x494D4748u;
    tmp.hdr_ver = 0x0001u;
    tmp.hdr_crc32 = header_crc(&tmp);

    /* header所在扇区先擦除 */
    if (W25Q64_SectorErase(slot_base(slot)) != W25Q64_OK) return -1;
    if (W25Q64_Write(slot_base(slot), (const uint8_t*)&tmp, sizeof(tmp)) != W25Q64_OK) return -1;
    return 0;
}

int IAP_Image_EraseSlot(IAP_Slot_t slot, uint32_t bytes)
{
    uint32_t base = slot_base(slot);
    if (bytes == 0) return 0;
    if (bytes > IAP_SLOT_SIZE) bytes = IAP_SLOT_SIZE;

    /* 以64KB块擦除为主，尾部不足用扇区擦 */
    uint32_t erased = 0;
    while (erased + W25Q64_BLOCK_SIZE <= bytes) {
        if (W25Q64_BlockErase(base + erased) != W25Q64_OK) return -1;
        erased += W25Q64_BLOCK_SIZE;
    }
    while (erased < bytes) {
        if (W25Q64_SectorErase(base + erased) != W25Q64_OK) return -1;
        erased += W25Q64_SECTOR_SIZE;
    }
    return 0;
}

int IAP_Image_WriteData(IAP_Slot_t slot, uint32_t offset, const uint8_t *data, uint32_t len)
{
    if (!data || len == 0) return -1;
    uint32_t base = slot_base(slot) + IAP_IMAGE_HDR_SIZE;
    if (offset + len > (IAP_SLOT_SIZE - IAP_IMAGE_HDR_SIZE)) return -1;
    if (W25Q64_Write(base + offset, data, len) != W25Q64_OK) return -1;
    return 0;
}

int IAP_Image_Verify(IAP_Slot_t slot, uint32_t *out_size, uint32_t *out_crc32)
{
    IAP_ImageHeader_t h;
    int hr = IAP_Image_ReadHeader(slot, &h);
    if (hr != 0) return hr;

    if (h.image_size == 0 || h.image_size > (IAP_SLOT_SIZE - IAP_IMAGE_HDR_SIZE)) return 1;

    /* 分段读外部FLASH计算CRC32 */
    uint32_t crc = 0xFFFFFFFFu;
    uint8_t buf[512];
    uint32_t remaining = h.image_size;
    uint32_t addr = slot_base(slot) + IAP_IMAGE_HDR_SIZE;

    while (remaining > 0) {
        uint32_t chunk = (remaining > sizeof(buf)) ? sizeof(buf) : remaining;
        if (W25Q64_Read(addr, buf, chunk) != W25Q64_OK) return -1;
        addr += chunk;
        remaining -= chunk;

        /* 增量CRC32 */
        for (uint32_t i = 0; i < chunk; i++) {
            crc ^= buf[i];
            for (uint32_t j = 0; j < 8; j++) {
                uint32_t mask = (uint32_t)-(int32_t)(crc & 1u);
                crc = (crc >> 1) ^ (0xEDB88320u & mask);
            }
        }
    }
    crc = ~crc;

    if (crc != h.image_crc32) return 1;

    if (out_size) *out_size = h.image_size;
    if (out_crc32) *out_crc32 = h.image_crc32;
    return 0;
}

