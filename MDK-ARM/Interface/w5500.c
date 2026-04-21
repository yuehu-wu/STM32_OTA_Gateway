#include "w5500.h"
#include "network_config.h"
#include "stm32f1xx_hal.h"
#include "stm32f1xx_hal_gpio.h"
#include <string.h>
#include <stdio.h>

/* SPI2 + 独立 CS：
 * SCK  = PB13
 * MISO = PB14
 * MOSI = PB15
 * CS   = PB12
 * RST  = PB10（可选）
 */

#define W5500_SPI_HANDLE_EXTERN extern SPI_HandleTypeDef hspi2
W5500_SPI_HANDLE_EXTERN;

#define W5500_CS_PORT   GPIOB
#define W5500_CS_PIN    GPIO_PIN_12
#define W5500_RST_PORT  GPIOB
#define W5500_RST_PIN   GPIO_PIN_10

#define W5500_SOCK_MAX      8

/* W5500 SPI block select mapping */
#define WIZCHIP_CREG_BLOCK 0x00
#define WIZCHIP_SREG_BLOCK(N) (1u + 4u * (N))
#define WIZCHIP_TXBUF_BLOCK(N) (2u + 4u * (N))
#define WIZCHIP_RXBUF_BLOCK(N) (3u + 4u * (N))

/* Common register addresses (offset within block) */
#define MR      0x0000u
#define GAR     0x0001u
#define SUBR    0x0005u
#define SHAR    0x0009u
#define SIPR    0x000Fu
#define VERSIONR 0x003Fu

/* Socket register offsets (offset within socket register block) */
#define Sn_MR     0x0000u
#define Sn_CR     0x0001u
#define Sn_IR     0x0002u
#define Sn_SR     0x0003u
#define Sn_PORT   0x0004u
#define Sn_DIPR   0x000Cu
#define Sn_DPORT  0x0010u
#define Sn_TX_RD  0x0022u
#define Sn_TX_WR  0x0024u
#define Sn_TX_FSR 0x0020u
#define Sn_RX_RSR 0x0026u
#define Sn_RX_RD  0x0028u

/* Socket buffer access bases */
#define W5500_TX_BUF_SIZE_BYTES 2048u
#define W5500_RX_BUF_SIZE_BYTES 2048u

/* Registers values / commands */
#define MR_RST          0x80u
#define Sn_MR_TCP       0x01u

#define Sn_CR_OPEN     0x01u
#define Sn_CR_CONNECT  0x04u
#define Sn_CR_SEND     0x20u
#define Sn_CR_RECV     0x40u
#define Sn_CR_DISCON   0x08u
#define Sn_CR_CLOSE    0x10u

#define Sn_SR_SOCK_ESTABLISHED 0x17u

#define Sn_IR_SENDOK 0x10u
#define Sn_IR_RECV    0x04u

#define _W5500_SPI_READ_  (0x00u << 2)
#define _W5500_SPI_WRITE_ (0x01u << 2)

static uint16_t W5500_SPI_Timeout = 1000;

static void W5500_CS_LOW(void)  { HAL_GPIO_WritePin(W5500_CS_PORT, W5500_CS_PIN, GPIO_PIN_RESET); }
static void W5500_CS_HIGH(void) { HAL_GPIO_WritePin(W5500_CS_PORT, W5500_CS_PIN, GPIO_PIN_SET); }

static W5500_Status_t W5500_SPI_Read(const uint8_t *tx_hdr, uint8_t *rx, uint16_t len)
{
    (void)tx_hdr;
    /* We are not using tx_hdr here; it was kept for API symmetry */
    return W5500_OK;
}

static void W5500_ParseIPv4(const char *ip, uint8_t out[4])
{
    /* Accept "a.b.c.d" */
    unsigned int a=0,b=0,c=0,d=0;
    if (!ip) { out[0]=out[1]=out[2]=out[3]=0; return; }
    (void)sscanf(ip, "%u.%u.%u.%u", &a, &b, &c, &d);
    out[0] = (uint8_t)(a & 0xFFu);
    out[1] = (uint8_t)(b & 0xFFu);
    out[2] = (uint8_t)(c & 0xFFu);
    out[3] = (uint8_t)(d & 0xFFu);
}

