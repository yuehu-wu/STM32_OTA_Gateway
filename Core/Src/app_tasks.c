#ifndef IAP_BUILD_BOOTLOADER
#include "tiny_rtos.h"
#include <stdio.h>

static void task_print1(void *arg)
{
    (void)arg;
    static uint32_t cnt = 0;
    printf("new2[APP][TASK1] hello %lu\r\n", (unsigned long)cnt++);
}

static void task_print2(void *arg)
{
    (void)arg;
    static uint32_t cnt = 0;
    printf("new2[APP][TASK2] world %lu\r\n", (unsigned long)cnt++);
}

void App_StartTasks(void)
{
    static TinyTask_t t1, t2;
    TinyRTOS_Init();
    (void)TinyRTOS_CreateTask(&t1, task_print1, NULL, 1000);
    (void)TinyRTOS_CreateTask(&t2, task_print2, NULL, 1500);
    TinyRTOS_RunForever();
}
#else
void App_StartTasks(void) { }
#endif

