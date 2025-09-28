/**
 * @file main.c
 * @brief Readout V2 传感器读出程序
 * 
 * 本程序用于nRF系列微控制器，通过SAADC（模数转换器）读取多个传感器通道的模拟信号。
 * 程序使用GPIO控制8选1多路复用器（MUX）来切换不同的传感器通道，每个通道通过ADC采样3次取平均值。
 * 采样数据转换为电压值，再转换为传感器电阻值，并通过UART串口输出所有通道的电阻值。
 * 采样频率由定时器控制，每2ms触发一次ADC采样，完成所有通道扫描后输出数据。
 * 
 * 主要功能：
 * 1. 初始化UART通信接口用于数据输出
 * 2. 配置GPIO控制多路复用器
 * 3. 初始化SAADC进行12位ADC采样
 * 4. 使用定时器和PPI实现定时采样
 * 5. 对采样数据进行平均、电压转换、电阻计算
 * 6. 通过串口输出所有传感器通道的电阻值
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

#define UART_TX_BUF_SIZE 256                         /**< UART发送缓冲区大小 */
#define UART_RX_BUF_SIZE 256                         /**< UART接收缓冲区大小 */

#define NUM_MILLIVOLT_PER_LSB (3.6 / 4096)           /**< ADC每LSB对应的毫伏数（3.6V参考电压，12位ADC） */
#define R_BIAS 1355                                  /**< 偏置电阻值（欧姆） */
#define V_BIAS 1.25                                  /**< 偏置电压（伏特） */
#define GAIN 8.925                                   /**< 放大增益 */

#define NUM_ADC_CHANS 3                              /**< ADC通道数量 */
#define SAMPLES_IN_BUFFER NUM_ADC_CHANS              /**< 每次缓冲区采样数量 */
#define MUX_NUM_CHANNNELS 8                          /**< 多路复用器通道数量 */
#define MUX_LAST_CHANNEL (SAMPLES_IN_BUFFER * MUX_NUM_CHANNNELS - 1) /**< 最后一个通道索引 */
#define PIN_MUX_A 11                                 /**< MUX控制引脚A */
#define PIN_MUX_B 12                                 /**< MUX控制引脚B */
#define PIN_MUX_C 13                                 /**< MUX控制引脚C */
#define PIN_MUX_EN 14                                /**< MUX使能引脚 */

#define AVG_NUM_SAMPLES 3                            /**< 每个通道平均采样次数 */

static float ConvertAdcReadingToVoltage (uint32_t adcReading);  /**< ADC读数转换为电压的函数声明 */
static float ConvertVoltageToResistance (float adcChanVoltage); /**< 电压转换为电阻的函数声明 */
static void ConfigureMuxGpio(uint32_t muxSweepCount);           /**< 配置MUX GPIO控制引脚的函数声明 */

volatile uint8_t state = 1;                                     /**< 状态变量 */
static const nrf_drv_timer_t m_timer = NRF_DRV_TIMER_INSTANCE(0); /**< 定时器实例 */
static nrf_saadc_value_t     m_buffer_pool[2][SAMPLES_IN_BUFFER]; /**< ADC双缓冲区 */
static nrf_ppi_channel_t     m_ppi_channel;                     /**< PPI通道 */
static uint32_t              muxSweepCount = 0;                 /**< 当前MUX扫描计数 */
static uint32_t              avgCount = 0;                      /**< 平均计数 */
uint32_t adcBuffer[NUM_ADC_CHANS * MUX_NUM_CHANNNELS] = {0};    /**< ADC采样缓冲区，存储所有通道的累加值 */

/**
 * @brief UART事件处理函数
 * @param p_event UART事件指针
 * 
 * 处理UART通信事件，目前为空实现
 */
void uart_events_handler(app_uart_evt_t * p_event)
{
}

/**
 * @brief UART错误处理函数
 * @param p_event UART事件指针
 * 
 * 处理UART通信错误和FIFO错误
 */
