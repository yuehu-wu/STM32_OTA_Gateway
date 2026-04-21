/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "stm32f1xx_hal_uart.h"
#include "stm32f1xx_hal_spi.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>
#include <string.h>

/* 新增驱动头文件 */
#include "w25q64.h"
#include "comm_interface.h"
#include "wifi_module.h"
#include "ethernet_driver.h"
#include "app_tasks.h"
#include "bootloader.h"
#include "iap_flash_layout.h"
#include "network_config.h"

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */
/* UART 和 SPI 句柄 */
UART_HandleTypeDef huart1;
UART_HandleTypeDef huart2;
SPI_HandleTypeDef hspi1;
SPI_HandleTypeDef hspi2;

/* 系统状态标志 */
uint8_t g_system_initialized = 0;
uint8_t g_wifi_connected = 0;
uint8_t g_eth_connected = 0;
/* main.c 的全局变量区 */
uint8_t aRxByte = 0;
uint8_t wifi_rx_byte = 0; // 统一 WiFi 接收变量

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_UART1_Init(void);
static void MX_UART2_Init(void);
static void MX_SPI1_Init(void);
static void MX_SPI2_Init(void);
static void System_Init_All(void);

/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/**
  * @brief 初始化所有外设和驱动
  */
static void System_Init_All(void)
{
    /* 为 App 目标启动 UART1 接收中断 */
    extern uint8_t aRxByte;
    HAL_UART_Receive_IT(&huart1, &aRxByte, 1);

    printf("\r\n");
    printf("================== IAP-OTA System Init ==================\r\n");
    
    /* 初始化 W25Q64 Flash */
    printf("[INIT] Initializing W25Q64 Flash...\r\n");
    if (W25Q64_Init() == W25Q64_OK) {
        printf("[OK] W25Q64 initialized successfully\r\n");
        
        /* 读取芯片 ID */
        W25Q64_Info_t *flash_info = W25Q64_GetInfo();
        if (flash_info) {
            printf("  - JEDEC ID: 0x%06X\r\n", flash_info->jedec_id);
            printf("  - Capacity: %d MB\r\n", flash_info->capacity / (1024*1024));
            printf("  - Total Pages: %d\r\n", flash_info->total_pages);
        }
    } else {
        printf("[ERROR] W25Q64 init failed!\r\n");
    }
    
    /* 初始化 UART 通讯 */
    printf("[INIT] Initializing UART Communication...\r\n");
    Comm_Config_t uart_config = {
        .interface = COMM_UART,
        .baud_rate = 115200,
        .rx_callback = NULL,
        .status_callback = NULL,
    };
    if (Comm_Init(&uart_config) == COMM_OK) {
        printf("[OK] UART Communication initialized\r\n");
    } else {
        printf("[ERROR] UART Communication init failed!\r\n");
    }
    
    /* ===================== 修改后的 main.c WiFi 初始化部分 ===================== */

printf("[INIT] Initializing WiFi Module (ESP-01)...\r\n");

WiFi_Config_t wifi_config = {
    .module_type = WIFI_MODULE_ESP01,
    .uart_baud = 115200,
};

/* 【修改点 1】填入你手机热点的真实信息 */
strcpy(wifi_config.ssid, "myssid");
strcpy(wifi_config.password, "yy020214");

/* 调用初始化 (确保内部逻辑包含了之前的 AT 指令流) */
WiFi_Status_t wifi_status = WiFi_Init(&wifi_config, NULL, NULL, NULL);

if (wifi_status == WIFI_OK) {
    printf("[OK] WiFi module connected to AP: %s\r\n", wifi_config.ssid);
    
    /* 【修改点 2】在 APP 启动时也尝试连接服务器，方便随时接收 OTA 指令 */
    uint8_t conn_id;
    if (WiFi_TCP_Connect(&conn_id, "172.20.10.4", 8080) == WIFI_OK) {
        printf("[OK] Connected to OTA Server (172.20.10.4)\r\n");
        g_wifi_connected = 1;
		
		// 4. 【关键修复】连上之后，主动给电脑发一条问候语！
                char *hello_msg = "Hello NetAssist! I am STM32 WiFi.\r\n";
                WiFi_TCP_Send(conn_id, (uint8_t*)hello_msg, strlen(hello_msg));
                printf("[TEST] Hello message sent to PC!\r\n");
		
		
    } else {
        printf("[WARN] WiFi connected but Server unreachable. Check Python script!\r\n");
        g_wifi_connected = 0;
    }
} else {
    printf("[ERROR] WiFi init failed: %d\r\n", wifi_status);
    g_wifi_connected = 0;
}
    
	

	
	
	
    
    /* 初始化以太网驱动(W5500 TCP client) */
    printf("[INIT] Initializing Ethernet Driver (W5500)...\r\n");
    Ethernet_Config_t eth_config = {0};
    strncpy(eth_config.server_ip, IAP_ETH_SERVER_IP, sizeof(eth_config.server_ip) - 1);
    eth_config.server_port = IAP_ETH_SERVER_PORT;
    eth_config.rx_timeout_ms = 1000;
    eth_config.tx_timeout_ms = 1000;

    Ethernet_Status_t eth_status = Ethernet_Init(&eth_config, NULL, NULL);
    if (eth_status == ETHERNET_OK) {
        printf("[OK] Ethernet driver initialized\r\n");
        if (Ethernet_Connect(eth_config.server_ip, eth_config.server_port) == ETHERNET_OK) {
            g_eth_connected = 1;
        } else {
            g_eth_connected = 0;
            printf("[WARN] Ethernet connect failed\r\n");
        }
    } else {
        g_eth_connected = 0;
        printf("[WARN] Ethernet driver init failed: %d\r\n", eth_status);
    }
    
    printf("========================================================\r\n");
    printf("[INFO] System initialization completed\r\n");
    printf("[INFO] System ready for UART communication\r\n\r\n");
    
    g_system_initialized = 1;
}

