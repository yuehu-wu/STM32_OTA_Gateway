#include "iap_flags.h"
#include "iap_flash_layout.h"
#include "stm32f1xx_hal.h"
#include <string.h>

/* 轻量CRC32（IEEE） */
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

static uint32_t flags_calc_crc(const IAP_Flags_t *f)
{
    return crc32_ieee((const uint8_t*)f, (uint32_t)(sizeof(IAP_Flags_t) - sizeof(uint32_t)));
}

void IAP_Flags_SetDefaults(IAP_Flags_t *f)
{
    memset(f, 0, sizeof(*f));
    f->magic = 0x49504150u;
    f->version = 0x0001u;
    f->active_slot = (uint8_t)IAP_SLOT_A;
    f->pending_copy = 0;
    f->image_size = 0;
    f->image_crc32 = 0;
    f->boot_count = 0;
    f->crc32 = flags_calc_crc(f);
}

int IAP_Flags_IsValid(const IAP_Flags_t *f)
{
    if (!f) return 0;
    if (f->magic != 0x49504150u) return 0;
    if (f->version != 0x0001u) return 0;
    if (f->active_slot > (uint8_t)IAP_SLOT_B) return 0;
    return f->crc32 == flags_calc_crc(f);
}

int IAP_Flags_Read(IAP_Flags_t *out)
{
    if (!out) return -1;
    const IAP_Flags_t *p = (const IAP_Flags_t *)(uintptr_t)IAP_PARAM_BASE;
    memcpy(out, p, sizeof(*out));
    if (!IAP_Flags_IsValid(out)) {
        IAP_Flags_SetDefaults(out);
        return 1; /* 读取到了无效标志，已回退默认 */
    }
    return 0;
}

/* STM32F1: 半字写入；页擦除粒度1KB */
static int flash_erase_param_region(void)
{
    HAL_FLASH_Unlock();

    FLASH_EraseInitTypeDef erase = {0};
    uint32_t page_error = 0;
    erase.TypeErase = FLASH_TYPEERASE_PAGES;
    erase.PageAddress = IAP_PARAM_BASE;
    erase.NbPages = (IAP_PARAM_SIZE + 1023u) / 1024u;
    if (HAL_FLASHEx_Erase(&erase, &page_error) != HAL_OK) {
        HAL_FLASH_Lock();
        return -1;
    }
    HAL_FLASH_Lock();
    return 0;
}

static int flash_program_words(uint32_t addr, const void *data, uint32_t len)
{
    const uint8_t *p = (const uint8_t *)data;
    HAL_FLASH_Unlock();

    for (uint32_t i = 0; i < len; i += 2) {
        uint16_t half = p[i];
        if (i + 1 < len) {
            half |= (uint16_t)p[i + 1] << 8;
        } else {
            half |= 0xFF00u;
        }
        if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD, addr + i, half) != HAL_OK) {
            HAL_FLASH_Lock();
            return -1;
        }
    }

    HAL_FLASH_Lock();
    return 0;
}

int IAP_Flags_Write(const IAP_Flags_t *in)
{
    if (!in) return -1;

    IAP_Flags_t tmp;
    memcpy(&tmp, in, sizeof(tmp));
    tmp.crc32 = flags_calc_crc(&tmp);

    if (flash_erase_param_region() != 0) return -1;
    if (flash_program_words(IAP_PARAM_BASE, &tmp, sizeof(tmp)) != 0) return -1;
    return 0;
}

