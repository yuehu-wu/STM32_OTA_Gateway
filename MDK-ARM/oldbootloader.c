//#include "bootloader.h"
//#include "iap_flash_layout.h"
//#include "iap_flags.h"
//#include "iap_image.h"
//#include "comm_interface.h"
//#include "w25q64.h"
//#include "ethernet_driver.h"
//#include "network_config.h"
//#include "stm32f1xx_hal.h"
//#include <string.h>
//#include <stdio.h>
//#include "wifi_module.h"
///* 升级写入上下文（boot永久等待模式使用） */
//typedef struct {
//    uint8_t in_ota;
//    IAP_Slot_t slot;
//    uint32_t expect_size;
//    uint32_t expect_crc32;
//    uint32_t written;
//} OtaCtx_t;

//extern UART_HandleTypeDef huart1;
//extern UART_HandleTypeDef huart2;
//extern uint8_t g_wifi_initialized;
//static OtaCtx_t g_ota = {0};

//static int flash_program_run_region(uint32_t run_addr, const uint8_t *data, uint32_t len)
//{
//    HAL_FLASH_Unlock();
//	/* 清除所有可能残留的错误标志 */
//    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_PGERR | FLASH_FLAG_WRPERR);
//    
//    FLASH_EraseInitTypeDef erase = {0};
//	
//    for (uint32_t i = 0; i < len; i += 2) {
//        uint16_t half = data[i];
//        if (i + 1 < len) half |= (uint16_t)data[i + 1] << 8;
//        else half |= 0xFF00u;
//        if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD, run_addr + i, half) != HAL_OK) {
//            HAL_FLASH_Lock();
//            return -1;
//        }
//    }
//    HAL_FLASH_Lock();
//    return 0;
//}

//static int flash_erase_run_region(uint32_t run_addr, uint32_t bytes)
//{
//    /* 运行区擦除：以页为单位（STM32F1为1KB页） */
//    const uint32_t page_size = 1024u;
//    uint32_t pages = (bytes + page_size - 1u) / page_size;
//    uint32_t page_error = 0;

//    HAL_FLASH_Unlock();
//	__HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_PGERR | FLASH_FLAG_WRPERR);
//	
//    FLASH_EraseInitTypeDef erase = {0};
//    erase.TypeErase = FLASH_TYPEERASE_PAGES;
//    erase.PageAddress = run_addr;
//    erase.NbPages = pages;
//    if (HAL_FLASHEx_Erase(&erase, &page_error) != HAL_OK) {
//        HAL_FLASH_Lock();
//        return -1;
//    }
//    HAL_FLASH_Lock();
//    return 0;
//}

//static int copy_slot_to_run(IAP_Slot_t slot, uint32_t run_addr, uint32_t image_size)
//{
//    uint8_t buf[512];
//    uint32_t remaining = image_size;
//    uint32_t src = (slot == IAP_SLOT_B ? IAP_SLOT_B_BASE : IAP_SLOT_A_BASE) + IAP_IMAGE_HDR_SIZE;
//    uint32_t dst = run_addr;

//    if (flash_erase_run_region(dst, image_size) != 0) return -1;

//    while (remaining > 0) {
//        uint32_t chunk = remaining > sizeof(buf) ? sizeof(buf) : remaining;
//        if (W25Q64_Read(src, buf, chunk) != W25Q64_OK) return -1;
//        if (flash_program_run_region(dst, buf, chunk) != 0) return -1;
//        src += chunk;
//        dst += chunk;
//        remaining -= chunk;
//    }
//    return 0;
//}

//static void ota_handle_frame(const Comm_FrameBuf_t *rx)
//{
//    if (!rx) return;

//    if (rx->cmd == IAP_CMD_OTA_BEGIN) {
//        if (rx->data_len < 9) return;
//        g_ota.slot = (rx->data[0] == 1) ? IAP_SLOT_B : IAP_SLOT_A;
//        g_ota.expect_size = ((uint32_t)rx->data[1] << 24) | ((uint32_t)rx->data[2] << 16) |
//                            ((uint32_t)rx->data[3] << 8)  |  (uint32_t)rx->data[4];
//        g_ota.expect_crc32 = ((uint32_t)rx->data[5] << 24) | ((uint32_t)rx->data[6] << 16) |
//                             ((uint32_t)rx->data[7] << 8)  |  (uint32_t)rx->data[8];
//        g_ota.written = 0;
//        g_ota.in_ota = 1;

