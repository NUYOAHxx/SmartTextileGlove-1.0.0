#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>
#include "nrf.h"
#include "nrf_drv_saadc.h"
#include "nrf_drv_ppi.h"
#include "nrf_drv_timer.h"
#include "nordic_common.h"
#include "app_error.h"
#include "ble_err.h"
#include "app_uart.h"
#include "ble_db_discovery.h"
#include "app_timer.h"
#include "app_util.h"
#include "bsp_btn_ble.h"
#include "ble.h"
#include "ble_gap.h"
#include "ble_hci.h"
#include "nrf_sdh.h"
#include "nrf_sdh_ble.h"
#include "nrf_sdh_soc.h"
#include "app_util_platform.h"
#include "nrf_pwr_mgmt.h"
#include "nrf_drv_power.h"
#include "ble_advdata.h"
#include "ble_nus_c.h"
#include "nrf_ble_gatt.h"

#include "nrf_log.h"
#include "nrf_log_ctrl.h"
#include "nrf_log_default_backends.h"

#include "nrf_delay.h"
#include "nrf_gpio.h"
#include "boards.h"
#include "app_error.h"
#include "SEGGER_RTT.h"

#define APP_SHUTDOWN_HANDLER_PRIORITY APP_IRQ_PRIORITY_LOW			

/***************************************************************************************************
 * @section BLE DEFINES
 * @brief Bluetooth Low Energy (BLE) 全局宏定义.
 **************************************************************************************************/
#define APP_BLE_CONN_CFG_TAG    1                                       /**< 标签，引用 @ref sd_ble_cfg_set 设置的BLE协议栈配置. */
#define APP_BLE_OBSERVER_PRIO   1                                       /**< 应用的BLE观察者优先级. 通常无需修改. */

#define UART_TX_BUF_SIZE        1024                                    /**< UART 发送缓冲区大小 (字节). */
#define UART_RX_BUF_SIZE        256                                     /**< UART 接收缓冲区大小 (字节). */

#define NUS_SERVICE_UUID_TYPE   BLE_UUID_TYPE_VENDOR_BEGIN              /**< Nordic UART Service (NUS) 的UUID类型 (供应商特定). */

#define SCAN_INTERVAL           0x00A0                                  /**< 扫描间隔, 单位 0.625 ms. (0x00A0 = 160 -> 100 ms) */
#define SCAN_WINDOW             0x0050                                  /**< 扫描窗口, 单位 0.625 ms. (0x0050 = 80 -> 50 ms). 在每个扫描间隔中，设备会持续扫描50ms. */
#define SCAN_TIMEOUT            0x0000                                  /**< 扫描超时. 0x0000 表示禁用超时，持续扫描. */

#define MIN_CONNECTION_INTERVAL MSEC_TO_UNITS(7.5, UNIT_1_25_MS)        /**< 最小连接间隔 (7.5 ms). */
#define MAX_CONNECTION_INTERVAL MSEC_TO_UNITS(10.0, UNIT_1_25_MS)       /**< 最大连接间隔 (10 ms). */
#define SLAVE_LATENCY           0                                       /**< 从机延迟. 0 表示从机在每个连接事件都必须响应. */
#define SUPERVISION_TIMEOUT     MSEC_TO_UNITS(4000, UNIT_10_MS)         /**< 连接监控超时 (4000 ms). 如果在此时间内未收到任何包，连接将被视为断开. */

#define UUID16_SIZE             2                                       /**< 16位 UUID 的大小 (字节). */
#define UUID32_SIZE             4                                       /**< 32位 UUID 的大小 (字节). */
#define UUID128_SIZE            16                                      /**< 128位 UUID 的大小 (字节). */

#define ECHOBACK_BLE_UART_DATA  1                                       /**< 是否将通过NUS接收到的数据回传给发送方. 0 表示禁用. */

/***************************************************************************************************
 * @section SAADC DEFINES
 * @brief SAADC (模数转换器) 和传感器处理相关宏定义.
 **************************************************************************************************/
#define NUM_MILLIVOLT_PER_LSB (3.6/4096)                                /**< ADC每一单位数值对应的电压值 (mV). Vref=3.6V, 12-bit ADC (2^12=4096). */
/* 以下为电阻计算公式的参数 (R_sensor = (R_BIAS * V_out/GAIN) / (V_BIAS - V_out/GAIN)) */
#define R_BIAS								(9100)                        /**< 偏置电阻值 (欧姆). */
#define V_BIAS								(1.202)                       /**< 偏置电压 (伏特). */
#define GAIN									(15)                          /**< 运算放大器的增益. */

#define NUM_ADC_CHANS 				(4)                                   /**< SAADC物理通道数量. */
#define SAMPLES_IN_BUFFER     NUM_ADC_CHANS                       /**< 每个SAADC缓冲区中的采样数, 与物理通道数相等. */
#define MUX_NUM_CHANNNELS 		(8)                                   /**< 外部模拟多路复用器的通道数. */
#define MUX_LAST_CHANNEL      (SAMPLES_IN_BUFFER * MUX_NUM_CHANNNELS - 1) /**< 最后一个逻辑传感器的索引 (31). */
#define PIN_MUX_A 						(11)                                  /**< 多路复用器选择引脚 A 的GPIO号. */
#define PIN_MUX_B 						(12)                                  /**< 多路复用器选择引脚 B 的GPIO号. */
#define PIN_MUX_C 						(13)                                  /**< 多路复用器选择引脚 C 的GPIO号. */
#define PIN_MUX_EN 					  (14)                                  /**< 多路复用器使能引脚的GPIO号. */

#define AVG_NUM_SAMPLES			 						(3.0)                       /**< 对每个传感器进行平均采样的次数. */
#define ADC_TRIGGER_INTERVAL_MS     		(2.0)                       /**< ADC采样触发定时器的间隔 (毫秒). */
#define MAX_MSG_SIZE_BYTES     					(20)                        /**< 通过BLE NUS发送的单包最大字节数. */
#define MAX_MSG_PAYLOAD_SIZE_BYTES      (MAX_MSG_SIZE_BYTES - 2)    /**< 单包最大有效载荷字节数 (总长度-2字节头部). */
#define NUM_BYTES_TO_SEND		 	 					(7)                         /**< (未使用) 之前可能用于测试的发送字节数. */
#define SER_STR_SIZE										(250)                       /**< 用于存储所有传感器数据的字符串缓冲区的最大大小. */

/***************************************************************************************************
 * @section Private Variables
 * @brief 模块级私有/静态变量.
 **************************************************************************************************/

