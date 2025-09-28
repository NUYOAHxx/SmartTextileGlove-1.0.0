struct bno055_t myBNO; // BNO055传感器设备结构体

// 将I2C驱动函数链接到API通信函数指针
// 设置总线读取函数 - 用于从BNO055读取数据
myBNO.bus_read = BNO055_I2C_bus_read;
// 设置总线写入函数 - 用于向BNO055写入数据
myBNO.bus_write = BNO055_I2C_bus_write; 
// 设置延时函数 - 用于API操作中的延时等待
myBNO.delay_msec = delay;

// 在BNO055 API中设置正确的I2C地址
// 使用I2C地址1 (0x28) - 默认地址
myBNO.dev_addr = BNO055_I2C_ADDR1;
// 可选：使用I2C地址2 (0x29) - 当ADDR引脚拉高时使用
//myBNO.dev_addr = BNO055_I2C_ADDR2;

// API初始化 - 配置BNO055传感器并建立通信
bno055_init(&myBNO);

// 将操作模式更改为NDOF (9自由度融合模式)
// NDOF模式结合了加速度计、陀螺仪和磁力计数据，提供最精确的方向输出
bno055_set_operation_mode(OPERATION_MODE_NDOF);

// 读取欧拉角数据
// 定义欧拉角数据结构体，用于存储俯仰、横滚和偏航角度（度为单位）
struct bno055_euler_float_t eulerData;
// 转换并获取浮点型欧拉角数据（航向、俯仰、横滚）
bno055_convert_float_euler_hpr_deg(&eulerData);

// 读取校准状态
// 加速度计校准状态 (0-3: 0=未校准, 3=完全校准)
unsigned char accel_calib_status = 0;
// 陀螺仪校准状态 (0-3: 0=未校准, 3=完全校准)
unsigned char gyro_calib_status = 0; 
// 磁力计校准状态 (0-3: 0=未校准, 3=完全校准)
unsigned char mag_calib_status = 0; 
// 系统校准状态 (0-3: 0=未校准, 3=完全校准)
unsigned char sys_calib_status = 0;

// 获取加速度计校准状态
bno055_get_accel_calib_stat(&accel_calib_status);
// 获取磁力计校准状态
bno055_get_mag_calib_stat(&mag_calib_status); 
// 获取陀螺仪校准状态
bno055_get_gyro_calib_stat(&gyro_calib_status); 
// 获取系统校准状态
bno055_get_sys_calib_stat(&sys_calib_status);