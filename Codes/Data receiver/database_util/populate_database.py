from os import times
import firebase_admin
from firebase_admin import credentials, firestore

# 用途：用于更新数据库中的静态数据，包括运动类型和设备类型信息
# 此脚本会删除现有数据并重新填充预设的运动和设备配置

class Exercise:
    """运动类型数据类，用于定义运动的各种属性和参数"""
    def __init__(self, name, category, hasLeftAndRight, hasAngle, usesCalf, usesHamstring, usesQuad, angleThreshold = 180, times = [], states = []):
        self.name            = name        # 运动名称
        self.category        = category    # 运动类别（拉伸/强化）
        self.hasLeftAndRight = hasLeftAndRight  # 是否区分左右侧
        self.hasAngle        = hasAngle    # 是否包含角度数据
        self.usesCalf        = usesCalf    # 是否使用小腿肌肉
        self.usesHamstring   = usesHamstring  # 是否使用腘绳肌
        self.usesQuad        = usesQuad    # 是否使用股四头肌
        self.angleThreshold  = angleThreshold  # 角度阈值
        self.times           = times       # 各阶段时间配置
        self.states          = states      # 运动状态序列

    def to_dict(self):
        """将运动对象转换为字典格式，便于存储到数据库"""
        dict = {}
        dict["category"]        = self.category
        dict["hasLeftAndRight"] = self.hasLeftAndRight
        dict["hasAngle"]        = self.hasAngle
        dict["usesCalf"]        = self.usesCalf
        dict["usesHamstring"]   = self.usesHamstring
        dict["usesQuad"]        = self.usesQuad
        dict["angleThreshold"]  = self.angleThreshold
        dict["times"]           = self.times
        dict["states"]          = self.states
        return dict

if __name__ == "__main__":
    # 运动类别常量定义
    STRETCH  = "Stretching"     # 拉伸运动
    STRENGTH = "Strengthening"  # 强化运动
    
    # 布尔值简写
    T = True   # 真
    F = False  # 假
    
    # 运动状态定义
    R = "Rest"   # 休息状态
    U = "Up"     # 上升状态
    H = "Hold"   # 保持状态
    D = "Down"   # 下降状态
    
    # 运动状态序列定义
    DOWN_FIRST = [R, D, H, U]  # 先下降的运动序列
    UP_FIRST   = [R, U, H, D]  # 先上升的运动序列
    
    # 预定义的运动列表（包含各种强化训练运动）
    exercises = [
        # 注释掉的运动类型（可根据需要启用）
        #Exercise("Standing Quadriceps Stretch", STRETCH,  F, T, F, F, T, 90),
        #Exercise("Supine Hamstring Stretch",    STRETCH,  F, T, F, T, F, 90),
        
        # 激活的运动类型配置
        Exercise("Half Squats",                 STRENGTH, T, T, T, T, T, 60,  [3, 2, 3, 2], DOWN_FIRST),
        Exercise("Squats",                      STRENGTH, T, T, T, T, T, 100, [3, 2, 3, 2], DOWN_FIRST),
        Exercise("Slow Squats",                 STRENGTH, T, T, T, T, T, 90,  [5, 5, 5, 5], DOWN_FIRST),
        Exercise("Staggered Squat",             STRENGTH, T, T, T, T, T, 80,  [3, 2, 3, 2], DOWN_FIRST),
        Exercise("Half Staggered Squat",        STRENGTH, T, T, T, T, T, 80,  [3, 2, 3, 2], DOWN_FIRST),
        Exercise("Hamstring Curls",             STRENGTH, F, T, F, T, T, 90,  [3, 2, 2, 2], UP_FIRST),
        Exercise("Calf Raises",                 STRENGTH, F, F, T, F, F, 180, [3, 2, 4, 2], UP_FIRST),
        
        # 更多可选的强化运动（当前注释状态）
        #Exercise("Leg Extensions",              STRENGTH, F, T, F, T, T),
        #Exercise("Straight Leg Raises",         STRENGTH, F, T, F, T, T),
        #Exercise("Prone Straight Leg Raises",   STRENGTH, F, T, F, T, T),
        #Exercise("Hip Abduction",               STRENGTH, F, F, F, F, F),
        #Exercise("Hip Adduction",               STRENGTH, F, F, F, F, F),
        #Exercise("Leg Presses",                 STRENGTH, F, T, F, T, T),
        
        Exercise("Lateral Lunges",              STRENGTH, T, F, T, T, T, 180, [3, 2, 4, 2], DOWN_FIRST),
        Exercise("Forward Lunges",              STRENGTH, T, T, T, T, T, 90,  [3, 2, 4, 2], DOWN_FIRST),
        Exercise("Reverse Lunges",              STRENGTH, T, T, T, T, T, 90,  [3, 2, 4, 2], DOWN_FIRST)
    ]
    
    # 设备类型名称列表
    device_names = ["Glove", "Knee Brace", "Tights"]
    
    # 设备传感器配置（所有设备类型共享相同的传感器配置）
    device_sensors = {
        "sensors": [
            "Time",  # 时间戳
            
            # 32个电阻通道（P0-P31）
            "P0", "P1", "P2", "P3", "P4", "P5", "P6", "P7", "P8", "P9", 
            "P10", "P11", "P12", "P13", "P14", "P15", "P16", "P17", "P18", "P19", 
            "P20", "P21", "P22", "P23", "P24", "P25", "P26", "P27", "P28", "P29", 
            "P30", "P31", 
            
            # 第一个IMU传感器的9轴数据（加速度计、陀螺仪、磁力计）
            "AX0", "AY0", "AZ0", "QW0", "QX0", "QY0", "QZ0", "GX0", "GY0", "GZ0", 
            
            # 第二个IMU传感器的9轴数据
            "AX1", "AY1", "AZ1", "QW1", "QX1", "QY1", "QZ1", "GX1", "GY1", "GZ1",
            
            # ECG心电图数据
            "ECG"
        ]
    }

    cred =  # Firebase认证凭证（需要在此处配置）
    
    # 删除数据库中所有现有的运动数据
    for exercise in db.collection('exercises').stream():
        exercise.reference.delete()

    # 创建批量操作对象，提高写入效率
    batch = db.batch()
    
    # 将上面定义的运动添加到数据库
    for exercise in exercises:
        doc_ref = db.collection('exercises').document(exercise.name)
        batch.set(doc_ref, exercise.to_dict())
    
    # 将设备类型信息添加到数据库
    for device_name in device_names:
        doc_ref = db.collection('deviceTypes').document(device_name)
        batch.set(doc_ref, device_sensors)
    
    # 提交批量操作，将所有更改写入数据库
    batch.commit()
