/*
****************************************************************************
* Copyright (C) 2015 - 2016 Bosch Sensortec GmbH
*
* bno055_support.c
* Date: 2016/03/14
* Revision: 1.0.4 $
*
* Usage: BNO055传感器驱动支持文件
*        本文件提供BNO055传感器的初始化、配置和数据读取功能
*
****************************************************************************
* License: 软件许可证（BSD 3-Clause）
*
* Redistribution and use in source and binary forms, with or without
* modification, are permitted provided that the following conditions are met:
*
*   Redistributions of source code must retain the above copyright
*   notice, this list of conditions and the following disclaimer.
*
*   Redistributions in binary form must reproduce the above copyright
*   notice, this list of conditions and the following disclaimer in the
*   documentation and/or other materials provided with the distribution.
*
*   Neither the name of the copyright holder nor the names of the
*   contributors may be used to endorse or promote products derived from
*   this software without specific prior written permission.
*
* THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND
* CONTRIBUTORS "AS IS" AND ANY EXPRESS OR
* IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
* WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
* DISCLAIMED. IN NO EVENT SHALL COPYRIGHT HOLDER
* OR CONTRIBUTORS BE LIABLE FOR ANY
* DIRECT, INDIRECT INCIDENTAL, SPECIAL, EXEMPLARY,
* OR CONSEQUENTIAL DAMAGES(INCLUDING, BUT NOT LIMITED TO,
* PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
* LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
* HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
* WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
* (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN
* ANY WAY OUT OF THE USE OF THIS
* SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE
*
* The information provided is believed to be accurate and reliable.
* The copyright holder assumes no responsibility
* for the consequences of use
* of such information nor for any infringement of patents or
* other rights of third parties which may result from its use.
* No license is granted by implication or otherwise under any patent or
* patent rights of the copyright holder.
**************************************************************************/
/*---------------------------------------------------------------------------*
 包含的头文件
*---------------------------------------------------------------------------*/
#include "bno055.h"          // BNO055传感器驱动头文件
#include "nrf_drv_twi.h"     // Nordic TWI(I2C)驱动头文件
#include "app_error.h"       // 应用错误处理头文件

/********************************/
// 外部变量声明
extern volatile bool m_xfer_done;  // TWI传输完成标志
extern const nrf_drv_twi_t m_twi;  // TWI实例

/*----------------------------------------------------------------------------*
 * struct bno055_t 参数可以通过BNO055访问
 * BNO055_t包含以下参数：
 * 总线写函数指针: BNO055_WR_FUNC_PTR
 * 总线读函数指针: BNO055_RD_FUNC_PTR
 * 突发读函数指针: BNO055_BRD_FUNC_PTR
 * 延时函数指针: delay_msec
 * I2C地址: dev_addr
 * 传感器芯片ID: chip_id
*---------------------------------------------------------------------------*/
struct bno055_t bno055;  // BNO055传感器实例

/* 
 * 传感器数据读取模板API
 * 功能：读取BNO055传感器的各种数据（原始值和转换值）
 * 参数：无
 * 返回值：通信结果（成功/错误代码）
 */
