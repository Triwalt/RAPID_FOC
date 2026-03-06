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

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

#include <stdbool.h>
#include <stdio.h>

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

typedef struct
{
  uint16_t cmd;
  uint16_t first_rx;
  uint16_t second_rx;
  uint16_t errfl_rx;
  uint8_t errfl_valid;
} AS5047P_Diag_t;

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

#define AS5047P_REG_ERRFL      0x0001U
#define AS5047P_REG_ANGLECOM   0x3FFFU
#define AS5047P_CMD_READ       0x4000U
#define AS5047P_FRAME_DATA     0x3FFFU
#define AS5047P_FRAME_ERR      0x4000U
#define AS5047P_CS_HIGH_DELAY  2000U

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

SPI_HandleTypeDef hspi1;

UART_HandleTypeDef huart2;

/* USER CODE BEGIN PV */

static uint32_t encoder_last_tick = 0;
static char uart_tx_buf[160];
static AS5047P_Diag_t encoder_diag = {0};

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_SPI1_Init(void);
static void MX_USART2_UART_Init(void);
/* USER CODE BEGIN PFP */

uint16_t SPIx_ReadWriteByte(uint16_t byte);
static uint8_t ams_parity(uint16_t value);
static uint16_t AS5047P_BuildReadCommand(uint16_t reg_addr);
static void AS5047P_FrameDelay(void);
static bool AS5047P_ReadRaw(uint16_t reg_addr, uint16_t *raw_val);
static bool AS5047P_ReadErrfl(uint16_t *errfl);
static bool AS5047P_ReadPos(uint16_t *pos);
static void Encoder_TestTask(void);

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

uint16_t SPIx_ReadWriteByte(uint16_t byte)
{
  uint16_t rx_data = 0;

  HAL_SPI_TransmitReceive(&hspi1, (uint8_t *)&byte, (uint8_t *)&rx_data, 1, HAL_MAX_DELAY);

  return rx_data;
}

static uint8_t ams_parity(uint16_t value)
{
  uint8_t parity = 0;

  while (value != 0U)
  {
    parity ^= (uint8_t)(value & 0x1U);
    value >>= 1;
  }

  return parity;
}

static uint16_t AS5047P_BuildReadCommand(uint16_t reg_addr)
{
  uint16_t tx_data = (reg_addr & AS5047P_FRAME_DATA) | AS5047P_CMD_READ;

  if (ams_parity(tx_data) != 0U)
  {
    tx_data |= 0x8000U;
  }

  return tx_data;
}

static void AS5047P_FrameDelay(void)
{
  for (volatile uint32_t delay = 0; delay < AS5047P_CS_HIGH_DELAY; delay++)
  {
    __NOP();
  }
}

static bool AS5047P_ReadRaw(uint16_t reg_addr, uint16_t *raw_val)
{
  uint16_t tx_data;
  uint16_t first_rx = 0;
  uint16_t second_rx = 0;

  if (raw_val == NULL)
  {
    return false;
  }

  tx_data = AS5047P_BuildReadCommand(reg_addr);

  encoder_diag.cmd = tx_data;
  encoder_diag.errfl_valid = 0U;

  SPI_CS0_L;
  first_rx = SPIx_ReadWriteByte(tx_data);
  SPI_CS0_H;

  AS5047P_FrameDelay();

  SPI_CS0_L;
  second_rx = SPIx_ReadWriteByte(0x0000U);
  SPI_CS0_H;

  encoder_diag.first_rx = first_rx;
  encoder_diag.second_rx = second_rx;
  *raw_val = second_rx;

  return true;
}

static bool AS5047P_ReadErrfl(uint16_t *errfl)
{
  uint16_t raw_val = 0;

  if ((errfl == NULL) || (!AS5047P_ReadRaw(AS5047P_REG_ERRFL, &raw_val)))
  {
    return false;
  }

  encoder_diag.errfl_rx = raw_val;
  encoder_diag.errfl_valid = 1U;
  *errfl = raw_val;

  return true;
}