static uint8_t W5500_SPI_ReadByte(uint8_t bsb, uint16_t addr)
{
    uint8_t tx[3] = { (uint8_t)(bsb << 3) | _W5500_SPI_READ_ | 0x00u, (uint8_t)(addr >> 8), (uint8_t)(addr & 0xFFu) };
    uint8_t rx[1] = {0};

    W5500_CS_LOW();
    (void)HAL_SPI_Transmit(&hspi2, tx, 3, W5500_SPI_Timeout);
    uint8_t dummy = 0x00;
    (void)HAL_SPI_TransmitReceive(&hspi2, &dummy, &rx[0], 1, W5500_SPI_Timeout);
    W5500_CS_HIGH();
    return rx[0];
}

static void W5500_SPI_ReadBuffer(uint8_t bsb, uint16_t addr, uint8_t *buf, uint16_t len)
{
    uint8_t tx_hdr[3] = { (uint8_t)(bsb << 3) | _W5500_SPI_READ_ | 0x00u, (uint8_t)(addr >> 8), (uint8_t)(addr & 0xFFu) };
    uint8_t dummy = 0x00;

    if (!buf || len == 0) return;

    W5500_CS_LOW();
    (void)HAL_SPI_Transmit(&hspi2, tx_hdr, 3, W5500_SPI_Timeout);
    for (uint16_t i = 0; i < len; i++) {
        (void)HAL_SPI_TransmitReceive(&hspi2, &dummy, &buf[i], 1, W5500_SPI_Timeout);
    }
    W5500_CS_HIGH();
}

static void W5500_SPI_WriteBuffer(uint8_t bsb, uint16_t addr, const uint8_t *data, uint16_t len)
{
    uint8_t tx_hdr[3] = { (uint8_t)(bsb << 3) | _W5500_SPI_WRITE_ | 0x00u, (uint8_t)(addr >> 8), (uint8_t)(addr & 0xFFu) };

    if (!data || len == 0) return;

    W5500_CS_LOW();
    (void)HAL_SPI_Transmit(&hspi2, tx_hdr, 3, W5500_SPI_Timeout);
    (void)HAL_SPI_Transmit(&hspi2, (uint8_t*)data, len, W5500_SPI_Timeout);
    W5500_CS_HIGH();
}

static uint16_t W5500_SPI_Read16(uint8_t bsb, uint16_t addr)
{
    uint16_t v = ((uint16_t)W5500_SPI_ReadByte(bsb, addr) << 8) | (uint16_t)W5500_SPI_ReadByte(bsb, addr + 1u);
    return v;
}

static void W5500_SPI_Write16(uint8_t bsb, uint16_t addr, uint16_t v)
{
    uint8_t buf[2];
    buf[0] = (uint8_t)(v >> 8);
    buf[1] = (uint8_t)(v & 0xFFu);
    W5500_SPI_WriteBuffer(bsb, addr, buf, 2);
}

static uint16_t w5500_sn_rx_buf_base(uint8_t sn) { return 0; }
static uint16_t w5500_sn_tx_buf_base(uint8_t sn) { return 0; }

static uint8_t W5500_Socket_Read8(uint8_t sn, uint16_t offset)
{
    uint8_t bsb = (uint8_t)WIZCHIP_SREG_BLOCK(sn);
    return W5500_SPI_ReadByte(bsb, offset);
}

static void W5500_Socket_Write8(uint8_t sn, uint16_t offset, uint8_t v)
{
    uint8_t bsb = (uint8_t)WIZCHIP_SREG_BLOCK(sn);
    W5500_SPI_WriteBuffer(bsb, offset, &v, 1);
}

static uint16_t W5500_Socket_Read16(uint8_t sn, uint16_t offset)
{
    uint8_t bsb = (uint8_t)WIZCHIP_SREG_BLOCK(sn);
    return W5500_SPI_Read16(bsb, offset);
}

static void W5500_Socket_Write16(uint8_t sn, uint16_t offset, uint16_t v)
{
    uint8_t bsb = (uint8_t)WIZCHIP_SREG_BLOCK(sn);
    W5500_SPI_Write16(bsb, offset, v);
}

static void W5500_Socket_WriteBuf(uint8_t sn, uint16_t offset, const uint8_t *data, uint16_t len)
{
    uint8_t bsb = (uint8_t)WIZCHIP_SREG_BLOCK(sn);
    W5500_SPI_WriteBuffer(bsb, offset, data, len);
}

static void W5500_Socket_ReadBuf(uint8_t sn, uint16_t offset, uint8_t *data, uint16_t len)
{
    uint8_t bsb = (uint8_t)WIZCHIP_SREG_BLOCK(sn);
    W5500_SPI_ReadBuffer(bsb, offset, data, len);
}

