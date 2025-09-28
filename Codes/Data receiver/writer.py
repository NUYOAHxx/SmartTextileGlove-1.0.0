import firebase_admin
from firebase_admin import credentials, firestore
import sys
import csv
from dateutil.parser import parse


if __name__ == "__main__":
    # 连接到 Firestore 数据库
    # 注意：这里需要替换为实际的凭证文件路径
    cred = credentials.Certificate('')
    # 初始化 Firebase 应用
    # 注意：这里需要替换为实际的项目 ID
    firebase_admin.initialize_app(cred, {
        '' : ''
    })
    # 创建 Firestore 数据库客户端
    db = firestore.client()

    # 定义 ADC 传感器列表，包括时间和压力传感器 P0-P31
    # 这些传感器通常记录模拟信号数据，需要转换为浮点数
    ADC_SENSORS = ['Time', 'P0', 'P1', 'P2', 'P3', 'P4', 'P5', 'P6', 'P7', 'P8', 'P9', 'P10',
    'P11', 'P12', 'P13', 'P14', 'P15', 'P16', 'P17', 'P18', 'P19', 'P20',
    'P21', 'P22', 'P23', 'P24', 'P25', 'P26', 'P27', 'P28', 'P29', 'P30', 'P31']
    
    # 定义 BNO 传感器列表，包括各种运动和生理传感器
    # 这些传感器通常记录整数值数据，如加速度计、陀螺仪等
    BNO_SENSORS = ['ECG', 'AX', 'AY', 'AZ', 'QW', 'QX', 'QY', 'QZ', 'GX', 'GY', 'GZ', 'CS', 'CA', 'CG', 'CM']

    # 获取命令行参数：CSV 文件名、用户邮箱等
    # 如果没有提供文件名，打印错误信息（注意：原代码中这里有逻辑错误，应使用 sys.exit()）
    file_name = sys.argv[1] if len(sys.argv) > 1 else (print('Error: No file name provided') or sys.exit(1))
    
    # 获取用户邮箱，如果未提供则使用默认测试邮箱
    user_email  = sys.argv[2] if len(sys.argv) > 2 else 'test@-----.com'
    
    # 设备 ID、运动 ID 和会话 ID 的默认值
    # 注意：这些值在实际使用中应从用户输入或配置文件中获取，而不是硬编码
    device_id   = 'A-B-C-D-E'
    movement_id = '12345678'
    session_id  = '87654321'

    # 读取 CSV 文件并转置数据
    # 首先按列读取 CSV 文件的所有行
    data_by_col = []
    with open(file_name, newline='', encoding='utf-8') as csvfile:  # 指定编码以避免潜在的编码问题
        data_reader = csv.reader(csvfile)
        for row in data_reader:
            data_by_col.append(row)
    
    # 转置数据结构：从按列组织转换为按行组织
    # 这样，每一行代表一个传感器的数据，第一列是传感器 ID，其余列是时间序列值
    data_by_row = [list(i) for i in zip(*data_by_col)]

    # 使用批处理操作原子性地向数据库添加所有传感器数据
    # 这确保了数据的一致性，即使在网络中断时也不会部分写入
    batch = db.batch()
    
    # 查找用户文档并更新会话数组
    # 注意：假设只有一个匹配的用户，如果有多个可能需要处理
    user_query = db.collection('users').where('email', '==', user_email).get()
    if not user_query:
        print(f'Error: No user found with email {user_email}')
        sys.exit(1)
    user_ref = user_query[0].reference
    # 使用 ArrayUnion 添加新会话 ID 到用户的 sessions 数组，避免重复
    batch.update(user_ref, {'sessions': firestore.ArrayUnion([session_id])})

    # 遍历转置后的数据行，为每个传感器创建数据库文档
    for row in data_by_row:
        # 第一列是传感器 ID
        sensor_id = row[0]
        
        # 为每个传感器文档准备基本字段
        data_doc = {
            'deviceId': device_id,      # 设备标识符
            'movementId': movement_id,  # 运动标识符
            'sensorId': sensor_id,      # 传感器标识符
            'sessionId': session_id     # 会话标识符
        }
        
        # 根据传感器类型处理值列表的不同数据格式
        # Time 传感器：解析时间戳字符串为 datetime 对象
        if sensor_id == 'Time':
            try:
                data_doc['values'] = [parse(timestamp) for timestamp in row[1:]]
            except ValueError as e:
                print(f'Error parsing timestamp for sensor {sensor_id}: {e}')
                continue
        # ADC 传感器：转换为浮点数（压力/模拟传感器）
        elif sensor_id in ADC_SENSORS:
            try:
                data_doc['values'] = [float(elem) for elem in row[1:]]
            except ValueError as e:
                print(f'Error converting ADC sensor {sensor_id} values: {e}')
                continue
        # BNO 传感器：转换为整数（数字传感器如 IMU）
        elif sensor_id in BNO_SENSORS:
            try:
                data_doc['values'] = [int(elem) for elem in row[1:]]
            except ValueError as e:
                print(f'Error converting BNO sensor {sensor_id} values: {e}')
                continue
        else:
            # 如果是未知传感器类型，跳过或记录警告
            print(f'Warning: Unknown sensor type {sensor_id}, skipping')
            continue
        
        # 为该传感器创建文档引用，使用 session_id + sensor_id 作为文档 ID 确保唯一性
        data_ref = db.collection('data_by_sensor').document(session_id + sensor_id)
        
        # 只有当成功解析值时才设置文档
        if 'values' in data_doc:
            batch.set(data_ref, data_doc)

    # 提交批处理操作，将所有更改原子地应用到数据库
    try:
        batch.commit()
        print(f'Successfully added data from csv with sessionId:{session_id} deviceId:{device_id} movementId:{movement_id} to user with email:{user_email}')
    except Exception as e:
        print(f'Error committing batch to database: {e}')
        sys.exit(1)
