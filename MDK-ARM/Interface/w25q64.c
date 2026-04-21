/**
 * =====================================================================
 * W25Q64 SPI Flash 驱动实现
 * =====================================================================
 */

#include "w25q64.h"
#include "stm32f1xx_hal.h"
#include "stm32f1xx_hal_spi.h"
#include "stm32f1xx_hal_gpio.h"
#include <string.h>
#include <stdio.h>

/* 外部声明：从 main.c 导入的 SPI1 句柄 */
extern SPI_HandleTypeDef hspi1;

/* ======================== 全局变量 ======================== */

static SPI_HandleTypeDef *g_spi_handle = NULL;
static W25Q64_Info_t g_w25q64_info = {0};
static uint8_t g_w25q64_initialized = 0;

/* ======================== 宏定义 ======================== */

/* SPI CS 脚 - PA4 */
#define W25Q64_CS_PORT      GPIOA
#define W25Q64_CS_PIN       GPIO_PIN_4
#define W25Q64_CS_LOW()     HAL_GPIO_WritePin(W25Q64_CS_PORT, W25Q64_CS_PIN, GPIO_PIN_RESET)
#define W25Q64_CS_HIGH()    HAL_GPIO_WritePin(W25Q64_CS_PORT, W25Q64_CS_PIN, GPIO_PIN_SET)

/* SPI 超时 */
#define W25Q64_SPI_TIMEOUT  1000

/* ======================== 内部函数 ======================== */

/**
 * @brief 通过 SPI 发送和接收数据
 * @param tx_data 发送数据
 * @param tx_len 发送长度
 * @param rx_data 接收缓冲区
 * @param rx_len 接收长度
 * @return HAL_OK 成功
 */
static HAL_StatusTypeDef W25Q64_SPI_TransmitReceive(const uint8_t *tx_data, uint32_t tx_len,
                                                      uint8_t *rx_data, uint32_t rx_len)
{
    if (g_spi_handle == NULL) {
        return HAL_ERROR;
    }

    /* 发送数据 */
    if (tx_len > 0) {
        if (HAL_SPI_Transmit(g_spi_handle, (uint8_t*)tx_data, tx_len, W25Q64_SPI_TIMEOUT) != HAL_OK) {
            return HAL_ERROR;
        }
    }

    /* 接收数据 */
    if (rx_len > 0) {
        if (HAL_SPI_Receive(g_spi_handle, rx_data, rx_len, W25Q64_SPI_TIMEOUT) != HAL_OK) {
            return HAL_ERROR;
        }
    }

    return HAL_OK;
}

/**
 * @brief 读取状态寄存器1
 * @return 状态寄存器值
 */
static uint8_t W25Q64_ReadSR1(void)
{
    uint8_t cmd = W25Q64_CMD_READ_STATUS_REG1;
    uint8_t sr1 = 0;

    W25Q64_CS_LOW();
    W25Q64_SPI_TransmitReceive(&cmd, 1, &sr1, 1);
    W25Q64_CS_HIGH();

    return sr1;
}

/**
 * @brief 读取状态寄存器2
 * @return 状态寄存器值
 */
static uint8_t W25Q64_ReadSR2(void)
{
    uint8_t cmd = W25Q64_CMD_READ_STATUS_REG2;
    uint8_t sr2 = 0;

    W25Q64_CS_LOW();
    W25Q64_SPI_TransmitReceive(&cmd, 1, &sr2, 1);
    W25Q64_CS_HIGH();

    return sr2;
}

/**
 * @brief 读取状态寄存器3
 * @return 状态寄存器值
 */
static uint8_t W25Q64_ReadSR3(void)
{
    uint8_t cmd = W25Q64_CMD_READ_STATUS_REG3;
    uint8_t sr3 = 0;

    W25Q64_CS_LOW();
    W25Q64_SPI_TransmitReceive(&cmd, 1, &sr3, 1);
    W25Q64_CS_HIGH();

    return sr3;
}

/**
 * @brief 写使能
 */