/**
  * @brief 后台处理函数（需要定期调用）
  */
static void System_Process(void)
{
    /* 处理通讯事件 */
    Comm_Network_Process();
    
    /* 处理 WiFi 事件 */
    if (g_wifi_connected) {
        WiFi_Process();
    }
    
    /* 处理以太网事件 */
    if (g_eth_connected) {
        Ethernet_Process();
    }
    
    /* 检查 WiFi 连接状态 */
//    if (g_wifi_connected) {
//        WiFi_State_t state = WiFi_GetState();
//        if (state != WIFI_STATE_IP_ASSIGNED) {
//            // WiFi 状态改变的处理
//        }
//    }
}

/**
  * @brief UART1 初始化
  */
static void MX_UART1_Init(void)
{
    huart1.Instance = USART1;
    huart1.Init.BaudRate = 115200;
    huart1.Init.WordLength = UART_WORDLENGTH_8B;
    huart1.Init.StopBits = UART_STOPBITS_1;
    huart1.Init.Parity = UART_PARITY_NONE;
    huart1.Init.Mode = UART_MODE_TX_RX;
    huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    huart1.Init.OverSampling = UART_OVERSAMPLING_16;
    
    if (HAL_UART_Init(&huart1) != HAL_OK) {
        Error_Handler();
    }
}

/**
  * @brief UART2 初始化 (WiFi 模块)
  */
static void MX_UART2_Init(void)
{
    huart2.Instance = USART2;
    huart2.Init.BaudRate = 115200;
    huart2.Init.WordLength = UART_WORDLENGTH_8B;
    huart2.Init.StopBits = UART_STOPBITS_1;
    huart2.Init.Parity = UART_PARITY_NONE;
    huart2.Init.Mode = UART_MODE_TX_RX;
    huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    huart2.Init.OverSampling = UART_OVERSAMPLING_16;
    
    if (HAL_UART_Init(&huart2) != HAL_OK) {
        Error_Handler();
    }
}

/**
  * @brief SPI1 初始化 (W25Q64)
  */
static void MX_SPI1_Init(void)
{
    hspi1.Instance = SPI1;
    hspi1.Init.Mode = SPI_MODE_MASTER;
    hspi1.Init.Direction = SPI_DIRECTION_2LINES;
    hspi1.Init.DataSize = SPI_DATASIZE_8BIT;
    hspi1.Init.CLKPolarity = SPI_POLARITY_LOW;    /* Mode 0: CPOL=0 */
    hspi1.Init.CLKPhase = SPI_PHASE_1EDGE;        /* Mode 0: CPHA=0 */
    hspi1.Init.NSS = SPI_NSS_SOFT;
    hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_256;  /* 72MHz / 256 = 281.25kHz (更慢更稳定) */
    hspi1.Init.FirstBit = SPI_FIRSTBIT_MSB;
    hspi1.Init.TIMode = SPI_TIMODE_DISABLE;
    hspi1.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
    
    if (HAL_SPI_Init(&hspi1) != HAL_OK) {
        Error_Handler();
    }
}

/**
  * @brief SPI2 初始化 (W5500)
  */
static void MX_SPI2_Init(void)
{
    hspi2.Instance = SPI2;
    hspi2.Init.Mode = SPI_MODE_MASTER;
    hspi2.Init.Direction = SPI_DIRECTION_2LINES;
    hspi2.Init.DataSize = SPI_DATASIZE_8BIT;
    hspi2.Init.CLKPolarity = SPI_POLARITY_LOW;
    hspi2.Init.CLKPhase = SPI_PHASE_1EDGE;
    hspi2.Init.NSS = SPI_NSS_SOFT;
    hspi2.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_32; /* 72MHz / 32 = 2.25MHz */
    hspi2.Init.FirstBit = SPI_FIRSTBIT_MSB;
    hspi2.Init.TIMode = SPI_TIMODE_DISABLE;
    hspi2.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;

    if (HAL_SPI_Init(&hspi2) != HAL_OK) {
        Error_Handler();
    }
}

