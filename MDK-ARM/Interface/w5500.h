#ifndef __W5500_H
#define __W5500_H

#include <stdint.h>

typedef enum {
    W5500_OK = 0,
    W5500_ERR_INIT = -1,
    W5500_ERR_SPI  = -2,
    W5500_ERR_PARAM = -3,
    W5500_ERR_TIMEOUT = -4,
    W5500_ERR_TCP = -5,
} W5500_Status_t;

/* 仅实现一个 socket（默认 socket_id=0）的 TCP client 方式 */
W5500_Status_t W5500_Init(void);
W5500_Status_t W5500_TCP_Connect(uint8_t socket_id,
                                  const uint8_t dip[4],
                                  uint16_t dport,
                                  uint16_t sport);
W5500_Status_t W5500_TCP_Send(uint8_t socket_id, const uint8_t *data, uint16_t len);
int W5500_TCP_Recv(uint8_t socket_id, uint8_t *buf, uint16_t max_len, uint32_t timeout_ms);
uint8_t W5500_TCP_GetState(uint8_t socket_id);
W5500_Status_t W5500_TCP_Disconnect(uint8_t socket_id);

#endif /* __W5500_H */