/* BLE 相关变量 */
BLE_NUS_C_DEF(m_ble_nus_c);                                             /**< BLE NUS 客户端服务实例. */
NRF_BLE_GATT_DEF(m_gatt);                                               /**< GATT 模块实例. */
BLE_DB_DISCOVERY_DEF(m_db_disc);                                        /**< 数据库发现模块实例. 用于发现对端设备的服务. */

static uint16_t m_ble_nus_max_data_len = BLE_GATT_ATT_MTU_DEFAULT - OPCODE_LENGTH - HANDLE_LENGTH; /**< 当前连接中，NUS服务可单次发送的最大数据长度 (字节). */
//const uint8_t leds_list[LEDS_NUMBER] = LEDS_LIST;

/**************** SAADC Private Function Prototypes ***************/
/**
 * @brief 将ADC原始读数转换为电压值.
 * @param[in] adcReading 12位的ADC原始读数.
 * @return float 计算出的电压值 (V).
 */
static float ConvertAdcReadingToVoltage (uint32_t adcReading);

/**
 * @brief 将电压值转换为传感器电阻值.
 * @param[in] adcChanVoltage 从传感器前端电路测量到的电压值.
 * @return float 计算出的电阻值 (Ohm).
 */
static float ConvertVoltageToResistance (float adcChanVoltage);

/**
 * @brief 根据当前的扫描次数配置外部多路复用器的GPIO选择引脚.
 * @param[in] muxSweepCount 当前的MUX扫描计数值 (0-7).
 */
static void ConfigureMuxGpio(uint32_t muxSweepCount);

/**************** SAADC Private Variables ***************/
static const nrf_drv_timer_t m_timer = NRF_DRV_TIMER_INSTANCE(3);       /**< 用于触发SAADC采样的定时器实例 (TIMER3). */
static nrf_saadc_value_t     m_buffer_pool[2][SAMPLES_IN_BUFFER];       /**< SAADC 双缓冲区. SAADC硬件会自动在两个缓冲区之间切换. */
static nrf_ppi_channel_t     m_ppi_channel;                             /**< PPI 通道. 用于连接定时器事件和SAADC采样任务. */
static uint32_t              muxSweepCount = 0;                         /**< 多路复用器扫描计数器, 范围 0 到 (MUX_NUM_CHANNNELS - 1). */
static uint32_t				 avgCount = 0;                              /**< 平均采样计数器, 范围 0 到 (AVG_NUM_SAMPLES - 1). */
float sensResBuf[NUM_ADC_CHANS * MUX_NUM_CHANNNELS] = {0};               /**< 传感器电阻值累加缓冲区, 用于计算平均值. 大小为32. */
//static const nrf_drv_timer_t p_timer = NRF_DRV_TIMER_INSTANCE(1);     /**< (已注释掉) 可能用于性能分析的第二个定时器实例. */


/**
 * @brief 使能SAADC采样事件.
 * @details 本质上是使能连接定时器和SAADC的PPI通道.
 */
void saadc_sampling_event_enable(void)
{
	// 使能PPI通道后，硬件定时器事件将自动触发SAADC采样任务
	ret_code_t err_code = nrf_drv_ppi_channel_enable(m_ppi_channel);

	APP_ERROR_CHECK(err_code);
}

/**@brief 为连接请求设置的连接参数. */
static ble_gap_conn_params_t const m_connection_param =
{
	(uint16_t)MIN_CONNECTION_INTERVAL,  // Minimum connection
	(uint16_t)MAX_CONNECTION_INTERVAL,  // Maximum connection
	(uint16_t)SLAVE_LATENCY,            // Slave latency
	(uint16_t)SUPERVISION_TIMEOUT       // Supervision time-out
};

/** @brief 扫描时使用的参数. */
static ble_gap_scan_params_t const m_scan_params =
{
	.active   = 1,
	.interval = SCAN_INTERVAL,
	.window   = SCAN_WINDOW,
	.timeout  = SCAN_TIMEOUT,
	#if (NRF_SD_BLE_API_VERSION <= 2)
		.selective   = 0,
		.p_whitelist = NULL,
	#endif
	#if (NRF_SD_BLE_API_VERSION >= 3)
		.use_whitelist = 0,
	#endif
};

/**@brief NUS 服务UUID. 用于在扫描时识别目标设备. */
static ble_uuid_t const m_nus_uuid =
{
	.uuid = BLE_UUID_NUS_SERVICE,
	.type = NUS_SERVICE_UUID_TYPE
};


/**
 * @brief SoftDevice断言处理回调函数.
 *
 * @details 当SoftDevice内部发生断言失败时，此函数将被调用.
 * @warning 此处理函数仅为示例，不适用于最终产品. SoftDevice发生断言后，系统只能通过复位恢复.
 *
 * @param[in] line_num    发生断言失败的代码行号.
 * @param[in] p_file_name 发生断言失败的文件名.
 */
void assert_nrf_callback(uint16_t line_num, const uint8_t * p_file_name)
{
	app_error_handler(0xDEADBEEF, line_num, p_file_name);
}


/**
 * @brief 启动BLE扫描.
 * @details 使用预定义的 `m_scan_params` 参数开始扫描，并设置BSP指示灯状态为扫描中.
 */
static void scan_start(void)
{
	ret_code_t ret;

	ret = sd_ble_gap_scan_start(&m_scan_params);
	APP_ERROR_CHECK(ret);

	// 设置LED指示灯为扫描状态
	ret = bsp_indication_set(BSP_INDICATE_SCANNING);
	APP_ERROR_CHECK(ret);
}


/**
 * @brief 数据库发现事件处理函数.
 *
 * @details 此函数是数据库发现模块的回调.
 *          根据发现的UUID，此函数应将事件转发到相应的服务客户端进行处理.
 *
 * @param[in] p_event  指向数据库发现事件的指针.
 */
static void db_disc_handler(ble_db_discovery_evt_t * p_evt)
{
	// 将DB发现事件传递给NUS客户端模块进行处理
	ble_nus_c_on_db_disc_evt(&m_ble_nus_c, p_evt);
}


/**@brief Function for handling characters received by the Nordic UART Service.
 *
 * @details This function takes a list of characters of length data_len and prints the characters out on UART.
 *          If @ref ECHOBACK_BLE_UART_DATA is set, the data is sent back to sender.
 */
