// 这个程序是一个基于Nordic nRF52系列芯片的BLE中央设备固件，用于无线采集多通道传感器数据。
// 程序通过SAADC（模数转换器）采集模拟传感器信号，通过GPIO控制多路复用器切换通道，
// 计算传感器电阻值，并通过BLE Nordic UART Service (NUS) 将数据无线传输到外围设备。
// 主要功能包括：BLE连接管理、ADC数据采集与处理、传感器电阻计算、数据分包传输。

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

/**************** BLE 定义 ***************/
#define APP_BLE_CONN_CFG_TAG    1                                       /**< 一个标签，引用我们设置的BLE协议栈配置。默认标签是 @ref BLE_CONN_CFG_TAG_DEFAULT。 */
#define APP_BLE_OBSERVER_PRIO   1                                       /**< 应用程序的BLE观察者优先级。你不需要修改这个值。 */

#define UART_TX_BUF_SIZE        256                                     /**< UART发送缓冲区大小。 */
#define UART_RX_BUF_SIZE        256                                     /**< UART接收缓冲区大小。 */

#define NUS_SERVICE_UUID_TYPE   BLE_UUID_TYPE_VENDOR_BEGIN              /**< Nordic UART服务（厂商特定）的UUID类型。 */

#define SCAN_INTERVAL           0x00A0                                  /**< 扫描间隔，以0.625毫秒为单位。 */
#define SCAN_WINDOW             0x0050                                  /**< 扫描窗口，以0.625毫秒为单位。 */
#define SCAN_TIMEOUT            0x0000                                  /**< 扫描超时。0x0000禁用超时。 */

#define MIN_CONNECTION_INTERVAL MSEC_TO_UNITS(20, UNIT_1_25_MS)         /**< 最小连接间隔，以毫秒为单位。 */
#define MAX_CONNECTION_INTERVAL MSEC_TO_UNITS(75, UNIT_1_25_MS)         /**< 最大连接间隔，以毫秒为单位。 */
#define SLAVE_LATENCY           0                                       /**< 从设备延迟，以连接事件计数为单位。 */
#define SUPERVISION_TIMEOUT     MSEC_TO_UNITS(4000, UNIT_10_MS)         /**< 监督超时，以10毫秒为单位。 */

#define UUID16_SIZE             2                                       /**< 16位UUID大小 */
#define UUID32_SIZE             4                                       /**< 32位UUID大小 */
#define UUID128_SIZE            16                                      /**< 128位UUID大小 */

#define ECHOBACK_BLE_UART_DATA  0                                       /**< 将通过Nordic UART服务接收到的UART数据回显给发送者。 */

/**************** SAADC 定义 ***************/
#define NUM_MILLIVOLT_PER_LSB (3.6 / 4096)                              /**< ADC每LSB对应的毫伏数 */
#define R_BIAS 								1355                          /**< 偏置电阻值（欧姆） */
#define V_BIAS 								1.25                          /**< 偏置电压（伏特） */
#define GAIN 									8.925                         /**< 增益因子 */

#define NUM_ADC_CHANS 				3                                   /**< ADC通道数量 */
#define SAMPLES_IN_BUFFER NUM_ADC_CHANS                               /**< 缓冲区中样本数量 */
#define MUX_NUM_CHANNNELS 		8                                   /**< 多路复用器通道数量 */
#define MUX_LAST_CHANNEL (SAMPLES_IN_BUFFER * MUX_NUM_CHANNNELS - 1) /**< 最后一个多路复用通道 */
#define PIN_MUX_A 						11                              /**< 多路复用器A控制引脚 */
#define PIN_MUX_B 						12                              /**< 多路复用器B控制引脚 */
#define PIN_MUX_C 						13                              /**< 多路复用器C控制引脚 */
#define PIN_MUX_EN 						14                              /**< 多路复用器使能引脚 */

#define AVG_NUM_SAMPLES			 		(3)                             /**< 平均采样次数 */
#define MAX_MSG_SIZE_BYTES     			(20)                            /**< 最大消息大小（字节） */
#define MAX_MSG_PAYLOAD_SIZE_BYTES      (MAX_MSG_SIZE_BYTES - 2)        /**< 最大有效载荷大小（字节） */
#define NUM_BYTES_TO_SEND		 	 	(7)                             /**< 要发送的字节数 */
#define SER_STR_SIZE					(200)                           /**< 串口字符串缓冲区大小 */

/**************** BLE 私有变量 ***************/
BLE_NUS_C_DEF(m_ble_nus_c);                                             /**< BLE NUS服务客户端实例。 */
NRF_BLE_GATT_DEF(m_gatt);                                               /**< GATT模块实例。 */
BLE_DB_DISCOVERY_DEF(m_db_disc);                                        /**< 数据库发现模块实例。 */

