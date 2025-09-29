"""
传感器数据可视化测试程序
用途：读取CSV格式的传感器数据文件，生成归一化后的传感器数值变化趋势图
主要功能：
1. 读取CSV格式的传感器数据
2. 对P3传感器数据进行归一化处理（相对于初始值）
3. 生成高分辨率的时间序列图表
4. 保存图表为PNG格式文件并显示
"""

import pandas as pd
import numpy as np
import matplotlib
import matplotlib.pyplot as plt
from matplotlib.pyplot import figure
import matplotlib.font_manager as font_manager

# 读取CSV格式的传感器数据文件
data = pd.read_csv("data.csv")

# 生成随机噪声（用于占位，实际未使用）
noise = np.random.normal(0, 1, 1234)

# 设置图表尺寸和分辨率
figure(figsize=(20, 5), dpi=80)

# 设置坐标轴标签字体大小
matplotlib.rc('xtick', labelsize=18)
matplotlib.rc('ytick', labelsize=18)

# 绘制归一化后的P3传感器数据
# 归一化公式：(当前值/初始值 - 1) * 20，放大变化幅度便于观察
plt.plot(0*noise + 20*(data["P3"]/data["P3"][0]-1), linewidth=5)

# 设置图表标题
plt.title("Sensor", fontsize=18)
#plt.legend(bbox_to_anchor=(1.02,1.15),fontsize=18)

# 设置X轴标签（时间轴，20个单位=1秒）
plt.xlabel('time (20 unit = 1 second)', fontsize=18)


# 设置Y轴标签（归一化后的传感器实际值）
plt.ylabel('Actual sensor value', fontsize=18)

# 保存图表为PNG文件
plt.savefig('scaled.png')

# 显示图表
plt.show()

# 关闭图表释放资源
plt.close()
