#ifndef __TINY_RTOS_H
#define __TINY_RTOS_H

#include <stdint.h>

typedef void (*TinyTaskFn)(void *arg);

typedef struct {
    TinyTaskFn fn;
    void *arg;
    uint32_t period_ms;
    uint32_t next_run;
} TinyTask_t;

void TinyRTOS_Init(void);
int TinyRTOS_CreateTask(TinyTask_t *task, TinyTaskFn fn, void *arg, uint32_t period_ms);
void TinyRTOS_RunForever(void);

#endif /* __TINY_RTOS_H */