static uint16_t m_ble_nus_max_data_len = BLE_GATT_ATT_MTU_DEFAULT - OPCODE_LENGTH - HANDLE_LENGTH; /**< 通过Nordic UART服务模块传输到对端的最大数据长度（字节）。 */
//const uint8_t leds_list[LEDS_NUMBER] = LEDS_LIST;

/**************** SAADC 私有变量 ***************/
static float ConvertAdcReadingToVoltage (uint32_t adcReading);         /**< 将ADC读数转换为电压 */
static float ConvertVoltageToResistance (float adcChanVoltage);        /**< 将电压转换为电阻 */
static void ConfigureMuxGpio(uint32_t muxSweepCount);                  /**< 配置多路复用器GPIO */

volatile uint8_t state = 1;                                             /**< 状态变量 */
static const nrf_drv_timer_t m_timer = NRF_DRV_TIMER_INSTANCE(3);      /**< 定时器实例 */
static nrf_saadc_value_t     m_buffer_pool[2][SAMPLES_IN_BUFFER];      /**< SAADC双缓冲区 */
static nrf_ppi_channel_t     m_ppi_channel;                            /**< PPI通道 */
static uint32_t              muxSweepCount = 0;                        /**< 多路复用器扫描计数 */
static uint32_t				 avgCount = 0;                          /**< 平均计数 */
uint32_t sensResBuf[NUM_ADC_CHANS * MUX_NUM_CHANNNELS] = {0};          /**< 传感器电阻缓冲区 */


void saadc_sampling_event_enable(void)                                  /**< 启用SAADC采样事件 */
{
	ret_code_t err_code = nrf_drv_ppi_channel_enable(m_ppi_channel);

	APP_ERROR_CHECK(err_code);
}

/**@brief 连接参数请求。 */
static ble_gap_conn_params_t const m_connection_param =
{
	(uint16_t)MIN_CONNECTION_INTERVAL,  // 最小连接间隔
	(uint16_t)MAX_CONNECTION_INTERVAL,  // 最大连接间隔
	(uint16_t)SLAVE_LATENCY,            // 从设备延迟
	(uint16_t)SUPERVISION_TIMEOUT       // 监督超时
};

/** @brief 扫描时使用的参数。 */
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

/**@brief NUS UUID。 */
static ble_uuid_t const m_nus_uuid =
{
	.uuid = BLE_UUID_NUS_SERVICE,
	.type = NUS_SERVICE_UUID_TYPE
};


/**@brief SoftDevice中的断言函数。
 *
 * @details 当SoftDevice发生断言时会调用此函数。
 *
 * @warning 此处理程序仅为示例，不适用于最终产品。你需要分析产品在Assert情况下的反应。
 * @warning SoftDevice断言后，系统只能通过复位恢复。
 *
 * @param[in] line_num     失败ASSERT调用的行号。
 * @param[in] p_file_name  失败ASSERT调用的文件名。
 */
void assert_nrf_callback(uint16_t line_num, const uint8_t * p_file_name)
{
	app_error_handler(0xDEADBEEF, line_num, p_file_name);
}


/**@brief 开始扫描函数。 */
static void scan_start(void)
{
	ret_code_t ret;

	ret = sd_ble_gap_scan_start(&m_scan_params);
	APP_ERROR_CHECK(ret);

	ret = bsp_indication_set(BSP_INDICATE_SCANNING);
	APP_ERROR_CHECK(ret);
}


/**@brief 处理数据库发现事件。
 *
 * @details 此函数是数据库发现模块的事件回调函数。
 *          根据发现的UUID，此函数应将事件转发到相应的服务。
 *
 * @param[in] p_event  指向数据库发现事件的指针。
 */
static void db_disc_handler(ble_db_discovery_evt_t * p_evt)
{
	ble_nus_c_on_db_disc_evt(&m_ble_nus_c, p_evt);
}


/**@brief 处理通过Nordic UART服务接收到的字符。
 *
 * @details 此函数接收长度为data_len的字符列表，并在UART上打印字符。
 *          如果设置了@ref ECHOBACK_BLE_UART_DATA，则数据会发送回发送者。
 */