s32 bno055_data_readout_template(void)
{
	/* 用于返回通信结果的变量 */
	s32 comres = BNO055_ERROR;
	/* 用于设置传感器电源模式的变量 */
	u8 power_mode = BNO055_INIT_VALUE;
	
	/*********读取原始加速度数据***********/
	/* 用于读取加速度X轴数据的变量 */
	s16 accel_datax = BNO055_INIT_VALUE;
	/* 用于读取加速度Y轴数据的变量 */
	s16 accel_datay = BNO055_INIT_VALUE;
	/* 用于读取加速度Z轴数据的变量 */
	s16 accel_dataz = BNO055_IN极_VALUE;
	/* 用于读取加速度XYZ数据的结构体 */
	struct bno055_accel_t accel_xyz;

	/*********读取原始磁力计数据***********/
	/* 用于读取磁力计X轴数据的变量 */
	s16 mag_datax  = BNO055_INIT_VALUE;
	/* 用于读取磁力计Y轴数据的变量 */
	s16 mag_datay  = BNO055_INIT_VALUE;
	/* 用于读取磁力计Z轴数据的极值 */
	s16 mag_dataz  = BNO055_INIT_VALUE;
	/* 用于读取磁力计XYZ数据的结构体 */
	struct bno055_mag极 mag_xyz;

	/***********读取原始陀螺仪数据***********/
	/* 用于读取陀螺仪X轴数据的变量 */
	s16 gyro_datax = BNO055_INIT_VALUE;
	/* 用于读取陀螺仪Y轴数据的变量 */
	s16 gyro_datay = BNO055_INIT_VALUE;
	/* 用于读取陀螺仪Z轴数据的变量 */
	s16 gyro_dataz = BNO055_INIT_VALUE;
	/* 用于读取陀螺仪XYZ数据的结构体 */
	struct bno055_gyro_t gyro_xyz;

	/*************读取原始欧拉角数据************/
	/* 用于读取欧拉角航向数据的变量 */
	s16 euler_data_h = BNO055_INIT_VALUE;
	/* 用于读取欧拉角横滚数据的变量 */
	s16 euler_data_r = BNO055_INIT_VALUE;
	/* 用于读取欧拉角俯仰数据的变量 */
	s16 euler_data_p = BNO055_INIT_VALUE;
	/* 用于读取欧拉角HRP数据的结构体 */
	struct bno055_euler_t euler_hrp;

	/************读取原始四元数数据**************/
	/* 用于读取四元数W分量的变量 */
	s16 quaternion_data_w = BNO055_INIT_VALUE;
	/* 用于读取四元数X分量的变量 */
	s16 quaternion_data_x = BNO055_INIT_VALUE;
	/* 用于读取四元数Y分量的变量 */
	s16 quaternion_data_y = BNO055_INIT_VALUE;
	/* 用于读取四元数Z分量的变量 */
	s16 quaternion_data_z = BNO055_INIT_VALUE;
	/* 用于读取四元数WXYZ数据的结构体 */
	struct bno055_quaternion_t quaternion_wxyz;

	/************读取原始线性加速度数据***********/
	/* 用于读取线性加速度X轴数据的变量 */
	s16 linear_accel_data_x极 BNO055_INIT_VALUE;
	/* 用于读取线性加速度Y轴数据的变量 */
	s16 linear_accel_data_y = BNO055_INIT_VALUE;
	/* 用于读取线性加速度Z轴数据的变量 */
	s16 linear_accel_data_z = BNO055_INIT_VALUE;
	/* 用于读取线性加速度XYZ数据的结构体 */
	struct bno055_linear_accel_t linear_acce_xyz;

	/*****************读取原始重力传感器数据****************/
	/* 用于读取重力X轴数据的变量 */
	s16 gravity_data_x = BNO055_INIT_VALUE;
	/* 用于读取重力Y轴数据的变量 */
	s16 gravity_data_y = BNO055_INIT_VALUE;
	/* 用于读取重力Z轴数据的变量 */
	s16 gravity_data_z = BNO055_INIT_VALUE;
	/* 用于读取重力XYZ数据的结构体 */
	struct bno055_gravity_t gravity_xyz;

	/*************读取转换后的加速度数据***************/
	/* 用于读取转换后加速度X轴数据（m/s²或mg）的变量 */
	double d_accel_datax = BNO055_INIT_VALUE;
	/* 用于读取转换后加速度Y轴数据（m/s²或mg）的变量 */
	double d_accel_datay = BNO055_INIT_VALUE;
	/* 用于读取转换后加速度Z轴数据（m/s²或mg）的变量 */
	double d_accel_dataz = BNO055_INIT_VALUE;
	/* 用于读取转换后加速度XYZ数据的结构体 */
	struct bno055_accel_double_t d_accel_xyz;

	/******************读取转换后的磁力计数据********************/
	/* 用于读取转换后磁力计X轴数据（μT）的变量 */
	double d_mag_datax = BNO055_INIT_VALUE;
	/* 用于读取转换后磁力计Y极数据（μT）的变量 */
	double d_mag_datay = BNO055_INIT_VALUE;
	/* 用于读取转换后磁力计Z轴数据（μT）的变量 */
	double d_mag_dataz = BNO055_INIT_VALUE;
	/* 用于读取转换后磁力计XYZ数据的结构体 */
	struct bno055_mag_double_t d_mag_xyz;

	/*****************读取转换后的陀螺仪数据************************/
	/* 用于读取陀螺仪X轴数据（单位：dps或rps）的变量 */
	double d_gyro_datax = BNO055_INIT_VALUE;
	/* 用于读取陀螺仪Y轴数据（单位：dps或rps）的变量 */
	double d_gyro_datay = BNO055_INIT_VALUE;
	/* 用于读取陀螺仪Z轴数据（单位：dps或rps）的变量 */
	double d_gyro_dataz = BNO055_INIT_VALUE;
	/* 用于读取陀螺仪XYZ轴数据的结构体 */
	struct bno055_gyro_double_t d_gyro_xyz;

	/*******************读取转换后的欧拉角数据*******************/
	/* 用于读取欧拉角航向角（单位：度或弧度）的变量 */
	double d_euler_data_h = BNO055_INIT_VALUE;
	/* 用于读取欧拉角横滚角（单位：度或弧度）的变量 */
	double d_euler_data_r = BNO055_INIT_VALUE;
	/* 用于读取欧拉角俯仰角（单位：度或弧度）的变量 */
	double d_euler_data_p = BNO055_INIT_VALUE;
	/* 用于读取欧拉角HRP数据的结构体 */
	struct bno055_euler_double_t d_euler_hpr;

	/*********读取转换后的线性加速度数据**********/
	/* 用于读取线性加速度X轴数据（单位：m/s²）的变量 */
	double d_linear_accel_datax = BNO055_INIT_VALUE;
	/* 用于读取线性加速度Y轴数据（单位：m/s²）的变量 */
	double d_linear_accel_datay = BNO055_INIT_VALUE;
	/* 用于读取线性加速度Z轴数据（单位：m/s²）的变量 */
	double d_linear_accel_dataz = BNO055_INIT_VALUE;
	/* 用于读取线性加速度XYZ轴数据的结构体 */
	struct bno055_linear_accel_double_t d_linear_accel_xyz;

	/********************读取转换后的重力传感器数据**********************/
	/* 用于读取重力传感器X轴数据（单位：m/s²）的变量 */
	double d_gravity_data_x = BNO055_INIT_VALUE;
	/* 用于读取重力传感器Y轴数据（单位：m/s²）的变量 */
	double d_gravity_data_y = BNO055_INIT_VALUE;
	/* 用于读取重力传感器Z轴数据（单位：m/s²）的变量 */
	double d_gravity_data_z = BNO055_INIT_VALUE;
	/* 用于读取重力传感器XYZ轴数据的结构体 */
	struct bno055_gravity_double_t d_gravity_xyz;
/*---------------------------------------------------------------------------*
 *********************** 开始初始化 ************************
 *--------------------------------------------------------------------------*/
 #ifdef	BNO055_API
/*	根据用户需求配置I2C接口
 *	这是示例代码，用于说明如何使用bno055 API*/
	I2C_routine();
 #endif
/*--------------------------------------------------------------------------*
 *  该API用于为以下参数赋值/引用
 *	I2C地址
 *	总线写函数
 *	总线读函数
 *	芯片ID
 *	页ID
 *	加速度计修订ID
 *	磁力计修订ID
 *	陀螺仪修订ID
 *	引导加载程序修订ID
 *	软件修订ID
 *-------------------------------------------------------------------------*/
	comres = bno055_init(&bno055);

/*	初始化BNO传感器需要将传感器操作模式设置为NORMAL
	可通过以下寄存器设置NORMAL模式
	页 - page0
	寄存器 - 0x3E
	位位置 - 0和1*/
	power_mode = BNO055_POWER_MODE_NORMAL;
	/* 设置电源模式为NORMAL */
	comres += bno055_set_power_mode(power_mode);
/*----------------------------------------------------------------*
************************* 初始化结束 *************************
*-----------------------------------------------------------------*/

/************************* 开始读取原始传感器数据 ****************/

/*	使用BNO055传感器可以读取以下传感器数据和虚拟传感器数据
	传感器数据：
		加速度计
		磁力计
		陀螺仪
	虚拟传感器数据：
		欧拉角
		四元数
		线性加速度
		重力传感器 */
/*	读取传感器原始数据需要设置传感器操作模式
	操作模式可通过以下寄存器设置
	页 - page0
	寄存器 - 0x3D
	位 - 0到3
	读取传感器数据需要设置以下操作模式
	 * 传感器模式
		*0x01 - BNO055_OPERATION_MODE_ACCONLY
		*0x02 - BNO055_OPERATION_MODE_MAGONLY
		*0x03 - BNO055_OPERATION_MODE_GYRONLY
		*0x04 - BNO055_OPERATION_MODE_ACCMAG
		*0x05 - BNO055_OPERATION_MODE_ACCGYRO
		*0x06 - BNO055_OPERATION_MODE_MAGGYRO
		*0x07 - BNO055_OPERATION_MODE_AMG
		根据用户需求配置操作模式*/
	comres += bno055_set_operation_mode(BNO055_OPERATION_MODE_AMG);
/*	原始加速度计X、Y、Z数据可从以下寄存器读取
	页 - page 0
	寄存器 - 0x08到0x0D*/
	comres += bno055_read_accel_x(&accel_datax);
	comres += bno055_read_accel_y(&accel_datay);
	comres += bno055_read_accel_z(&accel_dataz);
	comres += bno055_read_accel_xyz(&accel_xyz);
/*	原始磁力计X、Y、Z数据可从以下寄存器读取
	页 - page 0
	寄存器 - 0x0E到0x13*/
	comres += bno055_read_mag_x(&mag_datax);
	comres += bno055_read_mag_y(&mag_datay);
	comres += bno055_read_mag_z(&mag_dataz);
	comres += bno055_read_mag_xyz(&mag_xyz);
/*	原始陀螺仪X、Y、Z数据可从以下寄存器读取
	页 - page 0
	寄存器 - 0x14到0x19*/
	comres += bno055_read_gyro_x(&gyro_datax);
	comres += bno055_read_gyro_y(&gyro_datay);
	comres += bno055_read_gyro_z(&gyro_dataz);
	comres += bno055_read_gyro_xyz(&gyro_xyz);

/************************* 读取原始传感器数据结束 ****************/

/************************* 开始读取原始融合数据 ********
	读取融合数据需要设置传感器操作模式
	操作模式可通过以下寄存器设置
	页 - page0
	寄存器 - 0x3D
	位 - 0到3
	读取传感器数据需要设置以下操作模式
	*融合模式
		*0x08 - BNO055_OPERATION_MODE_IMUPLUS
		*0x09 - BNO055_OPERATION_MODE_COMPASS
		*0x0A - BNO055_OPERATION_MODE_M4G
		*0x0B - BNO055_OPERATION_MODE_NDOF_FMC_OFF
		*0x0C - BNO055_OPERATION_MODE_NDOF
		根据用户需求配置操作模式*/
	comres += bno055_set_operation_mode(BNO055_OPERATION_MODE_NDOF);
/*	原始欧拉角H、R、P数据可从以下寄存器读取
	页 - page 0
	寄存器 - 0x1A到0x1E */
	comres += bno055_read_euler_h(&euler_data_h);
	comres += bno055_read_euler_r(&euler_data_r);
	comres += bno055_read_euler_p(&euler_data_p);
	comres += bno055_read_euler_hrp(&euler_hrp);
/*	原始四元数W、X、Y、Z数据可从以下寄存器读取
	页 - page 0
	寄存器 - 0x20到0x27 */
	comres += bno055_read_quaternion_w(&quaternion_data_w);
	comres += bno055_read_quaternion_x(&quaternion_data_x);
	comres += bno055_read_quaternion_y(&quaternion_data_y);
	comres += bno055_read_quaternion_z(&quaternion_data_z);
	comres += bno055_read_quaternion_wxyz(&quaternion_wxyz);
/*	原始线性加速度X、Y、Z数据可从以下寄存器读取
	页 - page 0
	寄存器 - 0x28到0x2D */
	comres += bno055_read_linear_accel_x(&linear_accel_data_x);
	comres += bno055_read_linear_accel_y(&linear_accel_data_y);
	comres += bno055_read_linear_accel_z(&linear_accel_data_z);
	comres += bno055_read_linear_accel_xyz(&linear_acce_xyz);
/*	原始重力传感器X、Y、Z数据可从以下寄存器读取
	页 - page 0
	寄存器 - 0x2E到0x33 */
	comres += bno055_read_gravity_x(&gravity_data_x);
	comres += bno055_read_gravity_y(&gravity_data_y);
	comres += bno055_read_gravity_z(&gravity_data_z);
	comres += bno055_read_gravity_xyz(&gravity_xyz);
/************************* 读取原始融合数据结束 ************/

/******************开始读取转换后的传感器数据****************/
/*	用于读取加速度计数据（单位：m/s²和mg）的API
	BNO055 API中也提供浮点函数 */
	comres += bno055_convert_double_accel_x_msq(&d_accel_datax);
/******************开始读取转换后的传感器数据****************/
/*  用于以 double 类型读取加速度计数据（单位：m/s² 和 mg）的 API
    BNO055 API 中也提供浮点函数 */
	comres += bno055_convert_double_accel_x_msq(&d_accel_datax);
	comres += bno055_convert_double_accel_x_mg(&d_accel_datax);
	comres += bno055_convert_double_accel_y_msq(&d_accel_datay);
	comres += bno055_convert_double_accel_y_mg(&d_accel_datay);
	comres += bno055_convert_double_accel_z_msq(&d_accel_dataz);
	comres += bno055_convert_double_accel_z_mg(&d_accel_dataz);
	comres += bno055_convert_double_accel_xyz_msq(&d_accel_xyz);
	comres += bno055_convert_double_accel_xyz_mg(&d_accel_xyz);

/*  用于以 double 类型读取磁力计数据（单位：uT，微特斯拉）的 API
    BNO055 API 中也提供浮点函数 */
	comres += bno055_convert_double_mag_x_uT(&d_mag_datax);
	comres += bno055_convert_double_mag_y_uT(&d_mag_datay);
	comres += bno055_convert_double_mag_z_uT(&d_mag_dataz);
	comres += bno055_convert_double_mag_xyz_uT(&d_mag_xyz);

/*  用于以 double 类型读取陀螺仪数据（单位：dps 和 rps）的 API
    BNO055 API 中也提供浮点函数 */
	comres += bno055_convert_double_gyro_x_dps(&d_gyro_datax);
	comres += bno055_convert_double_gyro_y_dps(&d_gyro_datay);
	comres += bno055_convert_double_gyro_z_dps(&d_gyro_dataz);
	comres += bno055_convert_double_gyro_x_rps(&d_gyro_datax);
	comres += bno055_convert_double_gyro_y_rps(&d_gyro_datay);
	comres += bno055_convert_double_gyro_z_rps(&d_gyro_dataz);
	comres += bno055_convert_double_gyro_xyz_dps(&d_gyro_xyz);
	comres += bno055_convert_double_gyro_xyz_rps(&d_gyro_xyz);

/*  用于以 double 类型读取欧拉角数据（单位：度和弧度）的 API
    BNO055 API 中也提供浮点函数 */
	comres += bno055_convert_double_euler_h_deg(&d_euler_data_h);
	comres += bno055_convert_double_euler_r_deg(&d_euler_data_r);
	comres += bno055_convert_double_euler_p_deg(&d_euler_data_p);
	comres += bno055_convert_double_euler_h_rad(&d_euler_data_h);
	comres += bno055_convert_double_euler_r_rad(&d_euler_data_r);
	comres += bno055_convert_double_euler_p_rad(&d_euler_data_p);
	comres += bno055_convert_double_euler_hpr_deg(&d_euler_hpr);
	comres += bno055_convert_double_euler_hpr_rad(&d_euler_hpr);

/*  用于以 double 类型读取线性加速度数据（单位：m/s²）的 API
    BNO055 API 中也提供浮点函数 */
	comres += bno055_convert_double_linear_accel_x_msq(
	&d_linear_accel_datax);
	comres += bno055_convert_double_linear_accel_y_msq(
	&d_linear_accel_datay);
	comres += bno055_convert_double_linear_accel_z_msq(
	&d_linear_accel_dataz);
	comres += bno055_convert_double_linear_accel_xyz_msq(
	&d_linear_accel_xyz);

/*  用于以 double 类型读取重力传感器数据（单位：m/s²）的 API
    BNO055 API 中也提供浮点函数 */
	comres += bno055_convert_gravity_double_x_msq(&d_gravity_data_x);
	comres += bno055_convert_gravity_double_y_msq(&d_gravity_data_y);
	comres += bno055_convert_gravity_double_z_msq(&d_gravity_data_z);
	comres += bno055_convert_double_gravity_xyz_msq(&d_gravity_xyz);
/*-----------------------------------------------------------------------*
************************* 开始反初始化 ***********************
*-------------------------------------------------------------------------*/
/*  反初始化 BNO 传感器需要将传感器操作模式设置为 SUSPEND
    可通过以下寄存器设置 SUSPEND 模式
    页 - page0
    寄存器 - 0x3E
    位 - 0 和 1 */
	power_mode = BNO055_POWER_MODE_SUSPEND;
	/* 将电源模式设置为 SUSPEND */
	comres += bno055_set_power_mode(power_mode);

/*---------------------------------------------------------------------*
************************* 反初始化结束 **********************
*---------------------------------------------------------------------*/
return comres;
}