static void W5500_TCP_Open(uint8_t sn, uint16_t sport, const uint8_t dip[4], uint16_t dport)
{
    /* socket mode TCP */
    W5500_Socket_Write8(sn, Sn_MR, (uint8_t)Sn_MR_TCP);

    /* local port */
    W5500_Socket_Write16(sn, Sn_PORT, sport);

    /* destination ip/port */
    W5500_Socket_WriteBuf(sn, Sn_DIPR, dip, 4);
    W5500_Socket_Write16(sn, Sn_DPORT, dport);

    /* open socket */
    W5500_Socket_Write8(sn, Sn_CR, (uint8_t)Sn_CR_OPEN);
}

static uint8_t W5500_TCP_SockState(uint8_t sn)
{
    return W5500_Socket_Read8(sn, Sn_SR);
}

W5500_Status_t W5500_Init(void)
{
    /* CS pin should already be configured as output */
    W5500_CS_HIGH();

    /* Hardware reset (optional) */
    HAL_GPIO_WritePin(W5500_RST_PORT, W5500_RST_PIN, GPIO_PIN_RESET);
    HAL_Delay(10);
    HAL_GPIO_WritePin(W5500_RST_PORT, W5500_RST_PIN, GPIO_PIN_SET);
    HAL_Delay(10);

    /* Soft reset */
    uint8_t rstv = (uint8_t)MR_RST;
    W5500_SPI_WriteBuffer(WIZCHIP_CREG_BLOCK, MR, &rstv, 1);
    HAL_Delay(50);

    /* Setup network info */
    uint8_t sip[4] = {0}, gar[4] = {0}, sub[4] = {0};
    W5500_ParseIPv4(IAP_ETH_LOCAL_IP, sip);
    W5500_ParseIPv4(IAP_ETH_GATEWAY, gar);
    W5500_ParseIPv4(IAP_ETH_SUBNET_MASK, sub);

    uint8_t mac[6] = { (uint8_t)IAP_ETH_MAC0, (uint8_t)IAP_ETH_MAC1, (uint8_t)IAP_ETH_MAC2,
                       (uint8_t)IAP_ETH_MAC3, (uint8_t)IAP_ETH_MAC4, (uint8_t)IAP_ETH_MAC5 };

    W5500_SPI_WriteBuffer(WIZCHIP_CREG_BLOCK, SHAR, mac, 6);
    W5500_SPI_WriteBuffer(WIZCHIP_CREG_BLOCK, SIPR, sip, 4);
    W5500_SPI_WriteBuffer(WIZCHIP_CREG_BLOCK, GAR, gar, 4);
    W5500_SPI_WriteBuffer(WIZCHIP_CREG_BLOCK, SUBR, sub, 4);

    return W5500_OK;
}

W5500_Status_t W5500_TCP_Connect(uint8_t socket_id, const uint8_t dip[4], uint16_t dport, uint16_t sport)
{
    if (socket_id >= W5500_SOCK_MAX || !dip || dport == 0 || sport == 0) {
        return W5500_ERR_PARAM;
    }

    /* Close any prior socket */
    W5500_Socket_Write8(socket_id, Sn_CR, (uint8_t)Sn_CR_CLOSE);
    HAL_Delay(5);

    W5500_TCP_Open(socket_id, sport, dip, dport);

    /* Connect (client mode) */
    W5500_Socket_Write8(socket_id, Sn_CR, (uint8_t)Sn_CR_CONNECT);

    uint32_t t0 = HAL_GetTick();
    while ((HAL_GetTick() - t0) < 10000u) {
        uint8_t st = W5500_TCP_SockState(socket_id);
        if (st == Sn_SR_SOCK_ESTABLISHED) {
            return W5500_OK;
        }
        if (st == 0x00u) {
            /* closed */
            return W5500_ERR_TCP;
        }
        HAL_Delay(1);
    }

    return W5500_ERR_TIMEOUT;
}