//        (void)IAP_Image_EraseSlot(g_ota.slot, g_ota.expect_size + IAP_IMAGE_HDR_SIZE);
//        IAP_ImageHeader_t h = {0};
//        h.image_size = g_ota.expect_size;
//        h.image_crc32 = g_ota.expect_crc32;
//        h.build_id = HAL_GetTick();
//        (void)IAP_Image_WriteHeader(g_ota.slot, &h);
//        
//        printf("[BOOT][OTA] BEGIN slot=%c size=%lu crc32=0x%08lX\r\n",
//               (g_ota.slot == IAP_SLOT_B) ? 'B' : 'A',
//               (unsigned long)g_ota.expect_size,
//               (unsigned long)g_ota.expect_crc32);
//        
//        /* 极其关键：必须向 Python 回复口令 */
//        printf("ACK_START\r\n");
//        HAL_UART_Transmit(&huart2, (uint8_t*)"ACK_START\r\n", 11, 100);
//        return;
//    }

//    if (rx->cmd == IAP_CMD_OTA_DATA) {
//        if (!g_ota.in_ota) return;
//        if (rx->data_len < 5) return;
//        uint32_t offset = ((uint32_t)rx->data[0] << 24) | ((uint32_t)rx->data[1] << 16) |
//                          ((uint32_t)rx->data[2] << 8)  |  (uint32_t)rx->data[3];
//        const uint8_t *payload = &rx->data[4];
//        uint32_t plen = (uint32_t)(rx->data_len - 4);
//        (void)IAP_Image_WriteData(g_ota.slot, offset, payload, plen);
//        g_ota.written = offset + plen;
//        
//        /* 极其关键：必须向 Python 回复口令 */
//        printf("ACK_DATA\r\n");
//        HAL_UART_Transmit(&huart2, (uint8_t*)"ACK_DATA\r\n", 10, 100);
//        return;
//    }

//    if (rx->cmd == IAP_CMD_OTA_END) {
//        if (!g_ota.in_ota) return;
//        uint32_t sz = 0, crc = 0;
//        int vr = IAP_Image_Verify(g_ota.slot, &sz, &crc);
//        printf("[BOOT][OTA] END verify=%d size=%lu\r\n", vr, (unsigned long)sz);
//        if (vr == 0) {
//            IAP_Flags_t f;
//            IAP_Flags_Read(&f);
//            f.active_slot = (uint8_t)g_ota.slot;
//            f.pending_copy = 1;
//            f.image_size = sz;
//            f.image_crc32 = crc;
//            IAP_Flags_Write(&f);
//        }
//        g_ota.in_ota = 0;
//        
//        /* 极其关键：必须向 Python 回复口令 */
//        printf("ACK_END\r\n");
//        HAL_UART_Transmit(&huart2, (uint8_t*)"ACK_END\r\n", 9, 100);
//        return;
//    }
//}

//void Boot_JumpToApp(uint32_t app_base)
//{
//    uint32_t sp = *(volatile uint32_t *)(uintptr_t)(app_base + 0u);
//    uint32_t pc = *(volatile uint32_t *)(uintptr_t)(app_base + 4u);

//    if ((sp & 0x2FFE0000u) != 0x20000000u) {
//        printf("[BOOT] invalid MSP: 0x%08lX\r\n", (unsigned long)sp);
//        return;
//    }

//    /* 1. 禁用所有单独的中断 (Disable specific interrupts) */
//    HAL_NVIC_DisableIRQ(USART1_IRQn);
//    // 如果开启了 SPI 或以太网的中断，这里也要关掉
//    
//    /* 2. 清除所有挂起的中断标志 */
//    for (int i = 0; i < 8; i++) {
//        NVIC->ICER[i] = 0xFFFFFFFF;
//        NVIC->ICPR[i] = 0xFFFFFFFF;
//    }