void uart_error_handle(app_uart_evt_t * p_event)
{
	if (p_event->evt_type == APP_UART_COMMUNICATION_ERROR)
	{
		APP_ERROR_HANDLER(p_event->data.error_communication);  /**< 处理通信错误 */
	}
	else if (p_event->evt_type == APP_UART_FIFO_ERROR)
	{
		APP_ERROR_HANDLER(p_event->data.error_code);           /**< 处理FIFO错误 */
	}
}
 
/**
 * @brief UART初始化函数
 * 
 * 配置UART参数并初始化FIFO
 */
void uart_config(void)
{
	uint32_t err_code;
	const app_uart_comm_params_t comm_params =
	{
		RX_PIN_NUMBER,              /**< 接收引脚 */
		TX_PIN_NUMBER,              /**< 发送引脚 */
		RTS_PIN_NUMBER,             /**< RTS引脚 */
		CTS_PIN_NUMBER,             /**< CTS引脚 */
		APP_UART_FLOW_CONTROL_DISABLED, /**< 禁用流控制 */
		false,                      /**< 不使用奇偶校验 */
		UART_BAUDRATE_BAUDRATE_Baud1M /**< 1Mbps波特率 */
	};
 
	APP_UART_FIFO_INIT(&comm_params,
					   UART_RX_BUF_SIZE,
					   UART_TX_BUF_SIZE,
					   uart_events_handler,
					   APP_IRQ_PRIORITY_LOWEST,
					   err_code);
	APP_ERROR_CHECK(err_code);  /**< 检查初始化错误 */
}
 

/**
 * @brief 定时器中断处理函数
 * @param event_type 定时器事件类型
 * @param p_context 上下文指针
 * 
 * 定时器回调函数，目前为空实现
 */
void timer_handler(nrf_timer_event_t event_type, void * p_context)
{
}


/**
 * @brief SAADC采样事件初始化函数
 * 
 * 初始化PPI和定时器，实现定时触发SAADC采样的功能
 */
void saadc_sampling_event_init(void)
{
	ret_code_t err_code;

	err_code = nrf_drv_ppi_init();  /**< 初始化PPI外设 */
	APP_ERROR_CHECK(err_code);

	nrf_drv_timer_config_t timer_cfg = NRF_DRV_TIMER_DEFAULT_CONFIG;
	timer_cfg.bit_width = NRF_TIMER_BIT_WIDTH_32;  /**< 设置定时器为32位 */
	err_code = nrf_drv_timer_init(&m_timer, &timer_cfg, timer_handler);
	APP_ERROR_CHECK(err_code);

	/* 设置定时器比较事件，每2ms触发一次 */
	uint32_t ticks = nrf_drv_timer_ms_to_ticks(&m_timer, 2);
	nrf_drv_timer_extended_compare(&m_timer,
								   NRF_TIMER_CC_CHANNEL0,
								   ticks,
								   NRF_TIMER_SHORT_COMPARE0_CLEAR_MASK,
								   false);
	nrf_drv_timer_enable(&m_timer);  /**< 使能定时器 */

	uint32_t timer_compare_event_addr = nrf_drv_timer_compare_event_address_get(&m_timer,
																				NRF_TIMER_CC_CHANNEL0);
	uint32_t saadc_sample_task_addr   = nrf_drv_saadc_sample_task_get();

	/* 配置PPI通道，使定时器比较事件触发SAADC采样任务 */
	err_code = nrf_drv_ppi_channel_alloc(&m_ppi_channel);
	APP_ERROR_CHECK(err_code);

	err_code = nrf_drv_ppi_channel_assign(m_ppi_channel,
										  timer_compare_event_addr,
										  saadc_sample_task_addr);
	APP_ERROR_CHECK(err_code);
}


/**
 * @brief 使能SAADC采样事件
 * 
 * 使能PPI通道，开始定时采样
 */
void saadc_sampling_event_enable(void)
{
	ret_code_t err_code = nrf_drv_ppi_channel_enable(m_ppi_channel);
	APP_ERROR_CHECK(err_code);
}


