/**
 * =====================================================================
 * W25Q64 SPI Flash 驱动
 * =====================================================================
 * 
 * W25Q64: 64Mb (8MB) SPI Flash
 * - 容量: 64Mb = 8,388,608 字节
 * - 页大小: 256 字节
 * - 扇区大小: 4KB (16 pages/sector)
 * - 块大小: 64KB (256 pages/block)
 * - 总扇区数: 2048
 * - SPI 接口: 最高 50MHz
 * 
 * 接口配置 (STM32F103 SPI1):
 * - PA5 (SPI1_CLK)   → W25Q64 CLK
 * - PA6 (SPI1_MISO)  ← W25Q64 MISO/D0
 * - PA7 (SPI1_MOSI)  → W25Q64 MOSI/D1
 * - PA4 (GPIO_OUT)   → W25Q64 CS (低有效)
 * - 3.3V             → W25Q64 VCC
 * - GND              → W25Q64 GND
 */

#ifndef __W25Q64_H
#define __W25Q64_H

#include <stdint.h>
#include <stddef.h>

/* ======================== W25Q64 指令集 ======================== */

#define W25Q64_CMD_WRITE_ENABLE         0x06  /* WREN 写使能 */
#define W25Q64_CMD_WRITE_DISABLE        0x04  /* WRDI 写禁用 */
#define W25Q64_CMD_READ_DATA            0x03  /* READ 读取数据 */
#define W25Q64_CMD_FAST_READ            0x0B  /* FAST READ 快速读 */
#define W25Q64_CMD_QUAD_READ            0x6B  /* QUAD READ 四线读 */
#define W25Q64_CMD_PAGE_PROGRAM         0x02  /* PP 页编程 */
#define W25Q64_CMD_QUAD_PAGE_PROGRAM    0x32  /* QPP 四线页编程 */
#define W25Q64_CMD_SECTOR_ERASE         0x20  /* SE 扇区擦除 (4KB) */
#define W25Q64_CMD_BLOCK_32KB_ERASE     0x52  /* BE 块擦除 (32KB) */
#define W25Q64_CMD_BLOCK_64KB_ERASE     0xD8  /* BE 块擦除 (64KB) */
#define W25Q64_CMD_CHIP_ERASE           0xC7  /* CE 芯片擦除 */
#define W25Q64_CMD_READ_STATUS_REG1     0x05  /* RDSR 读状态寄存器1 */
#define W25Q64_CMD_READ_STATUS_REG2     0x35  /* RDSR2 读状态寄存器2 */
#define W25Q64_CMD_READ_STATUS_REG3     0x15  /* RDSR3 读状态寄存器3 */
#define W25Q64_CMD_WRITE_STATUS_REG1    0x01  /* WRSR 写状态寄存器1 */
#define W25Q64_CMD_READ_JEDEC_ID        0x9F  /* RJID 读 JEDEC ID */
#define W25Q64_CMD_READ_UNIQUE_ID       0x4B  /* RUID 读唯一 ID */
#define W25Q64_CMD_DEEP_POWER_DOWN      0xB9  /* DP 深度掉电 */
#define W25Q64_CMD_RELEASE_POWER_DOWN   0xAB  /* RES 释放掉电 */

/* ======================== W25Q64 容量定义 ======================== */

#define W25Q64_PAGE_SIZE                256   /* 页大小: 256 字节 */
#define W25Q64_SECTOR_SIZE              (4 * 1024)   /* 扇区: 4KB */
#define W25Q64_BLOCK_SIZE               (64 * 1024)  /* 块: 64KB */
#define W25Q64_CHIP_SIZE                (8 * 1024 * 1024)  /* 芯片: 8MB */
#define W25Q64_TOTAL_PAGES              (W25Q64_CHIP_SIZE / W25Q64_PAGE_SIZE)     /* 32768 */
#define W25Q64_TOTAL_SECTORS            (W25Q64_CHIP_SIZE / W25Q64_SECTOR_SIZE)   /* 2048 */
#define W25Q64_TOTAL_BLOCKS             (W25Q64_CHIP_SIZE / W25Q64_BLOCK_SIZE)    /* 128 */

/* ======================== 状态寄存器位定义 ======================== */

/* 状态寄存器1 (SR1) */
#define W25Q64_SR1_BUSY                 0x01  /* WIP: 写入进行 */
#define W25Q64_SR1_WEL                  0x02  /* WEL: 写使能锁定 */
#define W25Q64_SR1_BP0                  0x04  /* BP0: 块保护位0 */
#define W25Q64_SR1_BP1                  0x08  /* BP1: 块保护位1 */
#define W25Q64_SR1_BP2                  0x10  /* BP2: 块保护位2 */
#define W25Q64_SR1_TB                   0x20  /* TB: 块保护位置选择 */
#define W25Q64_SR1_SEC                  0x40  /* SEC: 扇区/块保护 */
#define W25Q64_SR1_SRP0                 0x80  /* SRP0: 状态寄存器保护 */

/* ======================== JEDEC ID ======================== */

