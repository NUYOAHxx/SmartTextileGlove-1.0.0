/*
 * 程序用途：
 * 本程序用于通过 Nordic nRF52 系列芯片的 SAADC（逐次逼近型 ADC）外设，
 * 配合外部 8 通道模拟多路复用器（MUX），实现对 8 路模拟传感器信号的
 * 周期性采样、平均、电压-电阻转换，并通过 UART 串口以 CSV 格式输出结果。
 *
 * 工作流程：
 * 1. 初始化 UART、GPIO、SAADC、TIMER 和 PPI。
 * 2. TIMER 每 5 ms 触发一次 PPI，PPI 触发 SAADC 采样。
 * 3. SAADC 完成一次采样后进入中断回调，将数据累加到缓冲区。
 * 4. 每完成 8 个通道的一次“扫描”后，计数器加 1。
 * 5. 当累加次数达到 AVG_NUM_SAMPLES（3 次）后，计算平均值，
 *    将 ADC 码值转换为电压，再转换为电阻值，并通过 printf 输出。
 * 6. 输出格式：8 个电阻值以逗号分隔，以回车换行结束。
 *
 * 中文注释已添加，代码逻辑保持不变。
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "nrf.h"
#include "nrf_drv_saadc.h"
#include "nrf_drv_ppi.h"
#include "nrf_drv_timer.h"
#include "boards.h"
#include "app_error.h"
#include "app_uart.h"
#include "nrf_delay.h"
#include "app_util_platform.h"
#include "nrf_pwr_mgmt.h"
#include "nrf_drv_power.h"
//#include "nrf_drv_uart.h"

#include "nrf_log.h"
#include "nrf_log_ctrl.h"
#include "nrf_log_default_backends.h"

#define UART_TX_BUF_SIZE 256                         /**< UART TX buffer size. */
#define UART_RX_BUF_SIZE 256                         /**< UART RX buffer size. */

#define NUM_MILLIVOLT_PER_LSB (3.6 / 4096)           /**< 每个 ADC LSB 对应的电压，单位 mV */
#define R_BIAS 760                                   /**< 偏置电阻，单位欧姆 */
#define V_BIAS 1.25                                  /**< 偏置电压，单位 V */
#define GAIN 8.925                                   /**< 运放增益 */

#define NUM_ADC_CHANS 1                              /**< 使用的 ADC 通道数 */
#define SAMPLES_IN_BUFFER NUM_ADC_CHANS              /**< 每次 DMA 传输的样本数 */
#define MUX_NUM_CHANNNELS 8                          /**< MUX 通道数 */
#define MUX_LAST_CHANNEL (SAMPLES_IN_BUFFER * MUX_NUM_CHANNNELS - 1) /**< 最后一个通道索引 */
#define PIN_MUX_A 11                                 /**< MUX 地址线 A */
#define PIN_MUX_B 12                                 /**< MUX 地址线 B */
#define PIN_MUX_C 13                                 /**< MUX 地址线 C */
#define PIN_MUX_EN 14                                /**< MUX 使能引脚 */

#define AVG_NUM_SAMPLES 3                            /**< 每个通道平均采样次数 */

static float ConvertAdcReadingToVoltage (uint32_t adcReading);
static float ConvertVoltageToResistance (float adcChanVoltage);
static void ConfigureMuxGpio(uint32_t muxSweepCount);

volatile uint8_t state = 1;
static const nrf_drv_timer_t m_timer = NRF_DRV_TIMER_INSTANCE(0);
static nrf_saadc_value_t     m_buffer_pool[2][SAMPLES_IN_BUFFER];
static nrf_ppi_channel_t     m_ppi_channel;
static uint32_t              muxSweepCount = 0;   /**< 当前 MUX 扫描计数 */
static uint32_t              avgCount = 0;        /**< 当前平均计数 */
uint32_t adcBuffer[NUM_ADC_CHANS * MUX_NUM_CHANNNELS] = {0}; /**< 累加缓冲区 */

/**
 * @brief UART 事件处理函数（空实现）
 */
void uart_events_handler(app_uart_evt_t * p_event)
{
}

/**
 * @brief UART 错误处理函数
 */
void uart_error_handle(app_uart_evt_t * p_event)
{
	if (p_event->evt_type == APP_UART_COMMUNICATION_ERROR)
	{
		APP_ERROR_HANDLER(p_event->data.error_communication);
	}
	else if (p_event->evt_type == APP_UART_FIFO_ERROR)
	{
		APP_ERROR_HANDLER(p_event->data.error_code);
	}
}
 
/**
 * @brief 初始化 UART
 */
