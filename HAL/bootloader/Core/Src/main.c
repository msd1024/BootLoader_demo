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
#include "usart.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

#include "flash_if.h"
#include "common.h"
#include "ymodem.h"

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


/* ============================================================================
 * STM32F103C8T6 内部 Flash / SRAM 双分区与 Meta 数据布局
 *
 * 芯片资源：
 *   Flash : 64 KB  (0x08000000 ~ 0x0800FFFF)
 *   SRAM  : 20 KB  (0x20000000 ~ 0x20004FFF)
 *
 * Flash 分区规划（总计 64KB）：
 *
 *   0x08000000 +---------------------------+  ┐
 *              |                           |  |
 *              |        Bootloader         |  | 14 KB
 *              |        引导程序/跳转        |  |
 *              |        (0x3800)           |  |
 *   0x08003800 +---------------------------+  ┼ 16KB
 *              |                           |  |
 *              |      Meta 数据区 (2KB)     |  | 2 KB
 *              |  升级标志/当前分区/版本号    |  |
 *              |        (0x0800)           |  |
 *   0x08004000 +---------------------------+  ┼ 固定 APP 起始地址
 *              |                           |  |
 *              |        App A 分区         |  | 24 KB
 *              |      运行固件区 A          |  |
 *              |        (0x6000)           |  |
 *   0x0800A000 +---------------------------+  ┼
 *              |                           |  |
 *              |        App B 分区         |  | 24 KB
 *              |     备份/升级固件区 B      |  |
 *              |        (0x6000)           |  |
 *   0x08010000 +---------------------------+  ┘ Flash 末尾
 *
 * Meta 区说明：
 *   共 2KB，拆成两个 1KB 页（STM32F103 每页 1KB）做冗余备份：
 *   - Meta Page 0 : 0x08003800 ~ 0x08003BFF
 *   - Meta Page 1 : 0x08003C00 ~ 0x08003FFF
 *   每次更新 meta 采用交替写入/校验机制，防止掉电损坏。
 * ============================================================================ */

typedef void (*app_fun_t)(void);// 定义函数指针app_fun_t类型，空传参，空返；


#define APP_ADDR        0x08004000U   /* APP 起始地址: Bootload占er 0x4000 字节等于占 16KB */
#define SRAM_START      0x20000000U
#define SRAM_END        0x20005000U   /* F103C8T6: 20K SRAM */
#define APP_FLASH_START 0x08004000U
#define APP_FLASH_END   0x08010000U   /* 64KB Flash 末尾 */  

#define APP_STACK_MIN   0x20000000u   //SRAM 起始地址
#define APP_STACK_MAX   0x20005000u   //SRAM 结束地址   20KB SRAM: 0x20000000 + 0x5000

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */

static uint8_t App_IsReady(uint32_t app_addr);
static void Jump_to_App(uint32_t app_addr);

//对跳转后的app首地址进行检查
uint8_t App_IsReady(uint32_t app_addr) 
{
    uint32_t app_sp = *(volatile uint32_t *)(app_addr + 0u);//取出向量表的第一个项
    uint32_t app_pc = *(volatile uint32_t *)(app_addr + 4u);//取出向量表的第二个项

    //检查MSP栈指针的地址是否在SRAM区域
    if((app_sp < APP_STACK_MIN) || (app_sp > APP_STACK_MAX))
    {
        return 0;
    }

    //检查向量表第二项是否在APP区域
    if((app_pc < APP_FLASH_START) || (app_pc >= APP_FLASH_END) || ((app_pc & 0x1u) == 0u))
    {
        return 0;
    }

    return 1;
}



// 跳转函数
void Jump_to_App(uint32_t app_addr)
{
    uint32_t app_sp = *(volatile uint32_t *)(app_addr + 0u);//取出向量表的第一个项
    uint32_t app_pc = *(volatile uint32_t *)(app_addr + 4u);//取出向量表的第二个项
    app_fun_t app_reset;

    //关闭总中断
    __disable_irq();
	for (uint8_t i = 0; i < 8; i++) {
    NVIC->ICER[i] = 0xFFFFFFFF;  // 禁用所有中断
    NVIC->ICPR[i] = 0xFFFFFFFF;  // 清除所有挂起
    }

    //关闭systick
    SysTick->CTRL = 0;
    SysTick->LOAD = 0;
    SysTick->VAL = 0;
	
	//复位 HAL 与外设（推荐）
    HAL_RCC_DeInit();
    HAL_DeInit();

    //重定向 向量表
    SCB->VTOR = app_addr;

    //切换主线
    __set_MSP(app_sp);
	
	// 跳转前重新开启全局中断（关键）
    __enable_irq();

    app_reset = (app_fun_t)app_pc; // app区域的reset_hander
    app_reset();

    while(1)
    {

    }
}

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */


#include <stdio.h>
int fputc(int ch, FILE *f)
{
    HAL_UART_Transmit(&huart1, (uint8_t *)&ch, 1, 0xFFFF);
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
  MX_USART1_UART_Init();
  /* USER CODE BEGIN 2 */
  printf("bootloader start!!\r\n");
  

	uint32_t fw_size = 0u;
	uint8_t key = 0u;

	FLASH_If_Init();

	printf("\r\n======== Bootloader IAP ========\r\n");
	printf("Boot @ 0x08000000, App @ 0x%08lX\r\n", (unsigned long)APP_ADDR);
	printf("1: Ymodem download (success -> reset)\r\n");
	printf("3: Jump to App\r\n");
	printf("Waiting command...\r\n");



////	if (App_IsReady(APP_ADDR) != 0)
////	{
////		printf("APP Ready jumping...\r\n");
////		HAL_Delay(50);
////		Jump_to_App(APP_ADDR);
////	}

		  

  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
	  
    if (HAL_UART_Receive(&huart1, &key, 1u, HAL_MAX_DELAY) != HAL_OK)
    {
      continue;
    }

    if (key == '1') // 这里通过串口来接收 字符 1
    {
      printf("Waiting Ymodem file...\r\n");
      fw_size = 0u;
      if (Ymodem_Receive(&fw_size) == COM_OK)  
      {
        printf("Download OK, size=%lu, name=%s\r\n",
               (unsigned long)fw_size, (char *)aFileName);
        printf("Resetting...\r\n");
        HAL_Delay(100);
        /* 升级成功后系统复位，重新进 Boot / 再跳 App 由后续策略决定 */
        NVIC_SystemReset();
      }
      else
      {
        printf("Download failed, waiting command...\r\n");
      }
    }
    else if (key == '3')
    {
      if (App_IsReady(APP_ADDR) != 0u)
      {
        printf("Jump to App...\r\n");
        HAL_Delay(50);
        Jump_to_App(APP_ADDR);
      }
      printf("App invalid, waiting command...\r\n");
    }
	  
	  
  }
  /* USER CODE END 3 */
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
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.HSEPredivValue = RCC_HSE_PREDIV_DIV1;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL9;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
  {
    Error_Handler();
  }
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

#ifdef  USE_FULL_ASSERT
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