static void ble_nus_chars_received_uart_print(uint8_t * p_data, uint16_t data_len)	BLE NUS接收到的数据处理函数
{
	ret_code_t ret_val;

	NRF_LOG_DEBUG("Receiving data.");
	NRF_LOG_HEXDUMP_DEBUG(p_data, data_len);

	for (uint32_t i = 0; i < data_len; i++)
	{
		do
		{
			ret_val = app_uart_put(p_data[i]);
			if ((ret_val != NRF_SUCCESS) && (ret_val != NRF_ERROR_BUSY))
			{
				NRF_LOG_ERROR("app_uart_put failed for index 0x%04x.", i);
				APP_ERROR_CHECK(ret_val);
			}
		} while (ret_val == NRF_ERROR_BUSY);
	}
	if (p_data[data_len-1] == '\r')
	{
		while (app_uart_put('\n') == NRF_ERROR_BUSY);
	}
	if (ECHOBACK_BLE_UART_DATA)
	{
		// Send data back to peripheral.
		do
		{
			ret_val = ble_nus_c_string_send(&m_ble_nus_c, p_data, data_len);
			if ((ret_val != NRF_SUCCESS) && (ret_val != NRF_ERROR_BUSY))
			{
				NRF_LOG_ERROR("Failed sending NUS message. Error 0x%x. ", ret_val);
				APP_ERROR_CHECK(ret_val);
			}
		} while (ret_val == NRF_ERROR_BUSY);
	}
}


/**@brief   Function for handling app_uart events.
 *
 * @details This function will receive a single character from the app_uart module and append it to
 *          a string. The string will be be sent over BLE when the last character received was a
 *          'new line' '\n' (hex 0x0A) or if the string has reached the maximum data length.
 */
void uart_event_handle(app_uart_evt_t * p_event)
{
	static uint8_t data_array[BLE_NUS_MAX_DATA_LEN];
	static uint16_t index = 0;
	uint32_t ret_val;

	switch (p_event->evt_type)
	{
		/**@snippet [Handling data from UART] */
		case APP_UART_DATA_READY:
			UNUSED_VARIABLE(app_uart_get(&data_array[index]));
			index++;

			if ((data_array[index - 1] == '\n') || (index >= (m_ble_nus_max_data_len)))
			{
				NRF_LOG_DEBUG("Ready to send data over BLE NUS");
				NRF_LOG_HEXDUMP_DEBUG(data_array, index);

				do
				{
					ret_val = ble_nus_c_string_send(&m_ble_nus_c, data_array, index);
					if ( (ret_val != NRF_ERROR_INVALID_STATE) && (ret_val != NRF_ERROR_BUSY) )
					{
						APP_ERROR_CHECK(ret_val);
					}
				} while (ret_val == NRF_ERROR_BUSY);

				index = 0;
			}
			break;

		/**@snippet [Handling data from UART] */
		case APP_UART_COMMUNICATION_ERROR:
			NRF_LOG_ERROR("Communication error occurred while handling UART.");
			APP_ERROR_HANDLER(p_event->data.error_communication);
			break;

		case APP_UART_FIFO_ERROR:
			NRF_LOG_ERROR("Error occurred in FIFO module used by UART.");
			APP_ERROR_HANDLER(p_event->data.error_code);
			break;

		default:
			break;
	}
}


/**@brief Callback handling NUS Client events.
 *
 * @details This function is called to notify the application of NUS client events.
 *
 * @param[in]   p_ble_nus_c   NUS Client Handle. This identifies the NUS client
 * @param[in]   p_ble_nus_evt Pointer to the NUS Client event.
 */

/**@snippet [Handling events from the ble_nus_c module] */
static void ble_nus_c_evt_handler(ble_nus_c_t * p_ble_nus_c, ble_nus_c_evt_t const * p_ble_nus_evt)
{
	ret_code_t err_code;

	switch (p_ble_nus_evt->evt_type)
	{
		// 事件：服务发现完成
		case BLE_NUS_C_EVT_DISCOVERY_COMPLETE:
			NRF_LOG_INFO("Discovery complete.");
			// 将发现的服务句柄分配给NUS客户端实例
			err_code = ble_nus_c_handles_assign(p_ble_nus_c, p_ble_nus_evt->conn_handle, &p_ble_nus_evt->handles);
			APP_ERROR_CHECK(err_code);

			// 启用来自外设的TX通知，以便接收数据
			err_code = ble_nus_c_tx_notif_enable(p_ble_nus_c);
			APP_ERROR_CHECK(err_code);
			NRF_LOG_INFO("Connected to device with Nordic UART Service.");
		
			// 至此，与外设的连接已完全建立，最终可以启动ADC进行数据采集
			saadc_sampling_event_enable();
		  printf("\r\nConnection established! ADC started.\r\n");
			break;

		// 事件：接收到NUS TX数据
		case BLE_NUS_C_EVT_NUS_TX_EVT:
			// 将接收到的数据打印到UART
			ble_nus_chars_received_uart_print(p_ble_nus_evt->p_data, p_ble_nus_evt->data_len);
			break;

		// 事件：断开连接
		case BLE_NUS_C_EVT_DISCONNECTED:
			NRF_LOG_INFO("Disconnected.");
			// 重新开始扫描
			scan_start();
			break;
	}
}
/**@snippet [Handling events from the ble_nus_c module] */


/**
 * @brief Function for shutdown events.
 *
 * @param[in]   event       Shutdown type.
 */
static bool shutdown_handler(nrf_pwr_mgmt_evt_t event)
{
	ret_code_t err_code;

	err_code = bsp_indication_set(BSP_INDICATE_IDLE);
	APP_ERROR_CHECK(err_code);

	switch (event)
	{
		case NRF_PWR_MGMT_EVT_PREPARE_WAKEUP:
			// Prepare wakeup buttons.
			//err_code = bsp_btn_ble_sleep_mode_prepare(); UNCOMMENTED THIS *******
			//APP_ERROR_CHECK(err_code); 									 UNCOMMENTED THIS *******
			break;

		default:
			break;
	}

	return true;
}

NRF_PWR_MGMT_HANDLER_REGISTER(shutdown_handler, APP_SHUTDOWN_HANDLER_PRIORITY);

/**
 * @brief 在广播报告中检查是否存在目标UUID.
 *
 * @details 此函数能够搜索16位, 32位和128位的服务UUID.
 *
 * @param[in]   p_target_uuid 要搜索的目标UUID.
 * @param[in]   p_adv_report  指向广播报告的指针.
 *
 * @retval      true 如果在广播报告中找到了目标UUID.
 * @retval      false 如果未找到.
 */