void uart_config(void)
{
	uint32_t err_code;
	const app_uart_comm_params_t comm_params =
	{
		RX_PIN_NUMBER,
		TX_PIN_NUMBER,
		RTS_PIN_NUMBER,
		CTS_PIN_NUMBER,
		APP_UART_FLOW_CONTROL_DISABLED,
		false,
		UART_BAUDRATE_BAUDRATE_Baud115200
	};
 
	APP_UART_FIFO_INIT(&comm_params,
					   UART_RX_BUF_SIZE,
					   UART_TX_BUF_SIZE,
					   uart_events_handler,
					   APP_IRQ_PRIORITY_LOWEST,
					   err_code);
	APP_ERROR_CHECK(err_code);
}
 

/**
 * @brief TIMER 事件回调（空实现）
 */
void timer_handler(nrf_timer_event_t event_type, void * p_context)
{
}

/**
 * @brief 初始化 SAADC 采样事件（TIMER + PPI）
 */
void saadc_sampling_event_init(void)
{
	ret_code_t err_code;

	err_code = nrf_drv_ppi_init();
	APP_ERROR_CHECK(err_code);

	nrf_drv_timer_config_t timer_cfg = NRF_DRV_TIMER_DEFAULT_CONFIG;
	timer_cfg.bit_width = NRF_TIMER_BIT_WIDTH_32;
	err_code = nrf_drv_timer_init(&m_timer, &timer_cfg, timer_handler);
	APP_ERROR_CHECK(err_code);

	/* 设置 TIMER 每 5 ms 触发一次比较事件 */
	uint32_t ticks = nrf_drv_timer_ms_to_ticks(&m_timer, 5);
	nrf_drv_timer_extended_compare(&m_timer,
								   NRF_TIMER_CC_CHANNEL0,
								   ticks,
								   NRF_TIMER_SHORT_COMPARE0_CLEAR_MASK,
								   false);
	nrf_drv_timer_enable(&m_timer);

	uint32_t timer_compare_event_addr = nrf_drv_timer_compare_event_address_get(&m_timer,
																				NRF_TIMER_CC_CHANNEL0);
	uint32_t saadc_sample_task_addr   = nrf_drv_saadc_sample_task_get();

	/* 配置 PPI 通道，使 TIMER 比较事件触发 SAADC 采样任务 */
	err_code = nrf_drv_ppi_channel_alloc(&m_ppi_channel);
	APP_ERROR_CHECK(err_code);

	err_code = nrf_drv_ppi_channel_assign(m_ppi_channel,
										  timer_compare_event_addr,
										  saadc_sample_task_addr);
	APP_ERROR_CHECK(err_code);
}

/**
 * @brief 使能 PPI 通道，开始自动采样
 */
void saadc_sampling_event_enable(void)
{
	ret_code_t err_code = nrf_drv_ppi_channel_enable(m_ppi_channel);
	APP_ERROR_CHECK(err_code);
}

/**
 * @brief SAADC 中断回调函数
 */
void saadc_callback(nrf_drv_saadc_evt_t const * p_event)
{
	if (p_event->type == NRF_DRV_SAADC_EVT_DONE)
	{
		ret_code_t err_code;

		/* 重新注册 DMA 缓冲区 */
		err_code = nrf_drv_saadc_buffer_convert(p_event->data.done.p_buffer, SAMPLES_IN_BUFFER);
		APP_ERROR_CHECK(err_code);

		uint32_t muxChannel = 0;
		/* 将当前通道的 ADC 值累加到缓冲区 */
		for (uint32_t i = 0; i < SAMPLES_IN_BUFFER; i++)
		{
			uint32_t adcReading = 0;
			muxChannel = NUM_ADC_CHANS * muxSweepCount + i;
			
			if (p_event->data.done.p_buffer[i] > 0)
				adcReading = p_event->data.done.p_buffer[i];

			adcBuffer[muxChannel] += adcReading;
		}
		/* 更新 MUX 扫描计数 */
		muxSweepCount = (muxSweepCount < MUX_NUM_CHANNNELS - 1) ? (muxSweepCount + 1) : 0;
		ConfigureMuxGpio(muxSweepCount);
	
		/* 判断是否完成一次完整扫描 */
		if (muxChannel == MUX_LAST_CHANNEL)
			avgCount++;

		/* 如果达到平均次数，计算并输出结果 */
		if (avgCount == AVG_NUM_SAMPLES)
		{
			for (uint32_t i = 0; i < NUM_ADC_CHANS * MUX_NUM_CHANNNELS; i++)
			{
				float adcAvgChanRead = 0.0, adcChanVoltage = 0.0, sensorResistance = 0.0;

				adcAvgChanRead = (float)(adcBuffer[i] / (AVG_NUM_SAMPLES));
				adcChanVoltage = ConvertAdcReadingToVoltage(adcAvgChanRead);
				sensorResistance = ConvertVoltageToResistance(adcChanVoltage);

				/* 串口输出格式：电阻值, 电阻值, ... \r\n */
				if (i < MUX_LAST_CHANNEL)
					printf("%.1f,", sensorResistance);
				else
					printf("%.1f\r\n", sensorResistance);
			}
			/* 重置计数和缓冲区 */
			avgCount = 0;
			memset(adcBuffer, 0, sizeof(adcBuffer));
			
			muxSweepCount = 0;
			ConfigureMuxGpio(muxSweepCount);
		}
	}
}