static void ble_nus_chars_received_uart_print(uint8_t * p_data, uint16_t data_len)
{
	ret_code_t ret_val;

	NRF_LOG_DEBUG("接收到数据。");
	NRF_LOG_HEXDUMP_DEBUG(p_data, data_len);

	for (uint32_t i = 0; i < data_len; i++)
	{
		do
		{
			ret_val = app_uart_put(p_data[i]);
			if ((ret_val != NRF_SUCCESS) && (ret_val != NRF_ERROR_BUSY))
			{
				NRF_LOG_ERROR("app_uart_put 失败，索引 0x%04x。", i);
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
		// 将数据发送回外围设备。
		do
		{
			ret_val = ble_nus_c_string_send(&m_ble_nus_c, p_data, data_len);
			if ((ret_val != NRF_SUCCESS) && (ret_val != NRF_ERROR_BUSY))
			{
				NRF_LOG_ERROR("发送NUS消息失败。错误 0x%x。 ", ret_val);
				APP_ERROR_CHECK(ret_val);
			}
		} while (ret_val == NRF_ERROR_BUSY);
	}
}


/**@brief   处理app_uart事件。
 *
 * @details 此函数从app_uart模块接收单个字符并将其追加到字符串。
 *          当接收到的最后一个字符是'换行'\n'（十六进制0x0A）或字符串达到最大数据长度时，
 *          该字符串将通过BLE发送。
 */
void uart_event_handle(app_uart_evt_t * p_event)
{
	static uint8_t data_array[BLE_NUS_MAX_DATA_LEN];
	static uint16_t index = 0;
	uint32_t ret_val;

	switch (p_event->evt_type)
	{
		/**@snippet [处理来自UART的数据] */
		case APP_UART_DATA_READY:
			UNUSED_VARIABLE(app_uart_get(&data_array[index]));
			index++;

			if ((data_array[index - 1] == '\n') || (index >= (m_ble_nus_max_data_len)))
			{
				NRF_LOG_DEBUG("准备通过BLE NUS发送数据");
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

		/**@snippet [处理来自UART的数据] */
		case APP_UART_COMMUNICATION_ERROR:
			NRF_LOG_ERROR("处理UART时发生通信错误。");
			APP_ERROR_HANDLER(p_event->data.error_communication);
			break;

		case APP_UART_FIFO_ERROR:
			NRF_LOG_ERROR("UART使用的FIFO模块发生错误。");
			APP_ERROR_HANDLER(p_event->data.error_code);
			break;

		default:
			break;
	}
}


/**@brief NUS客户端事件回调。
 *
 * @details 此函数用于通知应用程序NUS客户端事件。
 *
 * @param[in]   p_ble_nus_c   NUS客户端句柄。此标识NUS客户端
 * @param[in]   p_ble_nus_evt 指向NUS客户端事件的指针。
 */

/**@snippet [处理来自ble_nus_c模块的事件] */
static void ble_nus_c_evt_handler(ble_nus_c_t * p_ble_nus_c, ble_nus_c_evt_t const * p_ble_nus_evt)
{
	ret_code_t err_code;

	switch (p_ble_nus_evt->evt_type)
	{
		case BLE_NUS_C_EVT_DISCOVERY_COMPLETE:
			NRF_LOG_INFO("发现完成。");
			err_code = ble_nus_c_handles_assign(p_ble_nus_c, p_ble_nus_evt->conn_handle, &p_ble_nus_evt->handles);
			APP_ERROR_CHECK(err_code);

			err_code = ble_nus_c_tx_notif_enable(p_ble_nus_c);
			APP_ERROR_CHECK(err_code);
			NRF_LOG_INFO("已连接到具有Nordic UART服务的设备。");
		
			// 此时外围设备连接应该已经完全建立，可以最终启动ADC
			saadc_sampling_event_enable();
		  printf("\r\n连接建立！ADC已启动。\r\n");
			break;

		case BLE_NUS_C_EVT_NUS_TX_EVT:
			ble_nus_chars_received_uart_print(p_ble_nus_evt->p_data, p_ble_nus_evt->data_len);
			break;

		case BLE_NUS_C_EVT_DISCONNECTED:
			NRF_LOG_INFO("已断开连接。");
			scan_start();
			break;
	}
}
/**@snippet [处理来自ble_nus_c模块的事件] */


/**
 * @brief 关机事件函数。
 *
 * @param[in]   event       关机类型。
 */
static bool shutdown_handler(nrf_pwr_mgmt_evt_t event)
{
	ret_code_t err_code;

	err_code = bsp_indication_set(BSP_INDICATE_IDLE);
	APP_ERROR_CHECK(err_code);

	switch (event)
	{
		case NRF_PWR_MGMT_EVT_PREPARE_WAKEUP:
			// 准备唤醒按钮。
			//err_code = bsp_btn_ble_sleep_mode_prepare(); UNCOMMENTED THIS *******
			//APP_ERROR_CHECK(err_code); 									 UNCOMMENTED THIS *******
			break;

		default:
			break;
	}

	return true;
}

NRF_PWR_MGMT_HANDLER_REGISTER(shutdown_handler, APP_SHUTDOWN_HANDLER_PRIORITY);

/**@brief 读取广告报告并检查服务列表中是否存在UUID。
 *
 * @details 该函数能够搜索16位、32位和128位服务UUID。
 *          要查看广告数据包的格式，请参见
 *          https://www.bluetooth.org/Technical/AssignedNumbers/generic_access_profile.htm
 *
 * @param[in]   p_target_uuid 要搜索的UUID。
 * @param[in]   p_adv_report  指向广告报告的指针。
 *
 * @retval      如果UUID存在于广告报告中则返回true。否则返回false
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


/**@brief 处理BLE事件。
 *
 * @param[in]   p_ble_evt   蓝牙协议栈事件。
 * @param[in]   p_context   未使用。
 */
static void ble_evt_handler(ble_evt_t const * p_ble_evt, void * p_context)
{
	ret_code_t            err_code;
	ble_gap_evt_t const * p_gap_evt = &p_ble_evt->evt.gap_evt;

	switch (p_ble_evt->header.evt_id)
	{
		case BLE_GAP_EVT_ADV_REPORT:
		{
			ble_gap_evt_adv_report_t const * p_adv_report = &p_gap_evt->params.adv_report;

			if (is_uuid_present(&m_nus_uuid, p_adv_report))
			{

				err_code = sd_ble_gap_connect(&p_adv_report->peer_addr,
											  &m_scan_params,
											  &m_connection_param,
											  APP_BLE_CONN_CFG_TAG);

				if (err_code == NRF_SUCCESS)
				{
					// 连接会自动停止扫描
					err_code = bsp_indication_set(BSP_INDICATE_IDLE);
					APP_ERROR_CHECK(err_code);
					NRF_LOG_INFO("正在连接到目标 %02x%02x%02x%02x%02x%02x",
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

		case BLE_GAP_EVT_CONNECTED:
			NRF_LOG_INFO("已连接到目标");
			err_code = ble_nus_c_handles_assign(&m_ble_nus_c, p_ble_evt->evt.gap_evt.conn_handle, NULL);
			APP_ERROR_CHECK(err_code);

			err_code = bsp_indication_set(BSP_INDICATE_CONNECTED);
			APP_ERROR_CHECK(err_code);

			// 开始服务发现。NUS客户端等待发现结果
			err_code = ble_db_discovery_start(&m_db_disc, p_ble_evt->evt.gap_evt.conn_handle);
			APP_ERROR_CHECK(err_code);
			break;

		case BLE_GAP_EVT_TIMEOUT:
			if (p_gap_evt->params.timeout.src == BLE_GAP_TIMEOUT_SRC_SCAN)
			{
				NRF_LOG_INFO("扫描超时。");
				scan_start();
			}
			else if (p_gap_evt->params.timeout.src == BLE_GAP_TIMEOUT_SRC_CONN)
			{
				NRF_LOG_INFO("连接请求超时。");
			}
			break;

		case BLE_GAP_EVT_SEC_PARAMS_REQUEST:
			// 不支持配对
			err_code = sd_ble_gap_sec_params_reply(p_ble_evt->evt.gap_evt.conn_handle, BLE_GAP_SEC_STATUS_PAIRING_NOT_SUPP, NULL, NULL);
			APP_ERROR_CHECK(err_code);
			break;

		case BLE_GAP_EVT_CONN_PARAM_UPDATE_REQUEST:
			// 接受对端请求的参数。
			err_code = sd_ble_gap_conn_param_update(p_gap_evt->conn_handle,
													&p_gap_evt->params.conn_param_update_request.conn_params);
			APP_ERROR_CHECK(err_code);
			break;

#if defined(S132)
		case BLE_GAP_EVT_PHY_UPDATE_REQUEST:
		{
			NRF_LOG_DEBUG("PHY更新请求。");
			ble_gap_phys_t const phys =
			{
				.rx_phys = BLE_GAP_PHY_AUTO,
				.tx_phys = BLE_GAP_PHY_AUTO,
			};
			err_code = sd_ble_gap_phy_update(p_ble_evt->evt.gap_evt.conn_handle, &phys);
			APP_ERROR_CHECK(err_code);
		} break;
#endif

		case BLE_GATTC_EVT_TIMEOUT:
			// GATT客户端超时事件断开连接。
			NRF_LOG_DEBUG("GATT客户端超时。");
			err_code = sd_ble_gap_disconnect(p_ble_evt->evt.gattc_evt.conn_handle,
											 BLE_HCI_REMOTE_USER_TERMINATED_CONNECTION);
			APP_ERROR_CHECK(err_code);
			break;

		case BLE_GATTS_EVT_TIMEOUT:
			// GATT服务器超时事件断开连接。
			NRF_LOG_DEBUG("GATT服务器超时。");
			err_code = sd_ble_gap_disconnect(p_ble_evt->evt.gatts_evt.conn_handle,
											 BLE_HCI_REMOTE_USER_TERMINATED_CONNECTION);
			APP_ERROR_CHECK(err_code);
			break;

		default:
			break;
	}
}


/**@brief 初始化BLE协议栈。
 *
 * @details 初始化SoftDevice和BLE事件中断。
 */
static void ble_stack_init(void)
{
	ret_code_t err_code;

	err_code = nrf_sdh_enable_request();
	NRF_LOG_INFO("err_code is %d", err_code);
	APP_ERROR_CHECK(err_code);

	// 使用默认设置配置BLE协议栈。
	// 获取应用程序RAM的起始地址。
	uint32_t ram_start = 0;
	err_code = nrf_sdh_ble_default_cfg_set(APP_BLE_CONN_CFG_TAG, &ram_start);
	NRF_LOG_INFO("BLE init 2");
	APP_ERROR_CHECK(err_code);

	// 启用BLE协议栈。
	err_code = nrf_sdh_ble_enable(&ram_start);
	NRF_LOG_INFO("BLE init 3");
	APP_ERROR_CHECK(err_code);

	// 注册BLE事件处理程序。
	NRF_SDH_BLE_OBSERVER(m_ble_observer, APP_BLE_OBSERVER_PRIO, ble_evt_handler, NULL);
}


/**@brief 处理来自GATT库的事件。 */
void gatt_evt_handler(nrf_ble_gatt_t * p_gatt, nrf_ble_gatt_evt_t const * p_evt)
{
	if (p_evt->evt_id == NRF_BLE_GATT_EVT_ATT_MTU_UPDATED)
	{
		NRF_LOG_INFO("ATT MTU交换完成。");

		m_ble_nus_max_data_len = p_evt->params.att_mtu_effective - OPCODE_LENGTH - HANDLE_LENGTH;
		NRF_LOG_INFO("Ble NUS最大数据长度设置为 0x%X(%d)", m_ble_nus_max_data_len, m_ble_nus_max_data_len);
	}
}


/**@brief 初始化GATT库。 */
void gatt_init(void)
{
	ret_code_t err_code;

	err_code = nrf_ble_gatt_init(&m_gatt, gatt_evt_handler);
	APP_ERROR_CHECK(err_code);

	err_code = nrf_ble_gatt_att_mtu_central_set(&m_gatt, NRF_SDH_BLE_GATT_MAX_MTU_SIZE);
	APP_ERROR_CHECK(err_code);
}


/**@brief 处理来自BSP模块的事件。
 *
 * @param[in] event  由按钮按下生成的事件。
 */
void bsp_event_handler(bsp_event_t event)
{
	ret_code_t err_code;

	switch (event)
	{
		case BSP_EVENT_SLEEP:
			nrf_pwr_mgmt_shutdown(NRF_PWR_MGMT_SHUTDOWN_GOTO_SYSOFF);
			break;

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

/**@brief 初始化UART。 */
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

/**@brief 初始化NUS客户端。 */
static void nus_c_init(void)
{
	ret_code_t       err_code;
	ble_nus_c_init_t init;

	init.evt_handler = ble_nus_c_evt_handler;

	err_code = ble_nus_c_init(&m_ble_nus_c, &init);
	APP_ERROR_CHECK(err_code);
}


/**@brief 初始化按钮和LED。 */
static void buttons_leds_init(void)
{
	ret_code_t err_code;
	bsp_event_t startup_event;

	err_code = bsp_init(BSP_INIT_LED, bsp_event_handler);
	APP_ERROR_CHECK(err_code);

	//err_code = bsp_btn_ble_init(NULL, &startup_event);    UNCOMMENTED THIS ******
	//APP_ERROR_CHECK(err_code);														UNCOMMENTED_THIS ******
}


/**@brief 初始化定时器。 */
static void timer_init(void)
{
	ret_code_t err_code = app_timer_init();
	APP_ERROR_CHECK(err_code);
}


/**@brief 初始化nrf log模块。 */
static void log_init(void)
{
	ret_code_t err_code = NRF_LOG_INIT(NULL);
	APP_ERROR_CHECK(err_code);

	NRF_LOG_DEFAULT_BACKENDS_INIT();
}


/**@brief 初始化电源管理器。 */
static void power_init(void)
{
	ret_code_t err_code = nrf_pwr_mgmt_init();
	APP_ERROR_CHECK(err_code);
}


/** @brief 初始化数据库发现模块。 */
static void db_discovery_init(void)
{
	ret_code_t err_code = ble_db_discovery_init(db_disc_handler);
	APP_ERROR_CHECK(err_code);
}

/**************** SAADC 私有函数 ***************/
void timer_handler(nrf_timer_event_t event_type, void * p_context)     /**< 定时器处理函数 */
{
}


void saadc_sampling_event_init(void)                                    /**< 初始化SAADC采样事件 */
{
	ret_code_t err_code;

	err_code = nrf_drv_ppi_init();
	APP_ERROR_CHECK(err_code);

	nrf_drv_timer_config_t timer_cfg = NRF_DRV_TIMER_DEFAULT_CONFIG;
	timer_cfg.bit_width = NRF_TIMER_BIT_WIDTH_32;
	err_code = nrf_drv_timer_init(&m_timer, &timer_cfg, timer_handler);
	APP_ERROR_CHECK(err_code);

	/* 设置m_timer每50ms产生比较事件 */
	uint32_t ticks = nrf_drv_timer_ms_to_ticks(&m_timer, 6);
	nrf_drv_timer_extended_compare(&m_timer,
								   NRF_TIMER_CC_CHANNEL0,
								   ticks,
								   NRF_TIMER_SHORT_COMPARE0_CLEAR_MASK,
								   false);
	nrf_drv_timer_enable(&m_timer);

	uint32_t timer_compare_event_addr = nrf_drv_timer_compare_event_address_get(&m_timer,
																				NRF_TIMER_CC_CHANNEL0);
	uint32_t saadc_sample_task_addr   = nrf_drv_saadc_sample_task_get();

	/* 设置PPI通道，使定时器比较事件触发SAADC的采样任务 */
	err_code = nrf_drv_ppi_channel_alloc(&m_ppi_channel);
	APP_ERROR_CHECK(err_code);

	err_code = nrf_drv_ppi_channel_assign(m_ppi_channel,
										  timer_compare_event_addr,
										  saadc_sample_task_addr);
	APP_ERROR_CHECK(err_code);
}

void saadc_callback(nrf_drv_saadc_evt_t const * p_event)               /**< SAADC回调函数 */
{
	//bool flag = 0;
	if (p_event->type == NRF_DRV_SAADC_EVT_DONE)
	{
		//printf("\r\n ADC Hit!\r\n");
		char stringResistance[SER_STR_SIZE];
		strncpy(stringResistance, "", sizeof(stringResistance));
		
		ret_code_t err_code;

		err_code = nrf_drv_saadc_buffer_convert(p_event->data.done.p_buffer, SAMPLES_IN_BUFFER);
		APP_ERROR_CHECK(err_code);

		uint32_t muxChannel = 0;
		for (uint32_t i = 0; i < SAMPLES_IN_BUFFER; i++)
		{ 
			// 循环遍历当前扫描的所有通道，将ADC读数添加到缓冲区
			uint32_t adcReading = 0;
			float sensorResistance = 0.0, adcReadingFloat = 0.0;
			muxChannel = NUM_ADC_CHANS * muxSweepCount + i;
			
			if (p_event->data.done.p_buffer[i] > 0)
			{
				adcReading = p_event->data.done.p_buffer[i];
				
				adcReadingFloat = ConvertAdcReadingToVoltage(adcReading);
				sensorResistance = ConvertVoltageToResistance(adcReadingFloat);
				
				//if (muxChannel == 21)
					//sprintf(stringResistance, "ADC Reading = %d, adcV = %.4f, res = %.1f\n", adcReading, adcReadingFloat, sensorResistance);
			}
			sensResBuf[muxChannel] += sensorResistance;
		}
		muxSweepCount = (muxSweepCount < MUX_NUM_CHANNNELS - 1) ? (muxSweepCount + 1) : 0;
		ConfigureMuxGpio(muxSweepCount);
	
		if (muxChannel == MUX_LAST_CHANNEL) // 完成一次完整扫描后，所有传感器通道都被采样
			avgCount++;

		if (avgCount == AVG_NUM_SAMPLES)
		{ // 对每个通道取平均值，转换为电阻，发送串行数据
			char stringResistance[SER_STR_SIZE];
			strncpy(stringResistance, "", sizeof(stringResistance));
			
			for (uint32_t i = 0; i < NUM_ADC_CHANS * MUX_NUM_CHANNNELS; i++)
			{
				char strTemp[10]; // 添加一个定义
				strncpy(strTemp, "", sizeof(strTemp));
				uint32_t avgSensRes = 0;

				avgSensRes = (uint32_t)roundf((sensResBuf[i] / (AVG_NUM_SAMPLES)));

				if (i < MUX_LAST_CHANNEL)
					sprintf(strTemp, "%d,", avgSensRes);
				else
					sprintf(strTemp, "%d", avgSensRes);
					
				strncat(stringResistance + strlen(stringResistance), strTemp, strlen(strTemp)); // strncpy?
				strncpy(strTemp, "", sizeof(strTemp));
			}
			//sprintf(stringResistance, "ADC Reading = %d, adcV = %.4f, res = %.1f\n", adcReading, adcReadingFloat, sensorResistance);
			uint32_t numMsgChunks = (strlen(stringResistance) / MAX_MSG_PAYLOAD_SIZE_BYTES) + 1;
			//uint32_t currMsgChunkIndex = 0;
			for (int currMsgChunkIndex = 1; currMsgChunkIndex <= numMsgChunks; currMsgChunkIndex++)
			{
				char strTemp[25]; // 添加一个定义
				uint16_t numBytesToSend = MAX_MSG_PAYLOAD_SIZE_BYTES;

				if (currMsgChunkIndex == 1)
					sprintf(strTemp,"?%d",numMsgChunks);
				else if (currMsgChunkIndex < numMsgChunks)
					sprintf(strTemp,":%d", currMsgChunkIndex);
				else
				{
					sprintf(strTemp,"!%d", currMsgChunkIndex);
					numBytesToSend = strlen(stringResistance) % MAX_MSG_PAYLOAD_SIZE_BYTES;
				}
				strncpy(strTemp+2, //TODO 
						stringResistance + MAX_MSG_PAYLOAD_SIZE_BYTES*(currMsgChunkIndex - 1),
						numBytesToSend);
				// 发送20字节的分块，除非这是最后一个分块，可以有较小的尺寸
				//uint16_t numBytesToSend = (i == (strlen(stringResistance) / MAX_MSG_SIZE_BYTES)) 
				//? (strlen(stringResistance) % MAX_MSG_SIZE_BYTES) : MAX_MSG_SIZE_BYTES;
				//printf("%s\r\n", strTemp);

				ble_nus_c_string_send(&m_ble_nus_c, 
									 (strTemp), 
									 (uint16_t)numBytesToSend+2); //TODO

				//strncpy(strTemp, "", sizeof(strTemp));
			}
			avgCount = 0;
			memset(sensResBuf, 0, sizeof(sensResBuf));
			memset(stringResistance, 0, sizeof(stringResistance));
			
			muxSweepCount = 0;
			ConfigureMuxGpio(muxSweepCount);
		}
	}
}

void saadc_init(void)                                                   /**< 初始化SAADC */
{
	ret_code_t err_code;
	nrf_drv_saadc_config_t adcConfig  = { .resolution = SAADC_RESOLUTION_VAL_12bit,
										  .oversample = NRF_SAADC_OVERSAMPLE_DISABLED,
										  .interrupt_priority = 7,
										  .low_power_mode = 0
										};
	err_code = nrf_drv_saadc_init(&adcConfig, saadc_callback);
	APP_ERROR_CHECK(err_code);

	nrf_saadc_input_t saadcInputChan = NRF_SAADC_INPUT_AIN4;
	for (int i = 0; i < NUM_ADC_CHANS; i++)
	{
		nrf_saadc_channel_config_t channel_config =  NRF_DRV_SAADC_DEFAULT_CHANNEL_CONFIG_SE(saadcInputChan);
		err_code = nrf_drv_saadc_channel_init(saadcInputChan - 1, &channel_config);
		APP_ERROR_CHECK(err_code);

		saadcInputChan++;
	}

	err_code = nrf_drv_saadc_buffer_convert(m_buffer_pool[0], SAMPLES_IN_BUFFER);
	APP_ERROR_CHECK(err_code);

	err_code = nrf_drv_saadc_buffer_convert(m_buffer_pool[1], SAMPLES_IN_BUFFER);
	APP_ERROR_CHECK(err_code);

}

void SetupGPIO(void)                                                    /**< 配置GPIO */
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

static float ConvertAdcReadingToVoltage (uint32_t adcReading)           /**< 将ADC读数转换为电压 */
{
	return (float)(adcReading * NUM_MILLIVOLT_PER_LSB);
}

static float ConvertVoltageToResistance (float adcChanVoltage)          /**< 将电压转换为电阻 */
{
	return (float)((R_BIAS * adcChanVoltage / GAIN) / (V_BIAS - adcChanVoltage / GAIN));
}

static void ConfigureMuxGpio(uint32_t muxSweepCount)                    /**< 配置多路复用器GPIO */
{
	switch(muxSweepCount)
	{
		case 0 : 
			
			nrf_gpio_pin_set(PIN_MUX_EN);
			nrf_gpio_pin_clear(PIN_MUX_A);
			nrf_gpio_pin_clear(PIN_MUX_B);
			nrf_gpio_pin_clear(PIN_MUX_C);
			nrf_gpio_pin_clear(PIN_MUX_EN);
			break;
		case 1 : 
			nrf_gpio_pin_set(PIN_MUX_EN);
			nrf_gpio_pin_set(PIN_MUX_A);
			nrf_gpio_pin_clear(PIN_MUX_B);
			nrf_gpio_pin_clear(PIN_MUX_C);
			nrf_gpio_pin_clear(PIN_MUX_EN);
			break;
		case 2 : 
			nrf_gpio_pin_set(PIN_MUX_EN);
			nrf_gpio_pin_clear(PIN_MUX_A);
			nrf_gpio_pin_set(PIN_MUX_B);
			nrf_gpio_pin_clear(PIN_MUX_C);
			nrf_gpio_pin_clear(PIN_MUX_EN);
			break;
		case 3 : 
			nrf_gpio_pin_set(PIN_MUX_EN);
			nrf_gpio_pin_set(PIN_MUX_A);
			nrf_gpio_pin_set(PIN_MUX_B);
			nrf_gpio_pin_clear(PIN_MUX_C);
			nrf_gpio_pin_clear(PIN_MUX_EN);
			break;
		case 4 : 
			nrf_gpio_pin_set(PIN_MUX_EN);
			nrf_gpio_pin_clear(PIN_MUX_A);
			nrf_gpio_pin_clear(PIN_MUX_B);
			nrf_gpio_pin_set(PIN_MUX_C);
			nrf_gpio_pin_clear(PIN_MUX_EN);
			break;
		case 5 : 
			nrf_gpio_pin_set(PIN_MUX_EN);
			nrf_gpio_pin_set(PIN_MUX_A);
			nrf_gpio_pin_clear(PIN_MUX_B);
			nrf_gpio_pin_set(PIN_MUX_C);
			nrf_gpio_pin_clear(PIN_MUX_EN);
			break;
		case 6 : 
			nrf_gpio_pin_set(PIN_MUX_EN);
			nrf_gpio_pin_clear(PIN_MUX_A);
			nrf_gpio_pin_set(PIN_MUX_B);
			nrf_gpio_pin_set(PIN_MUX_C);
			nrf_gpio_pin_clear(PIN_MUX_EN);
			break;
		case 7 : 
			nrf_gpio_pin_set(PIN_MUX_EN);
			nrf_gpio_pin_set(PIN_MUX_A);
			nrf_gpio_pin_set(PIN_MUX_B);
			nrf_gpio_pin_set(PIN_MUX_C);
			nrf_gpio_pin_clear(PIN_MUX_EN);
			break;
		default :
			nrf_gpio_pin_set(PIN_MUX_EN);
			nrf_gpio_pin_clear(PIN_MUX_A);
			nrf_gpio_pin_clear(PIN_MUX_B);
			nrf_gpio_pin_clear(PIN_MUX_C);
			nrf_gpio_pin_clear(PIN_MUX_EN);
			break;
	}
}

int main(void)                                                          /**< 主函数 */
{
	log_init();                                                             // 初始化日志
	uint32_t err_code = nrf_drv_power_init(NULL);                           // 初始化电源驱动
	APP_ERROR_CHECK(err_code);
	power_init();                                                           // 初始化电源管理
	timer_init();                                                           // 初始化定时器
	
	buttons_leds_init();                                                    // 初始化按钮和LED
	LEDS_CONFIGURE(LEDS_MASK);                                              // 配置LED
	SetupGPIO();                                                            // 配置GPIO
	ConfigureMuxGpio(0);                                                    // 初始化多路复用器GPIO
	
	db_discovery_init();                                                    // 初始化数据库发现
	//uart_initt();                                                         // 初始化UART（已注释）
	ble_stack_init();                                                       // 初始化BLE协议栈
	gatt_init();                                                            // 初始化GATT
	nus_c_init();                                                           // 初始化NUS客户端
	
	saadc_init();                                                           // 初始化SAADC
	saadc_sampling_event_init();                                            // 初始化SAADC采样事件
	
	//uint8_t stringToSend[] = "VympelVympelVympelVy";

	// 开始扫描外围设备并与广告NUS UUID的设备建立连接
	//printf("BLE UART central example started.");
	NRF_LOG_INFO("BLE UART central example started.");
	scan_start();                                                           // 开始扫描
	
	printf("\r\nUART Start!\r\n");                                          // 打印UART启动信息
		
	for (;;)
	{
		/*if (NRF_LOG_PROCESS() == false)
		{
			nrf_pwr_mgmt_run();
		}*/
		nrf_pwr_mgmt_run();                                                 // 运行电源管理
		//power_manage();
		//printf("test\n"); 
		//ble_nus_c_string_send(&m_ble_nus_c, (uint8_t *)stringToSend, (uint16_t)strlen(stringToSend));//(uint8_t *)stringToSend, strlen(stringToSend));
		//nrf_delay_ms(500);
	}
}