static bool is_uuid_present(ble_uuid_t               const * p_target_uuid,
							ble_gap_evt_adv_report_t const * p_adv_report)
{
	ret_code_t   err_code;
	ble_uuid_t   extracted_uuid;
	uint16_t     index  = 0;
	uint8_t    * p_data = (uint8_t *)p_adv_report->data;

	while (index < p_adv_report->dlen)
	{
		uint8_t field_length = p_data[index];
		uint8_t field_type   = p_data[index + 1];

		if (   (field_type == BLE_GAP_AD_TYPE_16BIT_SERVICE_UUID_MORE_AVAILABLE)
			|| (field_type == BLE_GAP_AD_TYPE_16BIT_SERVICE_UUID_COMPLETE))
		{
			for (uint32_t i = 0; i < (field_length / UUID16_SIZE); i++)
			{
				err_code = sd_ble_uuid_decode(UUID16_SIZE,
											  &p_data[i * UUID16_SIZE + index + 2],
											  &extracted_uuid);

				if (err_code == NRF_SUCCESS)
				{
					if (extracted_uuid.uuid == p_target_uuid->uuid)
					{
						return true;
					}
				}
			}
		}
		else if (   (field_type == BLE_GAP_AD_TYPE_32BIT_SERVICE_UUID_MORE_AVAILABLE)
				 || (field_type == BLE_GAP_AD_TYPE_32BIT_SERVICE_UUID_COMPLETE))
		{
			for (uint32_t i = 0; i < (field_length / UUID32_SIZE); i++)
			{
				err_code = sd_ble_uuid_decode(UUID32_SIZE,
											  &p_data[i * UUID32_SIZE + index + 2],
											  &extracted_uuid);

				if (err_code == NRF_SUCCESS)
				{
					if (   (extracted_uuid.uuid == p_target_uuid->uuid)
						&& (extracted_uuid.type == p_target_uuid->type))
					{
						return true;
					}
				}
			}
		}

		else if (   (field_type == BLE_GAP_AD_TYPE_128BIT_SERVICE_UUID_MORE_AVAILABLE)
				 || (field_type == BLE_GAP_AD_TYPE_128BIT_SERVICE_UUID_COMPLETE))
		{
			err_code = sd_ble_uuid_decode(UUID128_SIZE, &p_data[index + 2], &extracted_uuid);
			if (err_code == NRF_SUCCESS)
			{
				if (   (extracted_uuid.uuid == p_target_uuid->uuid)
					&& (extracted_uuid.type == p_target_uuid->type))
				{
					return true;
				}
			}
		}
		index += field_length + 1;
	}
	return false;
}


/**
 * @brief BLE事件处理函数.
 *
 * @param[in]   p_ble_evt   蓝牙协议栈事件.
 * @param[in]   p_context   上下文指针 (未使用).
 */
static void ble_evt_handler(ble_evt_t const * p_ble_evt, void * p_context)
{
	ret_code_t            err_code;
	ble_gap_evt_t const * p_gap_evt = &p_ble_evt->evt.gap_evt;

	switch (p_ble_evt->header.evt_id)
	{
		// 事件：收到广播报告
		case BLE_GAP_EVT_ADV_REPORT:
		{
			ble_gap_evt_adv_report_t const * p_adv_report = &p_gap_evt->params.adv_report;

			// 检查广播包中是否存在NUS服务的UUID
			if (is_uuid_present(&m_nus_uuid, p_adv_report))
			{
				// 找到了目标设备，尝试连接
				err_code = sd_ble_gap_connect(&p_adv_report->peer_addr,
											  &m_scan_params,
											  &m_connection_param,
											  APP_BLE_CONN_CFG_TAG);

				if (err_code == NRF_SUCCESS)
				{
					// connect函数会自动停止扫描
					err_code = bsp_indication_set(BSP_INDICATE_IDLE);
					APP_ERROR_CHECK(err_code);
					NRF_LOG_INFO("Connecting to target %02x%02x%02x%02x%02x%02x",
							 p_adv_report->peer_addr.addr[0],
							 p_adv_report->peer_addr.addr[1],
							 p_adv_report->peer_addr.addr[2],
							 p_adv_report->peer_addr.addr[3],
							 p_adv_report->peer_addr.addr[4],
							 p_adv_report->peer_addr.addr[5]
							 );
				}
			}
		}break; // BLE_GAP_EVT_ADV_REPORT

		// 事件：连接成功
		case BLE_GAP_EVT_CONNECTED:
			NRF_LOG_INFO("Connected to target");
			// 将连接句柄分配给NUS客户端实例
			err_code = ble_nus_c_handles_assign(&m_ble_nus_c, p_ble_evt->evt.gap_evt.conn_handle, NULL);
			APP_ERROR_CHECK(err_code);

			// 设置LED指示灯为连接状态
			err_code = bsp_indication_set(BSP_INDICATE_CONNECTED);
			APP_ERROR_CHECK(err_code);

			// 启动服务发现流程. NUS客户端将等待服务发现的结果
			err_code = ble_db_discovery_start(&m_db_disc, p_ble_evt->evt.gap_evt.conn_handle);
			APP_ERROR_CHECK(err_code);
			break;

		// 事件：超时
		case BLE_GAP_EVT_TIMEOUT:
			// 判断超时来源
			if (p_gap_evt->params.timeout.src == BLE_GAP_TIMEOUT_SRC_SCAN)
			{
				NRF_LOG_INFO("Scan timed out.");
				scan_start(); // 重新开始扫描
			}
			else if (p_gap_evt->params.timeout.src == BLE_GAP_TIMEOUT_SRC_CONN)
			{
				NRF_LOG_INFO("Connection Request timed out.");
			}
			break;

		// 事件：收到安全参数请求
		case BLE_GAP_EVT_SEC_PARAMS_REQUEST:
			// 本应用不支持配对
			err_code = sd_ble_gap_sec_params_reply(p_ble_evt->evt.gap_evt.conn_handle, BLE_GAP_SEC_STATUS_PAIRING_NOT_SUPP, NULL, NULL);
			APP_ERROR_CHECK(err_code);
			break;

		// 事件：收到连接参数更新请求
		case BLE_GAP_EVT_CONN_PARAM_UPDATE_REQUEST:
			// 接受对端设备请求的连接参数
			err_code = sd_ble_gap_conn_param_update(p_gap_evt->conn_handle,
													&p_gap_evt->params.conn_param_update_request.conn_params);
			APP_ERROR_CHECK(err_code);
			break;

#if defined(S132)
		// 事件：收到PHY更新请求 (适用于蓝牙5.0)
		case BLE_GAP_EVT_PHY_UPDATE_REQUEST:
		{
			NRF_LOG_DEBUG("PHY update request.");
			ble_gap_phys_t const phys =
			{
				.rx_phys = BLE_GAP_PHY_AUTO,
				.tx_phys = BLE_GAP_PHY_AUTO,
			};
			err_code = sd_ble_gap_phy_update(p_ble_evt->evt.gap_evt.conn_handle, &phys);
			APP_ERROR_CHECK(err_code);
		} break;
#endif

		// 事件：GATT客户端超时
		case BLE_GATTC_EVT_TIMEOUT:
			// 在GATT客户端超时事件中断开连接
			NRF_LOG_DEBUG("GATT Client Timeout.");
			err_code = sd_ble_gap_disconnect(p_ble_evt->evt.gattc_evt.conn_handle,
											 BLE_HCI_REMOTE_USER_TERMINATED_CONNECTION);
			APP_ERROR_CHECK(err_code);
			break;

		// 事件：GATT服务端超时
		case BLE_GATTS_EVT_TIMEOUT:
			// 在GATT服务端超时事件中断开连接
			NRF_LOG_DEBUG("GATT Server Timeout.");
			err_code = sd_ble_gap_disconnect(p_ble_evt->evt.gatts_evt.conn_handle,
											 BLE_HCI_REMOTE_USER_TERMINATED_CONNECTION);
			APP_ERROR_CHECK(err_code);
			break;

		default:
			// 其他事件不处理
			break;
	}
}