/**
 * @brief 初始化 SAADC
 */
/**
 * @brief SAADC初始化函数
 * 功能：配置并初始化nRF52的SAADC外设，设置ADC分辨率、过采样、中断优先级等参数
 * 同时初始化多个ADC通道用于多路复用器输入，并配置双缓冲机制
 */
void saadc_init(void)
{
	ret_code_t err_code;
	nrf_drv_saadc_config_t adcConfig  = { .resolution = SAADC_RESOLUTION_VAL_12bit,
										  .oversample = NRF_SAADC_OVERSAMPLE_DISABLED,
										  .interrupt_priority = 7,
										  .low_power_mode = 0
										};
	err_code = nrf_drv_saadc_init(&adcConfig, saadc_callback);
	APP_ERROR_CHECK(err_code);

	// 从AIN4开始配置ADC输入通道
	nrf_saadc_input_t saadcInputChan = NRF_SAADC_INPUT_AIN4;
	for (int i = 0; i < NUM_ADC_CHANS; i++)
	{
		nrf_saadc_channel_config_t channel_config =  NRF_DRV_SAADC_DEFAULT_CHANNEL_CONFIG_SE(saadcInputChan);
		err_code = nrf_drv_saadc_channel_init(saadcInputChan - 1, &channel_config);
		APP_ERROR_CHECK(err_code);

		saadcInputChan++;
	}

	// 配置ADC双缓冲机制，用于连续采样
	err_code = nrf_drv_saadc_buffer_convert(m_buffer_pool[0], SAMPLES_IN_BUFFER);
	APP_ERROR_CHECK(err_code);

	err_code = nrf_drv_saadc_buffer_convert(m_buffer_pool[1], SAMPLES_IN_BUFFER);
	APP_ERROR_CHECK(err_code);

}

/**
 * @brief GPIO初始化函数
 * 功能：配置多路复用器控制引脚为输出模式，并设置初始状态
 * 引脚包括：A、B、C地址线和使能信号EN
 */
void SetupGPIO(void)
{
	nrf_gpio_cfg_output(PIN_MUX_A);
	nrf_gpio_cfg_output(PIN_MUX_B);
	nrf_gpio_cfg_output(PIN_MUX_C);
	nrf_gpio_cfg_output(PIN_MUX_EN);
	nrf_gpio_pin_clear(PIN_MUX_A);
	nrf_gpio_pin_clear(PIN_MUX_B);
	nrf_gpio_pin_clear(PIN_MUX_C);
	nrf_gpio_pin_set(PIN_MUX_EN);
}

/**
 * @brief ADC读数转电压转换函数
 * 功能：将ADC原始读数转换为实际电压值（单位：伏特）
 * @param adcReading ADC原始读数
 * @return 对应的电压值
 */
static float ConvertAdcReadingToVoltage (uint32_t adcReading)
{
	return (float)(adcReading * NUM_MILLIVOLT_PER_LSB);
}

/**
 * @brief 电压转电阻转换函数
 * 功能：根据分压电路原理，将ADC通道电压转换为传感器电阻值
 * 使用公式：R = (R_BIAS * V_ADC / GAIN) / (V_BIAS - V_ADC / GAIN)
 * @param adcChanVoltage ADC通道电压
 * @return 传感器电阻值
 */
static float ConvertVoltageToResistance (float adcChanVoltage)
{
	return (float)((R_BIAS * adcChanVoltage / GAIN) / (V_BIAS - adcChanVoltage / GAIN));
}

/**
 * @brief 多路复用器GPIO配置函数
 * 功能：根据扫描计数配置多路复用器的地址线，选择对应的输入通道
 * 通过设置A、B、C三个地址线的电平状态来选择8个通道之一
 * @param muxSweepCount 当前扫描计数（0-7）
 */