/**
 * @brief SAADC回调函数
 * @param p_event SAADC事件指针
 * 
 * 处理SAADC采样完成事件，累加采样数据，控制MUX切换，计算平均值并输出
 */
void saadc_callback(nrf_drv_saadc_evt_t const * p_event)
{
	if (p_event->type == NRF_DRV_SAADC_EVT_DONE)
	{
		ret_code_t err_code;

		err_code = nrf_drv_saadc_buffer_convert(p_event->data.done.p_buffer, SAMPLES_IN_BUFFER);
		APP_ERROR_CHECK(err_code);

		uint32_t muxChannel = 0;
		for (uint32_t i = 0; i < SAMPLES_IN_BUFFER; i++)
		{ // 遍历当前扫描的所有ADC通道，将读数累加到缓冲区
			uint32_t adcReading = 0;
			muxChannel = NUM_ADC_CHANS * muxSweepCount + i;
			
			if (p_event->data.done.p_buffer[i] > 0)
				adcReading = p_event->data.done.p_buffer[i];  /**< 获取有效的ADC读数 */

			adcBuffer[muxChannel] += adcReading;  /**< 累加到对应通道缓冲区 */
		}
		muxSweepCount = (muxSweepCount < MUX_NUM_CHANNNELS - 1) ? (muxSweepCount + 1) : 0;
		ConfigureMuxGpio(muxSweepCount);  /**< 配置下一个MUX通道 */
	
		if (muxChannel == MUX_LAST_CHANNEL) // 完成一次完整扫描，所有传感器通道都已采样
			avgCount++;

		if (avgCount == AVG_NUM_SAMPLES)
		{ // 达到平均采样次数，对每个通道取平均值，转换为电阻值，发送串口数据
			for (uint32_t i = 0; i < NUM_ADC_CHANS * MUX_NUM_CHANNNELS; i++)
			{
				float adcAvgChanRead = 0.0, adcChanVoltage = 0.0, sensorResistance = 0.0;

				adcAvgChanRead = (float)(adcBuffer[i] / (AVG_NUM_SAMPLES));  /**< 计算平均ADC读数 */
				adcChanVoltage = ConvertAdcReadingToVoltage(adcAvgChanRead); /**< 转换为电压 */
				sensorResistance = ConvertVoltageToResistance(adcChanVoltage); /**< 转换为电阻 */

				if (i < MUX_LAST_CHANNEL)
					printf("%.1f,", sensorResistance);  /**< 输出逗号分隔的电阻值 */
				else
					printf("%.1f\r\n", sensorResistance);  /**< 最后一个值后添加换行 */
			}
			avgCount = 0;  /**< 重置平均计数 */
			memset(adcBuffer, 0, sizeof(adcBuffer));  /**< 清空ADC缓冲区 */
			
			muxSweepCount = 0;  /**< 重置MUX扫描计数 */
			ConfigureMuxGpio(muxSweepCount);  /**< 重置MUX到第一个通道 */
		}
	}
}

/**
 * @brief SAADC初始化函数
 * 
 * 配置SAADC参数，初始化ADC通道和缓冲区
 */