//    /* 3. 关闭 SysTick 定时器 */
//    SysTick->CTRL = 0;
//    SysTick->LOAD = 0;
//    SysTick->VAL = 0;

//    /* 重定位向量表并跳转 */
//    SCB->VTOR = app_base;
//    __set_MSP(sp);
//    ((void (*)(void))pc)();
//}

///*void Boot_Main(void)
//{
//    printf("\r\n[BOOT] bootloader start\r\n");

//    (void)W25Q64_Init();

//    Comm_Config_t uart = {
//        .interface = COMM_UART,
//        .baud_rate = 115200,
//        .rx_callback = NULL,
//        .status_callback = NULL,
//    };
//    (void)Comm_Init(&uart);

//    / 启用 W5500 以太网（TCP 主动连接到 PC 服务器） 
//    Ethernet_Config_t eth_config = {0};
//    strncpy(eth_config.server_ip, IAP_ETH_SERVER_IP, sizeof(eth_config.server_ip) - 1);
//    eth_config.server_port = IAP_ETH_SERVER_PORT;
//    eth_config.rx_timeout_ms = 1000;
//    eth_config.tx_timeout_ms = 1000;
//    if (Ethernet_Init(&eth_config, NULL, NULL) == ETHERNET_OK) {
//        (void)Ethernet_Connect(eth_config.server_ip, eth_config.server_port);
//    }

//    //等待若干秒：若收到命令则进入永久等待模式 
//    const uint32_t wait_ms = 3000;
//    uint32_t t0 = HAL_GetTick();
//    uint8_t perma_wait = 0;

//    while ((HAL_GetTick() - t0) < wait_ms) {
//        Comm_Network_Process();
//        Ethernet_Process();
//        Comm_FrameBuf_t rx;
//        if (Comm_RecvFrame(COMM_UART, &rx, 50) == COMM_OK) {
//            if (rx.cmd == IAP_CMD_ENTER_PERMA_WAIT || rx.cmd == IAP_CMD_OTA_BEGIN) {
//                perma_wait = 1;
//                break;
//            }
//        }
//    }

//	
//	
//    if (perma_wait) {
//        printf("[BOOT] enter permanent wait mode\r\n");
//        while (1) {
//            Comm_Network_Process();
//            Ethernet_Process();
//            Comm_FrameBuf_t rx;
//            if (Comm_RecvFrame(COMM_UART, &rx, 100) == COMM_OK) {
//                ota_handle_frame(&rx);
//            }
//            HAL_Delay(1);
//        }
//    }

//    //超时：根据参数区标志决定是否搬运 
//    IAP_Flags_t f;
//    IAP_Flags_Read(&f);
//    f.boot_count++;
//    IAP_Flags_Write(&f);

//    if (f.pending_copy) {
//        IAP_Slot_t slot = (f.active_slot == (uint8_t)IAP_SLOT_B) ? IAP_SLOT_B : IAP_SLOT_A;
//        uint32_t sz = 0, crc = 0;
//        int vr = IAP_Image_Verify(slot, &sz, &crc);
//        printf("[BOOT] pending_copy=1 slot=%c verify=%d size=%lu\r\n",
//               (slot == IAP_SLOT_B) ? 'B' : 'A', vr, (unsigned long)sz);

//        if (vr == 0 && sz > 0) {
//            if (copy_slot_to_run(slot, IAP_RUN_BASE, sz) == 0) {
//                f.pending_copy = 0;
//                f.image_size = sz;
//                f.image_crc32 = crc;
//                IAP_Flags_Write(&f);
//            }
//        }
//    }

//    printf("[BOOT] jump to app @ 0x%08lX\r\n", (unsigned long)IAP_RUN_BASE);
//    Boot_JumpToApp(IAP_RUN_BASE);
//    while (1) { }
//} */

///* ======================== 修改：bootloader.c (Boot_Main 函数) ======================== */

////void Boot_Main(void)
////{
////   printf("\r\n[BOOT] bootloader start\r\n");

////    (void)W25Q64_Init();