static bool AS5047P_ReadPos(uint16_t *pos)
{
  uint16_t raw_val = 0;

  if ((pos == NULL) || (!AS5047P_ReadRaw(AS5047P_REG_ANGLECOM, &raw_val)))
  {
    return false;
  }

  if ((ams_parity(raw_val) != 0U) || ((raw_val & AS5047P_FRAME_ERR) != 0U))
  {
    return false;
  }

  *pos = (raw_val & AS5047P_FRAME_DATA);

  return true;
}

static void Encoder_TestTask(void)
{
  uint32_t now = HAL_GetTick();
  uint16_t pos = 0;
  uint16_t diag_cmd = 0;
  uint16_t diag_rx1 = 0;
  uint16_t diag_rx2 = 0;
  uint16_t errfl = 0;
  uint32_t angle_mdeg = 0;
  uint8_t rx_parity;
  uint8_t rx_error;
  uint8_t errfl_parity;
  uint8_t errfl_error;
  int tx_len = 0;

  if ((now - encoder_last_tick) < 10U)
  {
    return;
  }

  encoder_last_tick = now;

  if (!AS5047P_ReadPos(&pos))
  {
    diag_cmd = encoder_diag.cmd;
    diag_rx1 = encoder_diag.first_rx;
    diag_rx2 = encoder_diag.second_rx;
    rx_parity = ams_parity(diag_rx2);
    rx_error = (uint8_t)((diag_rx2 & AS5047P_FRAME_ERR) != 0U);

    if (rx_error != 0U)
    {
      (void)AS5047P_ReadErrfl(&errfl);
    }

    errfl_parity = ams_parity(encoder_diag.errfl_rx);
    errfl_error = (uint8_t)((encoder_diag.errfl_rx & AS5047P_FRAME_ERR) != 0U);
    tx_len = snprintf(uart_tx_buf,
                      sizeof(uart_tx_buf),
                      "diag cmd=%04X rx1=%04X rx2=%04X p=%u ef=%u errfl=%04X ep=%u eef=%u\r\n",
                      diag_cmd,
                      diag_rx1,
                      diag_rx2,
                      rx_parity,
                      rx_error,
                      encoder_diag.errfl_valid ? encoder_diag.errfl_rx : 0U,
                      encoder_diag.errfl_valid ? errfl_parity : 0U,
                      encoder_diag.errfl_valid ? errfl_error : 0U);
  }
  else
  {
    angle_mdeg = ((uint32_t)pos * 360000UL) / 16384UL;
    tx_len = snprintf(uart_tx_buf,
                      sizeof(uart_tx_buf),
                      "ok cmd=%04X rx1=%04X rx2=%04X pos=%u angle=%lu.%03lu deg\r\n",
                      encoder_diag.cmd,
                      encoder_diag.first_rx,
                      encoder_diag.second_rx,
                      pos,
                      angle_mdeg / 1000UL,
                      angle_mdeg % 1000UL);
  }

  if (tx_len > 0)
  {
    HAL_UART_Transmit(&huart2, (uint8_t *)uart_tx_buf, (uint16_t)tx_len, HAL_MAX_DELAY);
  }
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
  MX_SPI1_Init();
  MX_USART2_UART_Init();
  /* USER CODE BEGIN 2 */

  SPI_CS0_H;
  HAL_UART_Transmit(&huart2, (uint8_t *)"encoder test start\r\n", 20U, HAL_MAX_DELAY);

  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    Encoder_TestTask();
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

  /** Supply configuration update enable
  */
  HAL_PWREx_ConfigSupply(PWR_LDO_SUPPLY);

  /** Configure the main internal regulator output voltage
  */
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  while(!__HAL_PWR_GET_FLAG(PWR_FLAG_VOSRDY)) {}

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 4;
  RCC_OscInitStruct.PLL.PLLN = 200;
  RCC_OscInitStruct.PLL.PLLP = 2;
  RCC_OscInitStruct.PLL.PLLQ = 10;
  RCC_OscInitStruct.PLL.PLLR = 2;
  RCC_OscInitStruct.PLL.PLLRGE = RCC_PLL1VCIRANGE_2;
  RCC_OscInitStruct.PLL.PLLVCOSEL = RCC_PLL1VCOWIDE;
  RCC_OscInitStruct.PLL.PLLFRACN = 0;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2
                              |RCC_CLOCKTYPE_D3PCLK1|RCC_CLOCKTYPE_D1PCLK1;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.SYSCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB3CLKDivider = RCC_APB3_DIV2;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_APB1_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_APB2_DIV2;
  RCC_ClkInitStruct.APB4CLKDivider = RCC_APB4_DIV2;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief SPI1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_SPI1_Init(void)
{

  /* USER CODE BEGIN SPI1_Init 0 */

  /* USER CODE END SPI1_Init 0 */

  /* USER CODE BEGIN SPI1_Init 1 */

  /* USER CODE END SPI1_Init 1 */
  /* SPI1 parameter configuration*/
  hspi1.Instance = SPI1;
  hspi1.Init.Mode = SPI_MODE_MASTER;
  hspi1.Init.Direction = SPI_DIRECTION_2LINES;
  hspi1.Init.DataSize = SPI_DATASIZE_16BIT;
  hspi1.Init.CLKPolarity = SPI_POLARITY_LOW;
  hspi1.Init.CLKPhase = SPI_PHASE_2EDGE;
  hspi1.Init.NSS = SPI_NSS_SOFT;
  hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_128;
  hspi1.Init.FirstBit = SPI_FIRSTBIT_MSB;
  hspi1.Init.TIMode = SPI_TIMODE_DISABLE;
  hspi1.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
  hspi1.Init.CRCPolynomial = 0x0;
  hspi1.Init.NSSPMode = SPI_NSS_PULSE_ENABLE;
  hspi1.Init.NSSPolarity = SPI_NSS_POLARITY_LOW;
  hspi1.Init.FifoThreshold = SPI_FIFO_THRESHOLD_01DATA;
  hspi1.Init.TxCRCInitializationPattern = SPI_CRC_INITIALIZATION_ALL_ZERO_PATTERN;
  hspi1.Init.RxCRCInitializationPattern = SPI_CRC_INITIALIZATION_ALL_ZERO_PATTERN;
  hspi1.Init.MasterSSIdleness = SPI_MASTER_SS_IDLENESS_00CYCLE;
  hspi1.Init.MasterInterDataIdleness = SPI_MASTER_INTERDATA_IDLENESS_00CYCLE;
  hspi1.Init.MasterReceiverAutoSusp = SPI_MASTER_RX_AUTOSUSP_DISABLE;
  hspi1.Init.MasterKeepIOState = SPI_MASTER_KEEP_IO_STATE_ENABLE;
  hspi1.Init.IOSwap = SPI_IO_SWAP_DISABLE;
  if (HAL_SPI_Init(&hspi1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN SPI1_Init 2 */

  /* USER CODE END SPI1_Init 2 */

}

/**
  * @brief USART2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART2_UART_Init(void)
{

  /* USER CODE BEGIN USART2_Init 0 */

  /* USER CODE END USART2_Init 0 */

  /* USER CODE BEGIN USART2_Init 1 */

  /* USER CODE END USART2_Init 1 */
  huart2.Instance = USART2;
  huart2.Init.BaudRate = 115200;
  huart2.Init.WordLength = UART_WORDLENGTH_8B;
  huart2.Init.StopBits = UART_STOPBITS_1;
  huart2.Init.Parity = UART_PARITY_NONE;
  huart2.Init.Mode = UART_MODE_TX_RX;
  huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart2.Init.OverSampling = UART_OVERSAMPLING_16;
  huart2.Init.OneBitSampling = UART_ONE_BIT_SAMPLE_DISABLE;
  huart2.Init.ClockPrescaler = UART_PRESCALER_DIV1;
  huart2.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;
  if (HAL_UART_Init(&huart2) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_UARTEx_SetTxFifoThreshold(&huart2, UART_TXFIFO_THRESHOLD_1_8) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_UARTEx_SetRxFifoThreshold(&huart2, UART_RXFIFO_THRESHOLD_1_8) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_UARTEx_DisableFifoMode(&huart2) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART2_Init 2 */

  /* USER CODE END USART2_Init 2 */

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
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOD_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_RESET);

  /*Configure GPIO pin : PA4 */
  GPIO_InitStruct.Pin = GPIO_PIN_4;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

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
