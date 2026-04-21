#ifndef __BOOTLOADER_H
#define __BOOTLOADER_H

#include <stdint.h>

/* boot主流程：等待命令/搬运A或B到运行区/跳转 */
void Boot_Main(void);

/* 从运行区启动APP（根据向量表跳转） */
void Boot_JumpToApp(uint32_t app_base);

#endif /* __BOOTLOADER_H */