/**
  * @brief printf 重定向到 UART1
  */
int fputc(int ch, FILE *f)
{
    HAL_UART_Transmit(&huart1, (uint8_t *)&ch, 1, 0xFF);
    return ch;
}

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */
#ifndef IAP_BUILD_BOOTLOADER
  SCB->VTOR = IAP_RUN_BASE; 
#endif
  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();
  

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_UART1_Init();
  MX_UART2_Init();
  MX_SPI1_Init();
  MX_SPI2_Init();
  
  /* 如果编译为bootloader，则直接进入boot流程 */
#ifdef IAP_BUILD_BOOTLOADER
  /* USER CODE BEGIN 2 */
  // Bootloader 拥有自己的初始化序列，在 Boot_Main() 内部执行
  // 因此此处不需要调用 System_Init_All()
  /* USER CODE END 2 */
  Boot_Main();
#else
  /* USER CODE BEGIN 2 */
  /* 初始化所有系统驱动 (仅在 App 模式下) */
  System_Init_All();
  
  /* 测试通讯 - 发送 HEARTBEAT 帧 */
  printf("[TEST] Creating test communication frame...\r\n");
  uint8_t test_buf[64];
  uint16_t test_len = 0;
  uint8_t test_data[10] = {0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A};
//  if (Comm_CreateFrame(0x0001, test_data, 10, test_buf, &test_len) == COMM_OK) {
//      printf("[OK] Frame created successfully (len=%u)\r\n", test_len);
//  }
  printf("\r\n[INFO] System ready. Waiting for commands...\r\n\r\n");
  /* USER CODE END 2 */
  /* 以“RTOS任务”的形式演示两个打印任务（便于验收观察） */
  App_StartTasks();
#endif

  /* 理论上不会走到这里 */
  while (1) 
 {
	
 }
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_NONE;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_HSI;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_0) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  /* USER CODE BEGIN MX_GPIO_Init_1 */

  /* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOD_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOB, GPIO_PIN_12, GPIO_PIN_SET);

  /*Configure GPIO pin : PB12 */
  GPIO_InitStruct.Pin = GPIO_PIN_12;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);
  
  /* 启用 UART 时钟 */
  __HAL_RCC_USART1_CLK_ENABLE();
  __HAL_RCC_USART2_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  
  /* UART1 引脚配置 (PA9=TX, PA10=RX) */
  GPIO_InitStruct.Pin = GPIO_PIN_9;
  GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);
  
  GPIO_InitStruct.Pin = GPIO_PIN_10;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);
  
  /* UART2 GPIO 配置已通过 HAL_UART_MspInit 处理 */
  
  /* 启用 SPI 时钟 */
  __HAL_RCC_SPI1_CLK_ENABLE();
  __HAL_RCC_SPI2_CLK_ENABLE();
  
  /* SPI1 引脚配置 */
  /* PA5=CLK, PA6=MISO, PA7=MOSI */
  GPIO_InitStruct.Pin = GPIO_PIN_5|GPIO_PIN_6|GPIO_PIN_7;
  GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);
  
  /* W25Q64 CS 脚配置 (PA4 - GPIO 输出) */
  GPIO_InitStruct.Pin = GPIO_PIN_4;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);
  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_SET);  /* CS 初始化为高 */

  /* ======================== W5500 (SPI2) 引脚配置 ======================== */
  /* CS (PB12) - 默认保持高电平 */
  HAL_GPIO_WritePin(GPIOB, GPIO_PIN_12, GPIO_PIN_SET);

  /* RST (PB10) */
  GPIO_InitStruct.Pin = GPIO_PIN_10;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);
  HAL_GPIO_WritePin(GPIOB, GPIO_PIN_10, GPIO_PIN_SET);

  /* INT (PB11) - 输入 */
  GPIO_InitStruct.Pin = GPIO_PIN_11;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /* ESP8266 RST (PB0) - 默认高电平 */
  GPIO_InitStruct.Pin = GPIO_PIN_0;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);
  HAL_GPIO_WritePin(GPIOB, GPIO_PIN_0, GPIO_PIN_SET);

  /* ESP01 CH_PD/EN (PB1) - 默认高电平 (使能ESP01) */
  GPIO_InitStruct.Pin = GPIO_PIN_1;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);
  HAL_GPIO_WritePin(GPIOB, GPIO_PIN_1, GPIO_PIN_SET);

  /* SPI2: PB13=SCK, PB14=MISO, PB15=MOSI */
  GPIO_InitStruct.Pin = GPIO_PIN_13 | GPIO_PIN_15;
  GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  GPIO_InitStruct.Pin = GPIO_PIN_14;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */

/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