/**
 * @brief 初始化蓝牙协议栈.
 *
 * @details 初始化SoftDevice和BLE事件中断.
 */
static void ble_stack_init(void)
{
	ret_code_t err_code;

	// 请求使能SoftDevice
	err_code = nrf_sdh_enable_request();
	NRF_LOG_INFO("err_code is %d", err_code);
	APP_ERROR_CHECK(err_code);

	// 使用默认设置配置BLE协议栈
	// 获取应用RAM的起始地址
	uint32_t ram_start = 0;
	err_code = nrf_sdh_ble_default_cfg_set(APP_BLE_CONN_CFG_TAG, &ram_start);
	NRF_LOG_INFO("BLE init 2");
	APP_ERROR_CHECK(err_code);

	// 使能BLE协议栈
	err_code = nrf_sdh_ble_enable(&ram_start);
	NRF_LOG_INFO("BLE init 3");
	APP_ERROR_CHECK(err_code);

	// 注册一个BLE事件处理函数
	NRF_SDH_BLE_OBSERVER(m_ble_observer, APP_BLE_OBSERVER_PRIO, ble_evt_handler, NULL);
}


/**
 * @brief GATT事件处理函数.
 * @param[in] p_gatt  GATT模块实例指针.
 * @param[in] p_evt   GATT事件指针.
 */
void gatt_evt_handler(nrf_ble_gatt_t * p_gatt, nrf_ble_gatt_evt_t const * p_evt)
{
	// 检查是否是ATT MTU更新事件
	if (p_evt->evt_id == NRF_BLE_GATT_EVT_ATT_MTU_UPDATED)
	{
		NRF_LOG_INFO("ATT MTU exchange completed.");

		// MTU更新后，重新计算NUS服务单次可发送的最大数据长度
		m_ble_nus_max_data_len = p_evt->params.att_mtu_effective - OPCODE_LENGTH - HANDLE_LENGTH;
		NRF_LOG_INFO("Ble NUS max data length set to 0x%X(%d)", m_ble_nus_max_data_len, m_ble_nus_max_data_len);
	}
}


/**
 * @brief 初始化GATT库.
 */
void gatt_init(void)
{
	ret_code_t err_code;

	err_code = nrf_ble_gatt_init(&m_gatt, gatt_evt_handler);
	APP_ERROR_CHECK(err_code);

	// 设置本设备（作为Central）期望的最大ATT MTU大小
	err_code = nrf_ble_gatt_att_mtu_central_set(&m_gatt, NRF_SDH_BLE_GATT_MAX_MTU_SIZE);
	APP_ERROR_CHECK(err_code);
}


/**
 * @brief BSP (板级支持包) 事件处理函数.
 *
 * @param[in] event  由按钮按下等产生的BSP事件.
 */
void bsp_event_handler(bsp_event_t event)
{
	ret_code_t err_code;

	switch (event)
	{
		// 进入休眠模式事件
		case BSP_EVENT_SLEEP:
			nrf_pwr_mgmt_shutdown(NRF_PWR_MGMT_SHUTDOWN_GOTO_SYSOFF);
			break;

		// 断开连接事件
		case BSP_EVENT_DISCONNECT:
			err_code = sd_ble_gap_disconnect(m_ble_nus_c.conn_handle,
											 BLE_HCI_REMOTE_USER_TERMINATED_CONNECTION);
			if (err_code != NRF_ERROR_INVALID_STATE)
			{
				APP_ERROR_CHECK(err_code);
			}
			break;

		default:
			break;
	}
}

/**
 * @brief 初始化UART.
 * @details 配置UART引脚、波特率等参数，并初始化FIFO缓冲区.
 */
static void uart_initt(void)
{
	ret_code_t err_code;

	app_uart_comm_params_t const comm_params =
	{
		.rx_pin_no    = RX_PIN_NUMBER,
		.tx_pin_no    = TX_PIN_NUMBER,
		.rts_pin_no   = RTS_PIN_NUMBER,
		.cts_pin_no   = CTS_PIN_NUMBER,
		.flow_control = APP_UART_FLOW_CONTROL_DISABLED,
		.use_parity   = false,
		.baud_rate    = UART_BAUDRATE_BAUDRATE_Baud1M
	};

	APP_UART_FIFO_INIT(&comm_params,
					   UART_RX_BUF_SIZE,
					   UART_TX_BUF_SIZE,
					   uart_event_handle,
					   APP_IRQ_PRIORITY_LOWEST,
					   err_code);

	APP_ERROR_CHECK(err_code);
}

/**
 * @brief 初始化NUS客户端.
 * @details 注册NUS客户端事件处理函数.
 */
static void nus_c_init(void)
{
	ret_code_t       err_code;
	ble_nus_c_init_t init;

	init.evt_handler = ble_nus_c_evt_handler;

	err_code = ble_nus_c_init(&m_ble_nus_c, &init);
	APP_ERROR_CHECK(err_code);
}


/**
 * @brief 初始化按钮和LEDs.
 * @details (函数内容已被注释掉，当前未使用)
 */
static void buttons_leds_init(void)
{
	ret_code_t err_code;
	bsp_event_t startup_event;

	err_code = bsp_init(BSP_INIT_LED, bsp_event_handler);
	APP_ERROR_CHECK(err_code);

	//err_code = bsp_btn_ble_init(NULL, &startup_event);    COMMENTED THIS OUT ******
	//APP_ERROR_CHECK(err_code);														COMMENTED THIS OUT ******
}


/**
 * @brief 初始化应用定时器模块.
 * @details 这是管理所有应用层软定时器的基础模块.
 */