void saadc_init(void)
{
	ret_code_t err_code;
	nrf_drv_saadc_config_t adcConfig  = { .resolution = SAADC_RESOLUTION_VAL_12bit,     /**< 12位分辨率 */
										  .oversample = NRF_SAADC_OVERSAMPLE_DISABLED,     /**< 禁用过采样 */
										  .interrupt_priority = 7,                        /**< 中断优先级 */
										  .low_power_mode = 0                             /**< 正常功耗模式 */
										};
	err_code = nrf_drv_saadc_init(&adcConfig, saadc_callback);
	APP_ERROR_CHECK(err_code);

	nrf_saadc_input_t saadcInputChan = NRF_SAADC_INPUT_AIN4;  /**< 从AIN4开始配置ADC输入 */
	for (int i = 0; i < NUM_ADC_CHANS; i++)
	{
		nrf_saadc_channel_config_t channel_config =  NRF_DRV_SAADC_DEFAULT_CHANNEL_CONFIG_SE(saadcInputChan);
		err_code = nrf_drv_saadc_channel_init(saadcInputChan - 1, &channel_config);  /**< 初始化ADC通道 */
		APP_ERROR_CHECK(err_code);

		saadcInputChan++;  /**< 切换到下一个ADC输入通道 */
	}

	err_code = nrf_drv_saadc_buffer_convert(m_buffer_pool[0], SAMPLES_IN_BUFFER);  /**< 配置第一个缓冲区 */
	APP_ERROR_CHECK(err_code);

	err_code = nrf_drv_saadc_buffer_convert(m_buffer_pool[1], SAMPLES_IN_BUFFER);  /**< 配置第二个缓冲区 */
	APP_ERROR_CHECK(err_code);
}

/**
 * @brief GPIO初始化函数
 * 
 * 配置MUX控制GPIO引脚并设置初始状态
 */
void SetupGPIO(void)
{
	nrf_gpio_cfg_output(PIN_MUX_A);  /**< 配置MUX_A为输出 */
	nrf_gpio_cfg_output(PIN_MUX_B);  /**< 配置MUX_B为输出 */
	nrf_gpio_cfg_output(PIN_MUX_C);  /**< 配置MUX_C为输出 */
	nrf_gpio_cfg_output(PIN_MUX_EN); /**< 配置MUX_EN为输出 */
	nrf_gpio_pin_clear(PIN_MUX_A);   /**< 清零控制引脚A、B、C */
	nrf_gpio_pin_clear(PIN_MUX_B);
	nrf_gpio_pin_clear(PIN_MUX_C);
	nrf_gpio_pin_set(PIN_MUX_EN);    /**< 设置MUX使能引脚为高电平 */
}

/**
 * @brief ADC读数转换为电压值
 * @param adcReading ADC读数值
 * @return 对应的电压值（伏特）
 * 
 * 根据参考电压和12位ADC分辨率将ADC读数转换为电压
 */
static float ConvertAdcReadingToVoltage (uint32_t adcReading)
{
	return (float)(adcReading * NUM_MILLIVOLT_PER_LSB);  /**< 乘以每LSB的电压值 */
}

/**
 * @brief 电压值转换为传感器电阻
 * @param adcChanVoltage 通道电压值
 * @return 传感器电阻值（欧姆）
 * 
 * 根据分压电路公式计算传感器电阻值
 */
static float ConvertVoltageToResistance (float adcChanVoltage)
{
	return (float)((R_BIAS * adcChanVoltage / GAIN) / (V_BIAS - adcChanVoltage / GAIN));
}

/**
 * @brief 配置MUX GPIO控制引脚
 * @param muxSweepCount MUX扫描计数（0-7）
 * 
 * 根据扫描计数配置MUX的A、B、C控制引脚，实现8选1通道切换
 * 先拉高使能引脚，然后设置地址线，最后拉低使能引脚完成切换
 */