#ifdef	BNO055_API
/*--------------------------------------------------------------------------*
*	以下 API 用于将 I2C 总线读写、延时和设备地址映射到全局结构体 bno055_t
*-------------------------------------------------------------------------*/
/*-------------------------------------------------------------------------*
 *  通过 bno055 可以访问以下结构体参数
 *	总线写函数指针：BNO055_WR_FUNC_PTR
 *	总线读函数指针：BNO055_RD_FUNC_PTR
 *	延时函数指针：delay_msec
 *	I2C 地址：dev_addr
 *--------------------------------------------------------------------------*/
s8 I2C_routine(void)
{
	bno055.bus_write = BNO055_I2C_bus_write;
	bno055.bus_read = BNO055_I2C_bus_read;
	bno055.delay_msec = BNO055_delay_msek;
	bno055.dev_addr = BNO055_I2C_ADDR1;

	return BNO055_INIT_VALUE;
}

/************** I2C 缓冲区长度 ******/

#define	I2C_BUFFER_LEN 8
#define I2C0 5
/*-------------------------------------------------------------------*
*
*	这是使用 I2C 读写数据的示例代码
*	根据需求选择 I2C
*	设备地址在 bno055.h 文件中定义
*
*--------------------------------------------------------------------*/

/*	\简介：该 API 用作 I2C 总线写
 *	\返回：I2C 写状态
 *	\param dev_addr : 传感器设备地址
 *	\param reg_addr : 第一个寄存器地址，
 *   将要写入数据
 *	\param reg_data : 数组中保存的值，
 *		将用于写入寄存器
 *	\param cnt : 要写入的数据字节数
 */