static void timer_init(void)
{
	ret_code_t err_code = app_timer_init();
	APP_ERROR_CHECK(err_code);
}


/**
 * @brief 初始化日志模块.
 * @details 使能RTT作为日志后端，允许通过调试探针查看日志输出.
 */
static void log_init(void)
{
	ret_code_t err_code = NRF_LOG_INIT(NULL);
	APP_ERROR_CHECK(err_code);

	NRF_LOG_DEFAULT_BACKENDS_INIT();
}


/**
 * @brief 初始化电源管理模块.
 * @details 使能自动进入低功耗模式的功能.
 */
static void power_init(void)
{
	ret_code_t err_code = nrf_pwr_mgmt_init();
	APP_ERROR_CHECK(err_code);
}


/**
 * @brief 初始化数据库发现模块.
 * @details 注册服务发现事件的回调函数.
 */
static void db_discovery_init(void)
{
	ret_code_t err_code = ble_db_discovery_init(db_disc_handler);
	APP_ERROR_CHECK(err_code);
}

/**************** SAADC PRIVATE FUNCTIONS ***************/
/**
 * @brief 定时器事件处理函数.
 * @details 该定时器(m_timer)通过PPI直接触发SAADC，因此CPU无需在此处理函数中执行操作。
 *          函数体为空是正常现象。
 * @param event_type 定时器事件类型.
 * @param p_context  上下文指针.
 */
void timer_handler(nrf_timer_event_t event_type, void * p_context)
{
}


/**
 * @brief 初始化SAADC采样事件链 (Timer -> PPI -> SAADC).
 */
void saadc_sampling_event_init(void)
{
	ret_code_t err_code;

	// 1. 初始化PPI模块
	err_code = nrf_drv_ppi_init();
	APP_ERROR_CHECK(err_code);

	// 2. 初始化硬件定时器 (m_timer)
	nrf_drv_timer_config_t timer_cfg = NRF_DRV_TIMER_DEFAULT_CONFIG;
	timer_cfg.bit_width = NRF_TIMER_BIT_WIDTH_32;
	err_code = nrf_drv_timer_init(&m_timer, &timer_cfg, timer_handler);
	APP_ERROR_CHECK(err_code);
	
	/*nrf_drv_timer_config_t timer_cfg2 = NRF_DRV_TIMER_DEFAULT_CONFIG;
	timer_cfg2.bit_width = NRF_TIMER_BIT_WIDTH_32;
	err_code = nrf_drv_timer_init(&p_timer, &timer_cfg2, timer_handler);
	APP_ERROR_CHECK(err_code);*/

	// 3. 设置定时器在每个ADC_TRIGGER_INTERVAL_MS后产生一个比较事件
	uint32_t ticks = nrf_drv_timer_ms_to_ticks(&m_timer, ADC_TRIGGER_INTERVAL_MS);
	nrf_drv_timer_extended_compare(&m_timer,
								   NRF_TIMER_CC_CHANNEL0,
								   ticks,
								   NRF_TIMER_SHORT_COMPARE0_CLEAR_MASK, // 事件发生后自动清零计数器
								   false);
	nrf_drv_timer_enable(&m_timer);
	
	

	// 4. 获取定时器比较事件的地址和SAADC采样任务的地址
	uint32_t timer_compare_event_addr = nrf_drv_timer_compare_event_address_get(&m_timer,
																				NRF_TIMER_CC_CHANNEL0);
	uint32_t saadc_sample_task_addr   = nrf_drv_saadc_sample_task_get();

	// 5. 分配一个PPI通道，并将上述事件和任务连接起来
	// 这样，每次定时器事件发生时，会不通过CPU直接触发SAADC采样
	err_code = nrf_drv_ppi_channel_alloc(&m_ppi_channel);
	APP_ERROR_CHECK(err_code);

	err_code = nrf_drv_ppi_channel_assign(m_ppi_channel,
										  timer_compare_event_addr,
										  saadc_sample_task_addr);
	APP_ERROR_CHECK(err_code);
}

/**
 * @brief SAADC事件回调函数. 这是数据处理的核心.
 * @details 当SAADC完成一次缓冲区转换后（即采集了SAMPLES_IN_BUFFER个样本），此函数被调用.
 * @param p_event SAADC事件指针.
 */