W5500_Status_t W5500_TCP_Send(uint8_t socket_id, const uint8_t *data, uint16_t len)
{
    if (socket_id >= W5500_SOCK_MAX || !data || len == 0) return W5500_ERR_PARAM;
    if (W5500_TCP_SockState(socket_id) != Sn_SR_SOCK_ESTABLISHED) return W5500_ERR_TCP;

    uint16_t tx_wr = W5500_Socket_Read16(socket_id, Sn_TX_WR);
    uint16_t tx_fsr = W5500_Socket_Read16(socket_id, Sn_TX_FSR);
    if (tx_fsr < len) {
        return W5500_ERR_TIMEOUT; /* 简化：TX缓存不足 */
    }

    /* Write to TX buffer with simple wrap */
    uint16_t remaining = len;
    uint16_t offset = tx_wr;
    while (remaining > 0) {
        uint16_t chunk = remaining;
        uint16_t till_end = (uint16_t)(W5500_TX_BUF_SIZE_BYTES - offset);
        if (chunk > till_end) chunk = till_end;

        uint8_t bsb = (uint8_t)WIZCHIP_TXBUF_BLOCK(socket_id);
        W5500_SPI_WriteBuffer(bsb, offset, data + (len - remaining), chunk);

        remaining -= chunk;
        offset = (uint16_t)((offset + chunk) % W5500_TX_BUF_SIZE_BYTES);
    }

    /* Update TX write pointer */
    tx_wr = (uint16_t)((tx_wr + len) % 0x10000u);
    W5500_Socket_Write16(socket_id, Sn_TX_WR, tx_wr);

    /* SEND command */
    W5500_Socket_Write8(socket_id, Sn_CR, (uint8_t)Sn_CR_SEND);

    /* Wait SEND_OK */
    uint32_t t0 = HAL_GetTick();
    while ((HAL_GetTick() - t0) < 5000u) {
        uint8_t ir = W5500_Socket_Read8(socket_id, Sn_IR);
        if (ir & Sn_IR_SENDOK) {
            /* Clear interrupt (write back same bit) */
            W5500_Socket_Write8(socket_id, Sn_IR, Sn_IR_SENDOK);
            return W5500_OK;
        }
        HAL_Delay(1);
    }
    return W5500_ERR_TIMEOUT;
}

int W5500_TCP_Recv(uint8_t socket_id, uint8_t *buf, uint16_t max_len, uint32_t timeout_ms)
{
    if (socket_id >= W5500_SOCK_MAX || !buf || max_len == 0) return -1;
    if (W5500_TCP_SockState(socket_id) != Sn_SR_SOCK_ESTABLISHED) return -1;

    uint32_t t0 = HAL_GetTick();
    while ((HAL_GetTick() - t0) < timeout_ms) {
        uint16_t rx_rsr = W5500_Socket_Read16(socket_id, Sn_RX_RSR);
        if (rx_rsr > 0) {
            if (rx_rsr > max_len) rx_rsr = max_len;

            uint16_t rx_rd = W5500_Socket_Read16(socket_id, Sn_RX_RD);

            /* Read RX buffer with wrap */
            uint16_t remaining = rx_rsr;
            uint16_t offset = rx_rd;
            uint16_t written = 0;
            while (remaining > 0) {
                uint16_t chunk = remaining;
                uint16_t till_end = (uint16_t)(W5500_RX_BUF_SIZE_BYTES - offset);
                if (chunk > till_end) chunk = till_end;

                uint8_t bsb = (uint8_t)WIZCHIP_RXBUF_BLOCK(socket_id);
                W5500_SPI_ReadBuffer(bsb, offset, &buf[written], chunk);

                written += chunk;
                remaining -= chunk;
                offset = (uint16_t)((offset + chunk) % W5500_RX_BUF_SIZE_BYTES);
            }

            /* Update RX read pointer */
            rx_rd = (uint16_t)((rx_rd + written) % 0x10000u);
            W5500_Socket_Write16(socket_id, Sn_RX_RD, rx_rd);

            /* RECV command */
            W5500_Socket_Write8(socket_id, Sn_CR, (uint8_t)Sn_CR_RECV);

            return (int)written;
        }
        HAL_Delay(1);
    }
    return 0;
}

uint8_t W5500_TCP_GetState(uint8_t socket_id)
{
    if (socket_id >= W5500_SOCK_MAX) return 0;
    return W5500_TCP_SockState(socket_id);
}

W5500_Status_t W5500_TCP_Disconnect(uint8_t socket_id)
{
    if (socket_id >= W5500_SOCK_MAX) return W5500_ERR_PARAM;
    if (W5500_TCP_SockState(socket_id) != Sn_SR_SOCK_ESTABLISHED) {
        return W5500_OK;
    }

    /* DISCON then CLOSE */
    W5500_Socket_Write8(socket_id, Sn_CR, (uint8_t)Sn_CR_DISCON);
    HAL_Delay(10);
    W5500_Socket_Write8(socket_id, Sn_CR, (uint8_t)Sn_CR_CLOSE);
    HAL_Delay(10);
    return W5500_OK;
}