s8 BNO055_I2C_bus_write(u8 dev_addr, u8 reg_addr, u8 *reg_data, u8 cnt)
{
	s32 BNO055_iERROR = BNO055_INIT_VALUE;
	u8 array[I2C_BUFFER_LEN];
	u8 stringpos = BNO055_INIT_VALUE;

	array[BNO055_INIT_VALUE] = reg_addr;
	for (stringpos = BNO055_INIT_VALUE; stringpos < cnt; stringpos++){
		array[stringpos + BNO055_I2C_BUS_WRITE_ARRAY_INDEX] =
			*(reg_data + stringpos);
	}

	ret_code_t err_code;

    /* 写入 BNO055 传感器 */
    uint8_t reg[2] = {reg_addr, *reg_data};
    err_code = nrf_drv_twi_tx(&m_twi, dev_addr, reg, sizeof(reg), false); // 可尝试不同的最后一个参数
    APP_ERROR_CHECK(err_code);
    while (m_xfer_done == false);
	/*
	* 请以以下 API 作为参考
	* 使用 I2C 通信写入数据
	* "BNO055_iERROR = I2C_WRITE_STRING(DEV_ADDR, ARRAY, CNT+1)"
	* 在此添加您的 I2C 写 API
	* BNO055_iERROR 是 I2C 读 API 的返回值
	* 请选择有效的返回值
	* 在驱动中 BNO055_SUCCESS 定义为 0
    * 而 FAILURE 定义为 -1
	* 注意：
	* 这是全双工操作，
	* 第一次读取的数据被丢弃，因此需要额外的写操作
	* 在 I2C 写字符串函数中执行 cnt+1 操作
	* 更多信息请参考数据手册 SPI 通信：
	*/
	return (s8)BNO055_iERROR;
}

 /*	\简介：该 API 用作 I2C 总线读
 *	\返回：I2C 读状态
 *	\param dev_addr : 传感器设备地址
 *	\param reg_addr : 第一个寄存器地址，
 *  将要读取数据
 *	\param reg_data : 从传感器读取的数据，
 *   保存在数组中
 *	\param cnt : 要读取的数据字节数
 */