static void ConfigureMuxGpio(uint32_t muxSweepCount)
{
	switch(muxSweepCount)
	{
		case 0 :  // 通道0: 000
			nrf_gpio_pin_set(PIN_MUX_EN);    /**< 拉高使能 */
			nrf_gpio_pin_clear(PIN_MUX_A);   /**< A=0 */
			nrf_gpio_pin_clear(PIN_MUX_B);   /**< B=0 */
			nrf_gpio_pin_clear(PIN_MUX_C);   /**< C=0 */
			nrf_gpio_pin_clear(PIN_MUX_EN);  /**< 拉低使能完成切换 */
			break;
		case 1 :  // 通道1: 001
			nrf_gpio_pin_set(PIN_MUX_EN);
			nrf_gpio_pin_set(PIN_MUX_A);     /**< A=1 */
			nrf_gpio_pin_clear(PIN_MUX_B);
			nrf_gpio_pin_clear(PIN_MUX_C);
			nrf_gpio_pin_clear(PIN_MUX_EN);
			break;
		case 2 :  // 通道2: 010
			nrf_gpio_pin_set(PIN_MUX_EN);
			nrf_gpio_pin_clear(PIN_MUX_A);
			nrf_gpio_pin_set(PIN_MUX_B);     /**< B=1 */
			nrf_gpio_pin_clear(PIN_MUX_C);
			nrf_gpio_pin_clear(PIN_MUX_EN);
			break;
		case 3 :  // 通道3: 011
			nrf_gpio_pin_set(PIN_MUX_EN);
			nrf_gpio_pin_set(PIN_MUX_A);
			nrf_gpio_pin_set(PIN_MUX_B);
			nrf_gpio_pin_clear(PIN_MUX_C);
			nrf_gpio_pin_clear(PIN_MUX_EN);
			break;
		case 4 :  // 通道4: 100
			nrf_gpio_pin_set(PIN_MUX_EN);
			nrf_gpio_pin_clear(PIN_MUX_A);
			nrf_gpio_pin_clear(PIN_MUX_B);
			nrf_gpio_pin_set(PIN_MUX_C);     /**< C=1 */
			nrf_gpio_pin_clear(PIN_MUX_EN);
			break;
		case 5 :  // 通道5: 101
			nrf_gpio_pin_set(PIN_MUX_EN);
			nrf_gpio_pin_set(PIN_MUX_A);
			nrf_gpio_pin_clear(PIN_MUX_B);
			nrf_gpio_pin_set(PIN_MUX_C);
			nrf_gpio_pin_clear(PIN_MUX_EN);
			break;
		case 6 :  // 通道6: 110
			nrf_gpio_pin_set(PIN_MUX_EN);
			nrf_gpio_pin_clear(PIN_MUX_A);
			nrf_gpio_pin_set(PIN_MUX_B);
			nrf_gpio_pin_set(PIN_MUX_C);
			nrf_gpio_pin_clear(PIN_MUX_EN);
			break;
		case 7 :  // 通道7: 111
			nrf_gpio_pin_set(PIN_MUX_EN);
			nrf_gpio_pin_set(PIN_MUX_A);
			nrf_gpio_pin_set(PIN_MUX_B);
			nrf_gpio_pin_set(PIN_MUX_C);
			nrf_gpio_pin_clear(PIN_MUX_EN);
			break;
		default : // 默认回到通道0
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
 * 
 * 初始化电源管理、GPIO、UART、SAADC和定时器，启动采样并进入主循环
 */
int main(void)
{
	//nrf_delay_ms(500);
	uint32_t err_code = nrf_drv_power_init(NULL);  /**< 初始化电源管理 */
	APP_ERROR_CHECK(err_code);

	ret_code_t ret_code = nrf_pwr_mgmt_init();     /**< 初始化电源管理模块 */
	APP_ERROR_CHECK(ret_code);

	SetupGPIO();           /**< 初始化GPIO引脚 */
	uart_config();         /**< 初始化UART */
	printf("\r\n Readout V2 \r\n");  /**< 输出启动信息 */
	
	saadc_init();          /**< 初始化SAADC */
	saadc_sampling_event_init();  /**< 初始化采样事件 */
	nrf_delay_ms(500);     /**< 延时500ms等待稳定 */
	ConfigureMuxGpio(0);   /**< 设置MUX到第一个通道 */
	saadc_sampling_event_enable();  /**< 使能采样 */

	while (1)
	{
		//nrf_gpio_pin_toggle(PIN_MUX_A);
		//nrf_gpio_pin_toggle(LED_PIN_2);

		//nrf_delay_ms(500);
		//nrf_pwr_mgmt_run();
		//NRF_LOG_FLUSH();
		// 主循环，保持系统运行，采样由中断驱动
	}
}


/** @} */
