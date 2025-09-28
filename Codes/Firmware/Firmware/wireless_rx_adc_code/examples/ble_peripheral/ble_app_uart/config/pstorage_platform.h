/* Copyright (c)  2013 Nordic Semiconductor. All Rights Reserved.
 *
 * The information contained herein is property of Nordic Semiconductor ASA.
 * Terms and conditions of usage are described in detail in NORDIC
 * SEMICONDUCTOR STANDARD SOFTWARE LICENSE AGREEMENT.
 *
 * Licensees are granted free, non-transferable use of the information. NO
 * WARRANTY of ANY KIND is provided. This heading must NOT be removed from
 * the file.
 *
 */

/** @cond To make doxygen skip this file */

/** @file
 *  此头文件包含与持久存储相关的定义，这些定义特定于持久存储实现和应用程序使用场景。
 *  程序用途：为Nordic nRF系列芯片提供持久存储（pstorage）模块的平台特定配置，用于在Flash存储器中实现可靠的数据持久化存储。
 *  该模块支持在非易失性Flash中存储应用数据，支持块分配、读写操作和事件处理，适用于BLE应用等需要持久化配置的场景。
 *  通过定义Flash页面大小、数据区域边界、块大小限制等参数，适配不同的系统需求和内存布局。
 */
#ifndef PSTORAGE_PL_H__
#define PSTORAGE_PL_H__

#include <stdint.h>
#include "nrf.h"

/**
 * @brief 获取Flash页面大小的内联函数
 * @return Flash页面大小（以字节为单位）
 */
static __INLINE uint16_t pstorage_flash_page_size()
{
  return (uint16_t)NRF_FICR->CODEPAGESIZE;
}

#define PSTORAGE_FLASH_PAGE_SIZE     pstorage_flash_page_size()          /**< 一个Flash页面的尺寸。 */
#define PSTORAGE_FLASH_EMPTY_MASK    0xFFFFFFFF                          /**< 定义Flash中空地址的位掩码。 */

 /**
 * @brief 获取Flash页面结束位置的内联函数
 * @details 计算可用Flash区域的结束页面，考虑引导加载程序地址
 * @return Flash页面结束索引
 */
static __INLINE uint32_t pstorage_flash_page_end()
{
   uint32_t bootloader_addr = NRF_UICR->NRFFW[0];
  
   return ((bootloader_addr != PSTORAGE_FLASH_EMPTY_MASK) ?
           (bootloader_addr/ PSTORAGE_FLASH_PAGE_SIZE) : NRF_FICR->CODESIZE);
}

#define PSTORAGE_FLASH_PAGE_END     pstorage_flash_page_end()

#define PSTORAGE_NUM_OF_PAGES       1                                                           /**< 为pstorage模块分配的Flash页面数量（不包括交换页面），可根据系统需求配置。 */
#define PSTORAGE_MIN_BLOCK_SIZE     0x0010                                                      /**< 可向模块注册的最小块大小。应根据系统需求配置，建议至少为字长大小。 */

#define PSTORAGE_DATA_START_ADDR    ((PSTORAGE_FLASH_PAGE_END - PSTORAGE_NUM_OF_PAGES - 1) \
                                    * PSTORAGE_FLASH_PAGE_SIZE)                                 /**< 持久数据的起始地址，可根据系统需求配置。 */
#define PSTORAGE_DATA_END_ADDR      ((PSTORAGE_FLASH_PAGE_END - 1) * PSTORAGE_FLASH_PAGE_SIZE)  /**< 持久数据的结束地址，可根据系统需求配置。 */
#define PSTORAGE_SWAP_ADDR          PSTORAGE_DATA_END_ADDR                                      /**< 最顶层的页面用作清除和更新的交换区域。 */

#define PSTORAGE_MAX_BLOCK_SIZE     PSTORAGE_FLASH_PAGE_SIZE                                    /**< 可向模块注册的最大块大小。应根据系统需求配置，且应大于或等于最小大小。 */
#define PSTORAGE_CMD_QUEUE_SIZE     10                                                          /**< 模块可为所有应用维护的最大Flash访问命令数量。可配置。 */

/**
 * @brief 持久内存块标识符抽象类型
 */
typedef uint32_t pstorage_block_t;

/**
 * @brief 持久存储句柄结构体
 * @details 用于标识特定的存储模块和块
 */
typedef struct
{
    uint32_t            module_id;      /**< 模块ID。*/
    pstorage_block_t    block_id;       /**< 块ID。*/
} pstorage_handle_t;

typedef uint16_t pstorage_size_t;      /** 长度和偏移字段的大小。 */

/**
 * @brief 处理Flash访问结果事件的函数
 * @details 应在应用程序的系统事件分发器中调用
 * @param sys_evt 系统事件
 */
void pstorage_sys_event_handler (uint32_t sys_evt);

#endif // PSTORAGE_PL_H__

/** @} */
/** @endcond */