////    Comm_Config_t uart = {
////        .interface = COMM_UART,
////        .baud_rate = 115200,
////    };
////    (void)Comm_Init(&uart);

////    /* =================== 你的“硬核” WiFi 联网阶段 =================== */
////    printf("\r\n[BOOT] Initializing WiFi using RAW AT Commands...\r\n");
////    char esp_cmd[128];

////    // 1. 强制复位 ESP-01 (关键步骤，退出透传)
////    printf("[1/5] Resetting ESP-01...\r\n");
////    HAL_UART_Transmit(&huart2, (uint8_t*)"+++", 3, 100);
////    HAL_Delay(1000);
////    HAL_UART_Transmit(&huart2, (uint8_t*)"AT+RST\r\n", 8, 100);
////    HAL_Delay(3000); 

////    // 2. 设置为 Station 模式
////    printf("[2/5] Set Mode...\r\n");
////    HAL_UART_Transmit(&huart2, (uint8_t*)"AT+CWMODE=1\r\n", 13, 100);
////    HAL_Delay(500);

////    // 3. 连接手机热点
////    printf("[3/5] Connecting to AP...\r\n");
////    sprintf(esp_cmd, "AT+CWJAP=\"myssid\",\"yy020214\"\r\n");
////    HAL_UART_Transmit(&huart2, (uint8_t*)esp_cmd, strlen(esp_cmd), 1000);
////    HAL_Delay(8000); // 给你8秒连网

////  
////// 4. 连接电脑上的 Python TCP Server
////printf("[4/5] Connecting to Python Server (172.20.10.4:8080)...\r\n");

/////* --- 核心修改：暂时关闭 UART2 中断，防止它抢走调试信息 --- */
////HAL_NVIC_DisableIRQ(USART2_IRQn); 

////sprintf(esp_cmd, "AT+CIPSTART=\"TCP\",\"172.20.10.4\",8080\r\n");
////HAL_UART_Transmit(&huart2, (uint8_t*)esp_cmd, strlen(esp_cmd), 1000);

////uint8_t ch;
////uint32_t start_tick = HAL_GetTick();
////printf("--- ESP8266 RAW RESPONSE START ---\r\n");

////// 阻塞式抓取 5 秒钟内的所有字符
////while (HAL_GetTick() - start_tick < 5000) {
////    // 直接操作寄存器或使用最底层的接收，确保不丢包
////    if (HAL_UART_Receive(&huart2, &ch, 1, 10) == HAL_OK) {
////        HAL_UART_Transmit(&huart1, &ch, 1, 10); 
////    }
////}
////printf("\r\n--- ESP8266 RAW RESPONSE END ---\r\n");

/////* --- 调试结束，重新开启中断 --- */
////HAL_NVIC_EnableIRQ(USART2_IRQn);
/////* ========================================= */

////printf("[5/5] WiFi Ready! Entering receive mode...\r\n");
////    
////    /* 触发第一次接收，让中断循环跑起来 */
////    extern void WiFi_UART_RxIRQ(uint8_t data); // 确保能拿到解析函数
////    uint8_t dummy_rx;
////    HAL_UART_Receive_IT(&huart2, &dummy_rx, 1);

////    /* 标记 WiFi 已就绪，让 WiFi_Process 允许执行 */
////    extern uint8_t g_wifi_initialized;
////    g_wifi_initialized = 1;

////    /* 进入死循环，坐等 Python 脚本发来 OTA 数据 */
////    while (1) {
////        WiFi_Process();       /* 解析剔除 +IPD 报头 */
////        
////        Comm_FrameBuf_t rx;
////        if (Comm_RecvFrame(COMM_UART, &rx, 50) == COMM_OK) {
////            ota_handle_frame(&rx);
////        }
////    }

////    /* =================== 联网失败或无需联网，走常规搬运流程 =================== */
////    IAP_Flags_t f;
////    IAP_Flags_Read(&f);
////    f.boot_count++;
////    IAP_Flags_Write(&f);