void saadc_callback(nrf_drv_saadc_evt_t const * p_event)
{
	// 确认是“转换完成”事件
	if (p_event->type == NRF_DRV_SAADC_EVT_DONE)
	{

		//nrf_drv_timer_enable(&p_timer);
		char stringResistance[SER_STR_SIZE];
		strncpy(stringResistance, "", sizeof(stringResistance));
		
		ret_code_t err_code;

		// 1. 让SAADC硬件准备好下一次转换，使用另一个缓冲区
		err_code = nrf_drv_saadc_buffer_convert(p_event->data.done.p_buffer, SAMPLES_IN_BUFFER);
		APP_ERROR_CHECK(err_code);

		uint32_t muxChannel = 0;
		// 2. 遍历刚刚填充好的缓冲区中的数据 (包含4个物理通道的读数)
		for (uint32_t i = 0; i < SAMPLES_IN_BUFFER; i++)
		{ 
			// 将ADC读数添加到累加缓冲区
			uint32_t adcReading = 0;
			float sensorResistance = 0.0, adcReadingFloat = 0.0;
			// 计算当前读数对应的逻辑传感器通道 (0-31)
			muxChannel = NUM_ADC_CHANS * muxSweepCount + i;
			
			// 确保ADC读数有效
			if (p_event->data.done.p_buffer[i] > 0)
			{
				adcReading = p_event->data.done.p_buffer[i];
				// 将12位ADC原始值转换为电压
				adcReadingFloat = ConvertAdcReadingToVoltage(adcReading);
				// 将电压值根据电路模型转换为电阻值
				sensorResistance = ConvertVoltageToResistance(adcReadingFloat);
				// if (sensorResistance > 1000){
				// 	printf("spike");
				// }
			}
			// 将当前电阻值累加到总缓冲区，用于后续求平均
			sensResBuf[muxChannel] += sensorResistance;
		}
		// 3. 切换到多路复用器的下一组通道
		muxSweepCount = (muxSweepCount < MUX_NUM_CHANNNELS - 1) ? (muxSweepCount + 1) : 0;
		ConfigureMuxGpio(muxSweepCount);

		/*capture*/
		//uint32_t sensorResistanceCalculationTime = nrf_drv_timer_capture(&p_timer, NRF_TIMER_CC_CHANNEL0);
		//nrf_drv_timer_disable(&p_timer);
		//float timeusec = time * 0.0625;
		
		// 4. 检查是否完成了一次完整的扫描 (32个逻辑通道)
		if (muxChannel == MUX_LAST_CHANNEL)
		{	
			avgCount++; // 增加平均计数
			// 5. 检查是否完成了足够次数的扫描以进行平均
			if (avgCount == AVG_NUM_SAMPLES)
			{ 
				// 暂时禁用ADC采样定时器，以防止在数据传输期间发生新的采样中断
				nrf_drv_timer_disable(&m_timer);
				nrf_gpio_pin_clear(PIN_MUX_EN); // 禁用MUX，可能为了省电
				
				char stringResistance[SER_STR_SIZE];
				strncpy(stringResistance, "", sizeof(stringResistance));
				
				//nrf_drv_timer_enable(&p_timer);
				
				// 6. 计算平均值并格式化为字符串
				for (uint32_t i = 0; i < NUM_ADC_CHANS * MUX_NUM_CHANNNELS; i++)
				{	
					char strTemp[25];
					strncpy(strTemp, "", sizeof(strTemp));
					
					float avgSensRes = 0.0;
					// 计算平均电阻值
					avgSensRes = (float)(sensResBuf[i] / AVG_NUM_SAMPLES);

					// 格式化为 "xxx.x," 或 "xxx.x" (最后一个数据)
					if (i < MUX_LAST_CHANNEL)
						sprintf(strTemp, "%.1f,", avgSensRes);
					else
						sprintf(strTemp, "%.1f", avgSensRes);
						
					// 拼接字符串
					strncat(stringResistance + strlen(stringResistance), strTemp, strlen(strTemp));
					strncpy(strTemp, "", sizeof(strTemp));
				}
				
				// uint32_t floatToStringTime = nrf_drv_timer_capture(&p_timer, NRF_TIMER_CC_CHANNEL0);
				// nrf_drv_timer_disable(&p_timer);
				
				
				// 7. 将长字符串打包成多个小数据包进行传输
				uint32_t numPackets = (strlen(stringResistance) / MAX_MSG_PAYLOAD_SIZE_BYTES) + 1;
				for (int currPacketIndex = 1; currPacketIndex <= numPackets; currPacketIndex++)
				{

					//nrf_drv_timer_enable(&p_timer);
					char strTemp[35]; // 临时包缓冲区
					strncpy(strTemp, "", sizeof(strTemp));
					
					uint16_t numBytesToSend = MAX_MSG_PAYLOAD_SIZE_BYTES;

					// 根据包的类型（第一个、中间、最后一个）添加2字节的头部
					if (currPacketIndex == 1)
						sprintf(strTemp,"?%c",(char)numPackets); // 第一个包: '?' + 总包数
					else if (currPacketIndex < numPackets)
						sprintf(strTemp,":%c", (char)currPacketIndex); // 中间包: ':' + 包序号
					else
					{
						sprintf(strTemp,"!%c", (char)currPacketIndex); // 最后一个包: '!' + 包序号
						// 计算最后一个包的有效载荷长度
						numBytesToSend = strlen(stringResistance) % MAX_MSG_PAYLOAD_SIZE_BYTES;
					}
					// 将数据块从长字符串复制到临时包缓冲区
					strncpy(strTemp+2, 
							stringResistance + MAX_MSG_PAYLOAD_SIZE_BYTES*(currPacketIndex - 1),
							numBytesToSend);
					
					
					// uint32_t creating1Packet = nrf_drv_timer_capture(&p_timer, NRF_TIMER_CC_CHANNEL0);
					// nrf_drv_timer_disable(&p_timer);
					//float timeusec = time * 0.0625;

					
					uint32_t numTimesSkipped = 0;
					//nrf_drv_timer_enable(&p_timer);
					// 8. 通过BLE NUS发送数据包
					do{
						err_code = ble_nus_c_string_send(&m_ble_nus_c, 
										 (strTemp), 
										 (uint16_t)numBytesToSend+2); // 长度 = 载荷 + 2字节头部
					}while(err_code == NRF_ERROR_RESOURCES); // 如果资源繁忙则重试

					// 9. 将同样的数据包通过物理UART发送，用于调试
					for (uint16_t b = 0; b < (uint16_t)numBytesToSend+2; b++)
					{
						while (app_uart_put((uint8_t)strTemp[b]) == NRF_ERROR_BUSY) {}
					}

					strncpy(strTemp, "", sizeof(strTemp));
					// uint32_t sending1Packet = nrf_drv_timer_capture(&p_timer, NRF_TIMER_CC_CHANNEL0);
					// nrf_drv_timer_disable(&p_timer);
					
				}
				/* 在UART上发送一个换行符，以便Python的readline()可以识别帧的结束 */
				while (app_uart_put('\n') == NRF_ERROR_BUSY) {}

				// 10. 复位计数器和缓冲区，为下一轮平均采样做准备
				avgCount = 0;
				memset(sensResBuf, 0, sizeof(sensResBuf));
				memset(stringResistance, 0, sizeof(stringResistance));
				
				muxSweepCount = 0;
				ConfigureMuxGpio(muxSweepCount);
				
				// 重新使能ADC采样定时器
				nrf_drv_timer_enable(&m_timer);
				
			}
		}
	}
}

/**
 * @brief 初始化SAADC外设.
 */
void saadc_init(void)
{
	ret_code_t err_code;
	// 配置ADC基本参数：12位分辨率，禁用过采样，低中断优先级
	nrf_drv_saadc_config_t adcConfig  = { .resolution = SAADC_RESOLUTION_VAL_12bit,
										  .oversample = NRF_SAADC_OVERSAMPLE_DISABLED,
										  .interrupt_priority = 7,
										  .low_power_mode = 0
										};
	err_code = nrf_drv_saadc_init(&adcConfig, saadc_callback);
	APP_ERROR_CHECK(err_code);

	// 初始化4个SAADC物理通道 (AIN4, AIN5, AIN6, AIN7)
	nrf_saadc_input_t saadcInputChan = NRF_SAADC_INPUT_AIN4;
	for (int i = 0; i < NUM_ADC_CHANS; i++)
	{
		nrf_saadc_channel_config_t channel_config =  NRF_DRV_SAADC_DEFAULT_CHANNEL_CONFIG_SE(saadcInputChan);
		err_code = nrf_drv_saadc_channel_init(saadcInputChan - 1, &channel_config);
		APP_ERROR_CHECK(err_code);

		saadcInputChan++;
	}

	// 设置SAADC的双缓冲区，以便进行连续采样
	err_code = nrf_drv_saadc_buffer_convert(m_buffer_pool[0], SAMPLES_IN_BUFFER);
	APP_ERROR_CHECK(err_code);

	err_code = nrf_drv_saadc_buffer_convert(m_buffer_pool[1], SAMPLES_IN_BUFFER);
	APP_ERROR_CHECK(err_code);

}

