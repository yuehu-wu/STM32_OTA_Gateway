#ifndef IAP_BUILD_BOOTLOADER
#include "tiny_rtos.h"
#include "stm32f1xx_hal.h"

#define TINY_MAX_TASKS  8

static TinyTask_t *g_tasks[TINY_MAX_TASKS];
static uint8_t g_task_count = 0;

void TinyRTOS_Init(void)
{
    g_task_count = 0;
}

int TinyRTOS_CreateTask(TinyTask_t *task, TinyTaskFn fn, void *arg, uint32_t period_ms)
{
    if (!task || !fn || period_ms == 0) return -1;
    if (g_task_count >= TINY_MAX_TASKS) return -1;

    task->fn = fn;
    task->arg = arg;
    task->period_ms = period_ms;
    task->next_run = HAL_GetTick() + period_ms;
    g_tasks[g_task_count++] = task;
    return 0;
}

void TinyRTOS_RunForever(void)
{
    while (1) {
        uint32_t now = HAL_GetTick();
        for (uint8_t i = 0; i < g_task_count; i++) {
            TinyTask_t *t = g_tasks[i];
            if (t && (int32_t)(now - t->next_run) >= 0) {
                t->next_run += t->period_ms;
                t->fn(t->arg);
            }
        }
        HAL_Delay(1);
    }
}
#else
#include "tiny_rtos.h"
void TinyRTOS_Init(void) { }
int TinyRTOS_CreateTask(TinyTask_t *task, TinyTaskFn fn, void *arg, uint32_t period_ms)
{
    (void)task; (void)fn; (void)arg; (void)period_ms;
    return -1;
}
void TinyRTOS_RunForever(void) { while (1) { } }
#endif