static void W25Q64_WriteEnable(void)
{
    uint8_t cmd = W25Q64_CMD_WRITE_ENABLE;

    W25Q64_CS_LOW();
    W25Q64_SPI_TransmitReceive(&cmd, 1, NULL, 0);
    W25Q64_CS_HIGH();
}

/**
 * @brief 检查是否忙碌（轮询 BUSY 位）
 * @param timeout_ms 超时时间 (毫秒)
 * @return 0: 空闲, 其他: 超时或出错
 */
static int W25Q64_CheckBusy(uint32_t timeout_ms)
{
    uint32_t start_tick = HAL_GetTick();
    uint8_t sr1;

    while ((HAL_GetTick() - start_tick) < timeout_ms) {
        sr1 = W25Q64_ReadSR1();
        if ((sr1 & W25Q64_SR1_BUSY) == 0) {
            return 0;  /* 空闲 */
        }
        HAL_Delay(1);
    }

    return 1;  /* 超时 */
}

/* ======================== 公共函数实现 ======================== */

W25Q64_Status_t W25Q64_Init(void)
{
    /* 使用外部的 SPI1 句柄 (在 main.c 中初始化) */
    g_spi_handle = &hspi1;

    if (g_spi_handle == NULL || g_spi_handle->Instance == NULL) {
        printf("[W25Q64] ERROR: SPI handle invalid\r\n");
        return W25Q64_ERR_INIT;
    }
    printf("[W25Q64] SPI1 handle acquired\r\n");

    /* CS 脚初始化 */
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    GPIO_InitStruct.Pin = W25Q64_CS_PIN;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(W25Q64_CS_PORT, &GPIO_InitStruct);
    W25Q64_CS_HIGH();  /* CS 初始化为高 */
    printf("[W25Q64] CS pin initialized to PA4 (HIGH)\r\n");
    
    /* 等待 SPI 稳定 */
    HAL_Delay(50);
    printf("[W25Q64] Waiting for SPI to stabilize...\r\n");

    /* 释放掉电模式 */
    printf("[W25Q64] Releasing power-down mode...\r\n");
    W25Q64_ReleasePowerDown();
    HAL_Delay(200);  /* 增加延迟，让芯片充分初始化 */

    /* 读取芯片 ID 验证（重试3次） */
    printf("[W25Q64] Reading JEDEC ID...\r\n");
    W25Q64_Info_t temp_info = {0};
    int retry_count = 3;
    
    while (retry_count > 0) {
        if (W25Q64_ReadID(&temp_info) == W25Q64_OK) {
            memcpy(&g_w25q64_info, &temp_info, sizeof(W25Q64_Info_t));
            printf("[W25Q64] JEDEC ID verified: 0x%06X - OK\r\n", g_w25q64_info.jedec_id);
            g_w25q64_initialized = 1;
            return W25Q64_OK;
        }
        printf("[W25Q64] JEDEC ID read failed (attempt %d/3, got: 0x%06X)\r\n", 
               4 - retry_count, temp_info.jedec_id);
        HAL_Delay(100);
        retry_count--;
    }

    printf("[W25Q64] ERROR: Failed to read valid JEDEC ID after 3 attempts\r\n");
    return W25Q64_ERR_ID;
}