#define W25Q64_JEDEC_ID                 0xEF4017  /* W25Q64: 0xEF 0x40 0x17 */
#define W25Q64_UNIQUE_ID_SIZE           8         /* 唯一 ID: 8 字节 */

/* ======================== 错误代码 ======================== */

typedef enum {
    W25Q64_OK = 0,           /* 成功 */
    W25Q64_ERR_INIT,         /* 初始化失败 */
    W25Q64_ERR_TIMEOUT,      /* 超时 */
    W25Q64_ERR_ID,           /* ID 识别失败 */
    W25Q64_ERR_ADDR,         /* 地址范围错误 */
    W25Q64_ERR_WRITE,        /* 写入失败 */
    W25Q64_ERR_READ,         /* 读取失败 */
} W25Q64_Status_t;

/* ======================== 操作状态结构体 ======================== */

typedef struct {
    uint8_t busy;            /* 忙碌状态 */
    uint8_t wel;             /* 写使能 */
    uint8_t bp;              /* 块保护 */
    uint8_t sr1, sr2, sr3;   /* 状态寄存器值 */
} W25Q64_Status_Info_t;

/* ======================== 芯片信息结构体 ======================== */

typedef struct {
    uint32_t jedec_id;       /* JEDEC ID */
    uint8_t unique_id[8];    /* 唯一 ID */
    uint32_t capacity;       /* 容量 (字节) */
    uint32_t total_pages;    /* 总页数 */
    uint32_t total_sectors;  /* 总扇区数 */
} W25Q64_Info_t;

/* ======================== 公共函数原型 ======================== */

/**
 * @brief 初始化 W25Q64
 * @return W25Q64_OK 成功, 其他为失败
 */
W25Q64_Status_t W25Q64_Init(void);

/**
 * @brief 读取芯片 ID
 * @param info 输出芯片信息
 * @return W25Q64_OK 成功, 其他为失败
 */
W25Q64_Status_t W25Q64_ReadID(W25Q64_Info_t *info);

/**
 * @brief 读取状态寄存器
 * @param status_info 输出状态信息
 * @return W25Q64_OK 成功, 其他为失败
 */
W25Q64_Status_t W25Q64_ReadStatus(W25Q64_Status_Info_t *status_info);

/**
 * @brief 读取数据
 * @param addr 起始地址 (0x000000 - 0x7FFFFF)
 * @param buffer 数据缓冲区
 * @param length 读取字节数
 * @return W25Q64_OK 成功, 其他为失败
 */
W25Q64_Status_t W25Q64_Read(uint32_t addr, uint8_t *buffer, uint32_t length);

/**
 * @brief 快速读取数据
 * @param addr 起始地址
 * @param buffer 数据缓冲区
 * @param length 读取字节数
 * @return W25Q64_OK 成功, 其他为失败
 */
W25Q64_Status_t W25Q64_FastRead(uint32_t addr, uint8_t *buffer, uint32_t length);

/**
 * @brief 页编程（单页 256 字节）
 * @param addr 起始地址 (必须是页对齐 256 字节)
 * @param buffer 数据缓冲区
 * @param length 写入字节数 (≤256)
 * @return W25Q64_OK 成功, 其他为失败
 */
W25Q64_Status_t W25Q64_PageProgram(uint32_t addr, const uint8_t *buffer, uint32_t length);

/**
 * @brief 写入数据 (自动分页)
 * @param addr 起始地址
 * @param buffer 数据缓冲区
 * @param length 写入字节数
 * @return W25Q64_OK 成功, 其他为失败
 */
W25Q64_Status_t W25Q64_Write(uint32_t addr, const uint8_t *buffer, uint32_t length);

/**
 * @brief 扇区擦除 (4KB)
 * @param addr 起始地址 (自动对齐到前一个扇区)
 * @return W25Q64_OK 成功, 其他为失败
 */
W25Q64_Status_t W25Q64_SectorErase(uint32_t addr);

/**
 * @brief 块擦除 (64KB)
 * @param addr 起始地址 (自动对齐到前一个块)
 * @return W25Q64_OK 成功, 其他为失败
 */
W25Q64_Status_t W25Q64_BlockErase(uint32_t addr);

/**
 * @brief 芯片擦除 (整个芯片)
 * @return W25Q64_OK 成功, 其他为失败
 */
W25Q64_Status_t W25Q64_ChipErase(void);

/**
 * @brief 等待芯片空闲
 * @param timeout_ms 超时时间 (毫秒)
 * @return W25Q64_OK 成功, W25Q64_ERR_TIMEOUT 超时
 */
W25Q64_Status_t W25Q64_WaitBusy(uint32_t timeout_ms);

/**
 * @brief 深度掉电模式
 */
void W25Q64_DeepPowerDown(void);

/**
 * @brief 释放掉电模式
 */
void W25Q64_ReleasePowerDown(void);

/**
 * @brief 获取芯片信息
 * @return 芯片信息结构体指针
 */
W25Q64_Info_t* W25Q64_GetInfo(void);

#endif /* __W25Q64_H */