////    if (f.pending_copy) {
////        IAP_Slot_t slot = (f.active_slot == (uint8_t)IAP_SLOT_B) ? IAP_SLOT_B : IAP_SLOT_A;
////        uint32_t sz = 0, crc = 0;
////        int vr = IAP_Image_Verify(slot, &sz, &crc);
////        printf("[BOOT] pending_copy=1 slot=%c verify=%d size=%lu\r\n",
////               (slot == IAP_SLOT_B) ? 'B' : 'A', vr, (unsigned long)sz);

////        if (vr == 0 && sz > 0) {
////            if (copy_slot_to_run(slot, IAP_RUN_BASE, sz) == 0) {
////                f.pending_copy = 0;
////                f.image_size = sz;
////                f.image_crc32 = crc;
////                IAP_Flags_Write(&f);
////            }
////        }
////    }

////    printf("[BOOT] jump to app @ 0x%08lX\r\n", (unsigned long)IAP_RUN_BASE);
////    /* 别忘了我之前提醒的那个中致命Bug修复：禁用中断并清除 SysTick */
////    Boot_JumpToApp(IAP_RUN_BASE); 
////    while (1) { }
////}
//void Boot_Main(void)
//{
//    printf("\r\n========================================\r\n");
//    printf("[BOOT] IAP Bootloader Start\r\n");
//    printf("========================================\r\n");

//    (void)W25Q64_Init();

//    Comm_Config_t uart = {
//        .interface = COMM_UART,
//        .baud_rate = 115200,
//    };
//    (void)Comm_Init(&uart);
//    
//    /* ===================== 关键修复：初始化 UART2 GPIO（Bootloader 部分）===================== */
//    /* 仅在 Bootloader 中配置 GPIO，UART 初始化留给 WiFi_Init */
//    {
//        GPIO_InitTypeDef GPIO_InitStruct = {0};
//        
//        printf("[BOOT] Configuring UART2 GPIO...\r\n");
//        
//        /* 启用 UART2 和 GPIO 时钟 */
//        __HAL_RCC_USART2_CLK_ENABLE();
//        __HAL_RCC_GPIOA_CLK_ENABLE();
//        
//        /* UART2 TX (PA2) - 复用推挽输出 */
//        GPIO_InitStruct.Pin = GPIO_PIN_2;
//        GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
//        GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
//        HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);
//        
//        /* UART2 RX (PA3) - 输入带上拉 */
//        GPIO_InitStruct.Pin = GPIO_PIN_3;
//        GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
//        GPIO_InitStruct.Pull = GPIO_PULLUP;
//        HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);
//        
//        printf("[OK] UART2 GPIO configured\r\n");
//    }
//    
//    /* 初始化 huart2 结构体，让 WiFi_Init 中的 HAL_UART_Init 来真正启用 UART */
//    huart2.Instance = USART2;
//    huart2.Init.BaudRate = 115200;
//    huart2.Init.WordLength = UART_WORDLENGTH_8B;
//    huart2.Init.StopBits = UART_STOPBITS_1;
//    huart2.Init.Parity = UART_PARITY_NONE;
//    huart2.Init.Mode = UART_MODE_TX_RX;
//    huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
//    huart2.Init.OverSampling = UART_OVERSAMPLING_16;
//    
//    extern uint8_t aRxByte;
//    HAL_UART_Receive_IT(&huart1, &aRxByte, 1);
//    
//    /* =================== WiFi 联网初始化 =================== */
//    printf("[BOOT] Initializing WiFi...\r\n");
//    WiFi_Config_t wifi_cfg = {
//        .module_type = WIFI_MODULE_ESP8266,
//        .uart_baud = 115200,
//    };
//    strcpy(wifi_cfg.ssid, "myssid");
//    strcpy(wifi_cfg.password, "yy020214");