W25Q64_Status_t W25Q64_ReadID(W25Q64_Info_t *info)
{
    uint8_t cmd = W25Q64_CMD_READ_JEDEC_ID;
    uint8_t id_data[3];

    if (info == NULL) {
        return W25Q64_ERR_INIT;
    }

    printf("[W25Q64] ReadID: CS going LOW\r\n");
    W25Q64_CS_LOW();
    HAL_Delay(1);  /* 确保 CS 稳定 */
    
    printf("[W25Q64] ReadID: Sending command 0x%02X\r\n", cmd);
    if (HAL_SPI_Transmit(g_spi_handle, &cmd, 1, W25Q64_SPI_TIMEOUT) != HAL_OK) {
        printf("[W25Q64] Transmit failed\r\n");
        W25Q64_CS_HIGH();
        return W25Q64_ERR_ID;
    }
    
    printf("[W25Q64] ReadID: Receiving 3 bytes\r\n");
    if (HAL_SPI_Receive(g_spi_handle, id_data, 3, W25Q64_SPI_TIMEOUT) != HAL_OK) {
        printf("[W25Q64] Receive failed\r\n");
        W25Q64_CS_HIGH();
        return W25Q64_ERR_ID;
    }
    
    HAL_Delay(1);  /* 确保 CS 高前的稳定 */
    printf("[W25Q64] ReadID: CS going HIGH\r\n");
    W25Q64_CS_HIGH();

    /* JEDEC ID: [0]=0xEF, [1]=0x40, [2]=0x17 for W25Q64 */
    printf("[W25Q64] DEBUG: Raw ID data - [0]=0x%02X [1]=0x%02X [2]=0x%02X\r\n",
           id_data[0], id_data[1], id_data[2]);
    
    info->jedec_id = (id_data[0] << 16) | (id_data[1] << 8) | id_data[2];
    
    if (info->jedec_id != W25Q64_JEDEC_ID) {
        return W25Q64_ERR_ID;
    }

    info->capacity = W25Q64_CHIP_SIZE;
    info->total_pages = W25Q64_TOTAL_PAGES;
    info->total_sectors = W25Q64_TOTAL_SECTORS;

    /* 读取唯一 ID */
    cmd = W25Q64_CMD_READ_UNIQUE_ID;
    W25Q64_CS_LOW();
    HAL_Delay(1);
    if (HAL_SPI_Transmit(g_spi_handle, &cmd, 1, W25Q64_SPI_TIMEOUT) == HAL_OK) {
        uint8_t dummy[4] = {0};
        HAL_SPI_Transmit(g_spi_handle, dummy, 4, W25Q64_SPI_TIMEOUT);  /* 4 字节虚拟地址 */
        HAL_SPI_Receive(g_spi_handle, info->unique_id, 8, W25Q64_SPI_TIMEOUT);
    }
    HAL_Delay(1);
    W25Q64_CS_HIGH();

    return W25Q64_OK;
}

W25Q64_Status_t W25Q64_ReadStatus(W25Q64_Status_Info_t *status_info)
{
    if (status_info == NULL) {
        return W25Q64_ERR_INIT;
    }

    status_info->sr1 = W25Q64_ReadSR1();
    status_info->sr2 = W25Q64_ReadSR2();
    status_info->sr3 = W25Q64_ReadSR3();

    status_info->busy = (status_info->sr1 & W25Q64_SR1_BUSY) ? 1 : 0;
    status_info->wel = (status_info->sr1 & W25Q64_SR1_WEL) ? 1 : 0;
    status_info->bp = (status_info->sr1 & (W25Q64_SR1_BP0 | W25Q64_SR1_BP1 | W25Q64_SR1_BP2)) ? 1 : 0;

    return W25Q64_OK;
}

W25Q64_Status_t W25Q64_Read(uint32_t addr, uint8_t *buffer, uint32_t length)
{
    if (buffer == NULL || addr + length > W25Q64_CHIP_SIZE) {
        return W25Q64_ERR_ADDR;
    }

    if (!g_w25q64_initialized) {
        return W25Q64_ERR_INIT;
    }

    uint8_t cmd[4];
    cmd[0] = W25Q64_CMD_READ_DATA;
    cmd[1] = (addr >> 16) & 0xFF;
    cmd[2] = (addr >> 8) & 0xFF;
    cmd[3] = addr & 0xFF;

    W25Q64_CS_LOW();
    W25Q64_SPI_TransmitReceive(cmd, 4, buffer, length);
    W25Q64_CS_HIGH();

    return W25Q64_OK;
}