/**
 * @brief 初始化用于控制多路复用器的GPIO引脚.
 */
void SetupGPIO(void)
{
	// 将所有MUX控制引脚配置为输出
	nrf_gpio_cfg_output(PIN_MUX_A);
	nrf_gpio_cfg_output(PIN_MUX_B);
	nrf_gpio_cfg_output(PIN_MUX_C);
	nrf_gpio_cfg_output(PIN_MUX_EN);

	// 初始状态下将所有引脚拉低
	nrf_gpio_pin_clear(PIN_MUX_A);
	nrf_gpio_pin_clear(PIN_MUX_B);
	nrf_gpio_pin_clear(PIN_MUX_C);
	nrf_gpio_pin_clear(PIN_MUX_EN);
}

/**
 * @brief 将ADC原始读数转换为电压值.
 * @param[in] adcReading 12位的ADC原始读数.
 * @return float 计算出的电压值 (V).
 */
static float ConvertAdcReadingToVoltage (uint32_t adcReading)
{
	return (float)(adcReading * NUM_MILLIVOLT_PER_LSB);
}

/**
 * @brief 将电压值转换为传感器电阻值.
 * @param[in] adcChanVoltage 从传感器前端电路测量到的电压值.
 * @return float 计算出的电阻值 (Ohm).
 */
static float ConvertVoltageToResistance (float adcChanVoltage)
{
	return (float)((R_BIAS * adcChanVoltage / GAIN) / (V_BIAS - adcChanVoltage / GAIN));			
}

/**
 * @brief 根据当前的扫描次数配置外部多路复用器的GPIO选择引脚.
 * @param[in] muxSweepCount 当前的MUX扫描计数值 (0-7).
 */
static void ConfigureMuxGpio(uint32_t muxSweepCount)
{
	// 根据muxSweepCount (0-7) 的值，设置MUX的A,B,C三个选择引脚的电平
	// 从而选择8个输入通道之一
	switch(muxSweepCount)
	{
		case 0 : // 000
			
			nrf_gpio_pin_clear(PIN_MUX_EN);
			nrf_gpio_pin_clear(PIN_MUX_A);
			nrf_gpio_pin_clear(PIN_MUX_B);
			nrf_gpio_pin_clear(PIN_MUX_C);
			nrf_gpio_pin_set(PIN_MUX_EN); // 拉高使能引脚，使设置生效
			break;
		case 1 : // 001
			nrf_gpio_pin_clear(PIN_MUX_EN);
			nrf_gpio_pin_set(PIN_MUX_A);
			nrf_gpio_pin_clear(PIN_MUX_B);
			nrf_gpio_pin_clear(PIN_MUX_C);
			nrf_gpio_pin_set(PIN_MUX_EN);
			break;
		case 2 : // 010
			nrf_gpio_pin_clear(PIN_MUX_EN);
			nrf_gpio_pin_clear(PIN_MUX_A);
			nrf_gpio_pin_set(PIN_MUX_B);
			nrf_gpio_pin_clear(PIN_MUX_C);
			nrf_gpio_pin_set(PIN_MUX_EN);
			break;
		case 3 : // 011
			nrf_gpio_pin_clear(PIN_MUX_EN);
			nrf_gpio_pin_set(PIN_MUX_A);
			nrf_gpio_pin_set(PIN_MUX_B);
			nrf_gpio_pin_clear(PIN_MUX_C);
			nrf_gpio_pin_set(PIN_MUX_EN);
			break;
		case 4 : // 100
			nrf_gpio_pin_clear(PIN_MUX_EN);
			nrf_gpio_pin_clear(PIN_MUX_A);
			nrf_gpio_pin_clear(PIN_MUX_B);
			nrf_gpio_pin_set(PIN_MUX_C);
			nrf_gpio_pin_set(PIN_MUX_EN);
			break;
		case 5 : // 101
			nrf_gpio_pin_clear(PIN_MUX_EN);
			nrf_gpio_pin_set(PIN_MUX_A);
			nrf_gpio_pin_clear(PIN_MUX_B);
			nrf_gpio_pin_set(PIN_MUX_C);
			nrf_gpio_pin_set(PIN_MUX_EN);
			break;
		case 6 : // 110
			nrf_gpio_pin_clear(PIN_MUX_EN);
			nrf_gpio_pin_clear(PIN_MUX_A);
			nrf_gpio_pin_set(PIN_MUX_B);
			nrf_gpio_pin_set(PIN_MUX_C);
			nrf_gpio_pin_set(PIN_MUX_EN);
			break;
		case 7 : // 111
			nrf_gpio_pin_clear(PIN_MUX_EN);
			nrf_gpio_pin_set(PIN_MUX_A);
			nrf_gpio_pin_set(PIN_MUX_B);
			nrf_gpio_pin_set(PIN_MUX_C);
			nrf_gpio_pin_set(PIN_MUX_EN);
			break;
		default :
			nrf_gpio_pin_clear(PIN_MUX_EN);
			nrf_gpio_pin_clear(PIN_MUX_A);
			nrf_gpio_pin_clear(PIN_MUX_B);
			nrf_gpio_pin_clear(PIN_MUX_C);
			nrf_gpio_pin_set(PIN_MUX_EN);
			break;
	}
}

/**
 * @brief 主函数.
 * @return int 应该永不返回.
 */
int main(void)
{
	// 1. 初始化基础模块
	log_init();
	uint32_t err_code = nrf_drv_power_init(NULL);
	APP_ERROR_CHECK(err_code);
	power_init();
	timer_init();
	
	//buttons_leds_init(); // (未使用)
	//LEDS_CONFIGURE(LEDS_MASK);
	
	// 2. 初始化硬件相关模块
	SetupGPIO();         // 初始化MUX控制引脚
	ConfigureMuxGpio(0); // 将MUX设置到第一个通道
	
	// 3. 初始化通信和应用模块
	db_discovery_init();
	uart_initt();
	ble_stack_init();
	gatt_init();
	nus_c_init();
	
	// 4. 初始化数据采集模块
	saadc_init();
	saadc_sampling_event_init(); // 设置 Timer->PPI->SAADC 链路

	// 5. 启动主逻辑 - 开始扫描BLE设备
	NRF_LOG_INFO("BLE UART central example started.");
	scan_start();
	
	//printf("\r\nUART Start!\r\n");
		
	// 6. 进入主循环
	for (;;)
	{
		// 让CPU在没有事件处理时进入低功耗睡眠模式
		nrf_pwr_mgmt_run();
		//power_manage();
	}
}