static void ConfigureMuxGpio(uint32_t muxSweepCount)
{
	switch(muxSweepCount)
	{
		case 0 : 
			// 选择通道0：A=0, B=0, C=0
			nrf_gpio_pin_set(PIN_MUX_EN);
			nrf_gpio_pin_clear(PIN_MUX_A);
			nrf_gpio_pin_clear(PIN_MUX_B);
			nrf_gpio_pin_clear(PIN_MUX_C);
			nrf_gpio_pin_clear(PIN_MUX_EN);
			break;
		case 1 : 
			// 选择通道1：A=1, B=0, C=0
			nrf_gpio_pin_set(PIN_MUX_EN);
			nrf_gpio_pin_set(PIN_MUX_A);
			nrf_gpio_pin_clear(PIN_MUX_B);
			nrf_gpio_pin_clear(PIN_MUX_C);
			nrf_gpio_pin_clear(PIN_MUX_EN);
			break;
		case 2 : 
			// 选择通道2：A=0, B=1, C=0
			nrf_gpio_pin_set(PIN_MUX_EN);
			nrf_gpio_pin_clear(PIN_MUX_A);
			nrf_gpio_pin_set(PIN_MUX_B);
			nrf_gpio_pin_clear(PIN_MUX_C);
			nrf_gpio_pin_clear(PIN_MUX_EN);
			break;
		case 3 : 
			// 选择通道3：A=1, B=1, C=0
			nrf_gpio_pin_set(PIN_MUX_EN);
			nrf_gpio_pin_set(PIN_MUX_A);
			nrf_gpio_pin_set(PIN_MUX_B);
			nrf_gpio_pin_clear(PIN_MUX_C);
			nrf_gpio_pin_clear(PIN_MUX_EN);
			break;
		case 4 : 
			// 选择通道4：A=0, B=0, C=1
			nrf_gpio_pin_set(PIN_MUX_EN);
			nrf_gpio_pin_clear(PIN_MUX_A);
			nrf_gpio_pin_clear(PIN_MUX_B);
			nrf_gpio_pin_set(PIN_MUX_C);
			nrf_gpio_pin_clear(PIN_MUX_EN);
			break;
		case 5 : 
			// 选择通道5：A=1, B=0, C=1
			nrf_gpio_pin_set(PIN_MUX_EN);
			nrf_gpio_pin_set(PIN_MUX_A);
			nrf_gpio_pin_clear(PIN_MUX_B);
			nrf_gpio_pin_set(PIN_MUX_C);
			nrf_gpio_pin_clear(PIN_MUX_EN);
			break;
		case 6 : 
			// 选择通道6：A=0, B=1, C=1
			nrf_gpio_pin_set(PIN_MUX_EN);
			nrf_gpio_pin_clear(PIN_MUX_A);
			nrf_gpio_pin_set(PIN_MUX_B);
			nrf_gpio_pin_set(PIN_MUX_C);
			nrf_gpio_pin_clear(PIN_MUX_EN);
			break;
		case 7 : 
			// 选择通道7：A=1, B=1, C=1
			nrf_gpio_pin_set(PIN_MUX_EN);
			nrf_gpio_pin_set(PIN_MUX_A);
			nrf_gpio_pin_set(PIN_MUX_B);
			nrf_gpio_pin_set(PIN_MUX_C);
			nrf_gpio_pin_clear(PIN_MUX_EN);
			break;
		default :
			// 默认选择通道0
			nrf_gpio_pin_set(PIN_MUX_EN);
			nrf_gpio_pin_clear(PIN_MUX_A);
			nrf_gpio_pin_clear(PIN_MUX_B);
			nrf_gpio_pin_clear(PIN_MUX_C);
			nrf_gpio_pin_clear(PIN_MUX_EN);
			break;
	}
}

/**
 * @brief 主函数 - 应用程序入口
 * 功能：初始化系统外设（电源管理、GPIO、UART、SAADC等），启动多路复用器扫描
 * 和ADC采样，进入主循环等待中断处理采样数据
 */
int main(void)
{
	//nrf_delay_ms(500);
	// 初始化电源管理模块
	uint32_t err_code = nrf_drv_power_init(NULL);
	APP_ERROR_CHECK(err_code);

	// 初始化电源管理
	ret_code_t ret_code = nrf_pwr_mgmt_init();
	APP_ERROR_CHECK(ret_code);

	// 初始化GPIO和串口
	SetupGPIO();
	uart_config();
	printf("\r\n Readout V2 \r\n");
	
	// 初始化SAADC和采样事件
	saadc_init();
	saadc_sampling_event_init();
	nrf_delay_ms(500);
	ConfigureMuxGpio(0);
	saadc_sampling_event_enable();

	// 主循环 - 实际工作在中断中完成
	while (1)
	{
		//nrf_gpio_pin_toggle(PIN_MUX_A);
		//nrf_gpio_pin_toggle(LED_PIN_2);

		//nrf_delay_ms(500);
		//nrf_pwr_mgmt_run();
		//NRF_LOG_FLUSH();
	}
}


/** @} */