W25Q64_Status_t W25Q64_FastRead(uint32_t addr, uint8_t *buffer, uint32_t length)
{
    if (buffer == NULL || addr + length > W25Q64_CHIP_SIZE) {
        return W25Q64_ERR_ADDR;
    }

    if (!g_w25q64_initialized) {
        return W25Q64_ERR_INIT;
    }

    uint8_t cmd[5];
    cmd[0] = W25Q64_CMD_FAST_READ;
    cmd[1] = (addr >> 16) & 0xFF;
    cmd[2] = (addr >> 8) & 0xFF;
    cmd[3] = addr & 0xFF;
    cmd[4] = 0x00;  /* 虚拟字节 */

    W25Q64_CS_LOW();
    W25Q64_SPI_TransmitReceive(cmd, 5, buffer, length);
    W25Q64_CS_HIGH();

    return W25Q64_OK;
}

W25Q64_Status_t W25Q64_PageProgram(uint32_t addr, const uint8_t *buffer, uint32_t length)
{
    if (buffer == NULL || length == 0 || length > W25Q64_PAGE_SIZE) {
        return W25Q64_ERR_ADDR;
    }

    if ((addr % W25Q64_PAGE_SIZE) + length > W25Q64_PAGE_SIZE) {
        return W25Q64_ERR_ADDR;  /* 超过页边界 */
    }

    if (!g_w25q64_initialized) {
        return W25Q64_ERR_INIT;
    }

    /* 检查后续是否有操作进行中 */
    if (W25Q64_CheckBusy(100)) {
        return W25Q64_ERR_TIMEOUT;
    }

    /* 写使能 */
    W25Q64_WriteEnable();
    HAL_Delay(1);

    /* 构建命令 */
    uint8_t cmd[4];
    cmd[0] = W25Q64_CMD_PAGE_PROGRAM;
    cmd[1] = (addr >> 16) & 0xFF;
    cmd[2] = (addr >> 8) & 0xFF;
    cmd[3] = addr & 0xFF;

    W25Q64_CS_LOW();
    W25Q64_SPI_TransmitReceive(cmd, 4, NULL, 0);
    W25Q64_SPI_TransmitReceive(buffer, length, NULL, 0);
    W25Q64_CS_HIGH();

    /* 等待写入完成 */
    if (W25Q64_CheckBusy(100)) {
        return W25Q64_ERR_TIMEOUT;
    }

    return W25Q64_OK;
}

W25Q64_Status_t W25Q64_Write(uint32_t addr, const uint8_t *buffer, uint32_t length)
{
    if (buffer == NULL || length == 0) {
        return W25Q64_ERR_ADDR;
    }

    if (addr + length > W25Q64_CHIP_SIZE) {
        return W25Q64_ERR_ADDR;
    }

    uint32_t offset = 0;
    uint32_t page_addr;
    uint32_t page_size;

    while (offset < length) {
        page_addr = addr + offset;
        page_size = W25Q64_PAGE_SIZE - (page_addr % W25Q64_PAGE_SIZE);
        
        if (page_size > (length - offset)) {
            page_size = length - offset;
        }

        if (W25Q64_PageProgram(page_addr, &buffer[offset], page_size) != W25Q64_OK) {
            return W25Q64_ERR_WRITE;
        }

        offset += page_size;
    }

    return W25Q64_OK;
}

W25Q64_Status_t W25Q64_SectorErase(uint32_t addr)
{
    if (!g_w25q64_initialized) {
        return W25Q64_ERR_INIT;
    }

    /* 对齐到扇区 */
    addr = addr - (addr % W25Q64_SECTOR_SIZE);

    if (addr >= W25Q64_CHIP_SIZE) {
        return W25Q64_ERR_ADDR;
    }

    /* 检查是否有操作进行中 */
    if (W25Q64_CheckBusy(100)) {
        return W25Q64_ERR_TIMEOUT;
    }

    /* 写使能 */
    W25Q64_WriteEnable();
    HAL_Delay(1);

    /* 构建命令 */
    uint8_t cmd[4];
    cmd[0] = W25Q64_CMD_SECTOR_ERASE;
    cmd[1] = (addr >> 16) & 0xFF;
    cmd[2] = (addr >> 8) & 0xFF;
    cmd[3] = addr & 0xFF;

    W25Q64_CS_LOW();
    W25Q64_SPI_TransmitReceive(cmd, 4, NULL, 0);
    W25Q64_CS_HIGH();

    /* 等待擦除完成 (扇区擦除需要 60-100ms) */
    if (W25Q64_CheckBusy(200)) {
        return W25Q64_ERR_TIMEOUT;
    }

    return W25Q64_OK;
}