//    /* WiFi 初始化尝试，带超时测量 */
//    uint32_t wifi_start_tick = HAL_GetTick();
//    WiFi_Status_t wifi_init_res = WiFi_Init(&wifi_cfg, NULL, NULL, NULL);
//    uint32_t wifi_init_duration = HAL_GetTick() - wifi_start_tick;
//    
//    if (wifi_init_res == WIFI_OK) {
//        printf("[OK] WiFi Init successful in %lu ms\r\n", wifi_init_duration);
//        if (WiFi_Connect(wifi_cfg.ssid, wifi_cfg.password) == WIFI_OK) {
//            printf("[OK] Connected to AP, connecting to Server 172.20.10.4:8080...\r\n");
//            uint8_t conn_id;
//            if (WiFi_TCP_Connect(&conn_id, "172.20.10.4", 8080) == WIFI_OK) {
//                printf("[OK] TCP Connected to Python Server!\r\n");
//                g_wifi_initialized = 1;
//            } else {
//                printf("[WARN] TCP Server unreachable\r\n");
//            }
//        } else {
//            printf("[WARN] WiFi AP connection failed\r\n");
//        }
//    } else {
//        printf("[ERROR] WiFi Init Failed, Error Code: %d (took %lu ms)\r\n", wifi_init_res, wifi_init_duration);
//        printf("[BOOT] Continuing without WiFi connectivity\r\n");
//    }
//    /* ======================================================= */

//    printf("\r\n[BOOT] Waiting 3 seconds for OTA command...\r\n");
//    const uint32_t wait_ms = 3000;
//    uint32_t t0 = HAL_GetTick();
//    uint8_t perma_wait = 0;

//    /* 1. 3秒等待期：检查是否有上位机发来 OTA_BEGIN 或 PERMA_WAIT 指令 */
//    while ((HAL_GetTick() - t0) < wait_ms) {
//        Comm_Network_Process(); 
//        WiFi_Process(); 
//        Comm_FrameBuf_t rx;

//        // 不断从环形缓冲区提取帧
//        if (Comm_RecvFrame(COMM_UART, &rx, 10) == COMM_OK) {
//            if (rx.cmd == IAP_CMD_ENTER_PERMA_WAIT || rx.cmd == IAP_CMD_OTA_BEGIN) {
//                perma_wait = 1;
//                printf("\r\n[BOOT] OTA Command Received! Entering Permanent Wait Mode.\r\n");
//                ota_handle_frame(&rx); // 把这第一帧处理掉
//                break;
//            }
//        }
//    }

//    /* 2. 永久等待模式：专心收固件 */
//    if (perma_wait) {
//        while (1) {
//            Comm_Network_Process();
//            Comm_FrameBuf_t rx;
//            if (Comm_RecvFrame(COMM_UART, &rx, 50) == COMM_OK) {
//                ota_handle_frame(&rx);
//            }
//        }
//    }

//    /* 3. 正常启动流程：检查标志位，搬运固件 */
//    printf("\r\n[BOOT] Timeout. Checking Update Flags...\r\n");
//    IAP_Flags_t f;
//    IAP_Flags_Read(&f);
//    f.boot_count++;
//    IAP_Flags_Write(&f);

//    if (f.pending_copy) {
//        IAP_Slot_t slot = (f.active_slot == (uint8_t)IAP_SLOT_B) ? IAP_SLOT_B : IAP_SLOT_A;
//        uint32_t sz = 0, crc = 0;
//        int vr = IAP_Image_Verify(slot, &sz, &crc);
//        printf("[BOOT] pending_copy=1 slot=%c verify=%d size=%lu\r\n",
//               (slot == IAP_SLOT_B) ? 'B' : 'A', vr, (unsigned long)sz);

//        if (vr == 0 && sz > 0) {
//            printf("[BOOT] Copying Image to Run Area...\r\n");
//            if (copy_slot_to_run(slot, IAP_RUN_BASE, sz) == 0) {
//                f.pending_copy = 0;
//                f.image_size = sz;
//                f.image_crc32 = crc;
//                IAP_Flags_Write(&f);
//                printf("[BOOT] Copy Success!\r\n");
//            } else {
//                printf("[BOOT] Copy Failed!\r\n");
//            }
//        }
//    } else {
//        printf("[BOOT] No update pending.\r\n");
//    }

//    /* 4. 跳转到 APP */
//    printf("[BOOT] Jump to APP @ 0x%08lX\r\n", (unsigned long)IAP_RUN_BASE);
//    HAL_Delay(100); 
//    Boot_JumpToApp(IAP_RUN_BASE);
//    while (1) { }
//}