s8 BNO055_I2C_bus_read(u8 dev_addr, u8 reg_addr, u8 *reg_data, u8 cnt)
{
	s32 BNO055_iERROR = BNO055_INIT_VALUE;
	u8 array[I2C_BUFFER_LEN] = {BNO055_INIT_VALUE};
	u8 stringpos = BNO055_INIT_VALUE;

	array[BNO055_INIT_VALUE] = reg_addr;

	for (stringpos = BNO055_INIT_VALUE; stringpos < cnt; stringpos++){
		*(reg_data + stringpos) = array[stringpos];
	}

	// 写入指针字节（将指针指向正确寄存器）
    m_xfer_done = false;
	
	ret_code_t err_code;
    err_code = nrf_drv_twi_tx(&m_twi, dev_addr, &reg_addr, 1, false);
    APP_ERROR_CHECK(err_code);
    while (m_xfer_done == false);

    /* 从已指向的寄存器读取数据 */
	m_xfer_done = false;
    ret_code_t err_code1 = nrf_drv_twi_rx(&m_twi, dev_addr, reg_data, cnt);
    APP_ERROR_CHECK(err_code1);

	/* 请以以下 API 作为参考
	 * 使用 I2C 通信读取数据
	 * 在此添加您的 I2C 读 API
	 * "BNO055_iERROR = I2C_WRITE_READ_STRING(DEV_ADDR,
	 * ARRAY, ARRAY, 1, CNT)"
	 * BNO055_iERROR 是 SPI 写 API 的返回值
	 * 请选择有效的返回值
     * 在驱动中 BNO055_SUCCESS 定义为 0
     * 而 FAILURE 定义为 -1
	 */
	
	return (s8)BNO055_iERROR;
}
/*	简介：延时函数
 *	参数：延时时间（毫秒）
*/
void BNO055_delay_msek(u32 msek)
{
	// nrf_delay_ms(500);
}

#endif