W25Q64_Status_t W25Q64_BlockErase(uint32_t addr)
{
    if (!g_w25q64_initialized) {
        return W25Q64_ERR_INIT;
    }

    /* 对齐到块 */
    addr = addr - (addr % W25Q64_BLOCK_SIZE);

    if (addr >= W25Q64_CHIP_SIZE) {
        return W25Q64_ERR_ADDR;
    }

    /* 检查是否有操作进行中 */
    if (W25Q64_CheckBusy(100)) {
        return W25Q64_ERR_TIMEOUT;
    }

    /* 写使能 */
    W25Q64_WriteEnable();
    HAL_Delay(1);

    /* 构建命令 */
    uint8_t cmd[4];
    cmd[0] = W25Q64_CMD_BLOCK_64KB_ERASE;
    cmd[1] = (addr >> 16) & 0xFF;
    cmd[2] = (addr >> 8) & 0xFF;
    cmd[3] = addr & 0xFF;

    W25Q64_CS_LOW();
    W25Q64_SPI_TransmitReceive(cmd, 4, NULL, 0);
    W25Q64_CS_HIGH();

    /* 等待擦除完成 (块擦除需要 0.8-2s) */
    if (W25Q64_CheckBusy(3000)) {
        return W25Q64_ERR_TIMEOUT;
    }

    return W25Q64_OK;
}

W25Q64_Status_t W25Q64_ChipErase(void)
{
    if (!g_w25q64_initialized) {
        return W25Q64_ERR_INIT;
    }

    /* 检查是否有操作进行中 */
    if (W25Q64_CheckBusy(100)) {
        return W25Q64_ERR_TIMEOUT;
    }

    /* 写使能 */
    W25Q64_WriteEnable();
    HAL_Delay(1);

    uint8_t cmd = W25Q64_CMD_CHIP_ERASE;
    W25Q64_CS_LOW();
    W25Q64_SPI_TransmitReceive(&cmd, 1, NULL, 0);
    W25Q64_CS_HIGH();

    /* 等待擦除完成 (整片擦除需要 20-40s) */
    if (W25Q64_CheckBusy(50000)) {
        return W25Q64_ERR_TIMEOUT;
    }

    return W25Q64_OK;
}

W25Q64_Status_t W25Q64_WaitBusy(uint32_t timeout_ms)
{
    if (!g_w25q64_initialized) {
        return W25Q64_ERR_INIT;
    }

    if (W25Q64_CheckBusy(timeout_ms)) {
        return W25Q64_ERR_TIMEOUT;
    }

    return W25Q64_OK;
}

void W25Q64_DeepPowerDown(void)
{
    if (!g_w25q64_initialized) {
        return;
    }

    uint8_t cmd = W25Q64_CMD_DEEP_POWER_DOWN;
    W25Q64_CS_LOW();
    W25Q64_SPI_TransmitReceive(&cmd, 1, NULL, 0);
    W25Q64_CS_HIGH();

    HAL_Delay(1);
}

void W25Q64_ReleasePowerDown(void)
{
    uint8_t cmd = W25Q64_CMD_RELEASE_POWER_DOWN;
    uint8_t dummy;

    W25Q64_CS_LOW();
    W25Q64_SPI_TransmitReceive(&cmd, 1, &dummy, 1);
    W25Q64_CS_HIGH();

    HAL_Delay(1);
}

W25Q64_Info_t* W25Q64_GetInfo(void)
{
    if (!g_w25q64_initialized) {
        return NULL;
    }

    return &g_w25q64_info;
}
