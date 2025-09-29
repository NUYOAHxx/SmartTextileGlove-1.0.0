"""
数据接收与导出程序
用途：从Firestore数据库读取用户设备传感器数据，导出为CSV文件并生成可视化图表
主要功能：
1. 连接Firestore数据库
2. 根据用户邮箱和设备类型查询数据
3. 选择会话并导出传感器数据
4. 生成数据可视化图表
"""

import firebase_admin
from firebase_admin import credentials, firestore
import sys
import csv
import re
import matplotlib
import matplotlib.pyplot as plt
from matplotlib.pyplot import figure
import pandas as pd

if __name__ == "__main__":
    # 连接到Firestore数据库
    cred = credentials.Certificate("")
    firebase_admin.initialize_app(cred, {
        "" : ""
    })
    db = firestore.client()

    # 设备类型必须由用户指定，例如：knee_brace
    device_type = sys.argv[1] if len(sys.argv) > 1 else ""
    if not device_type:
        print("Error: No device provided")
        sys.exit()

    # 获取用户邮箱
    user_email = sys.argv[2] if len(sys.argv) > 2 else ""
    if not user_email:
        print("Error: No email provided")
        sys.exit()

    # 根据邮箱查找用户
    user_doc = db.collection("users").where("email", "==", user_email).get()
    if len(user_doc) == 0:
        print("Error: No user with given email")
        sys.exit()

    # 查找用户的会话ID
    sessions = user_doc[0].to_dict()["sessions"]
    if len(sessions) == 0:
        print("Error: No sessions associated with given account")
        sys.exit()

    # 查找用户注册的设备
    user_devices = user_doc[0].to_dict()["devices"]
    if len(user_devices) == 0:
        print("Error: No devices registered with given user")
        sys.exit()

    # 显示可供选择的会话
    i = 0
    print("Select session to export:")
    for session in sessions:
        print(f"{i}: {session['sessionId']} Timestamp: {session['timestamp'].astimezone()}")
        i += 1

    # 用户选择一个或多个会话进行导出
    input_valid = False
    selections = []
    while not input_valid:
        selection = input()
        # 范围选择，例如：0-2（包含起始和结束值）
        if "-" in selection:
            indices = selection.replace(" ", "").split("-")
            indices = list(map(int, indices))
            if indices[1] < indices[0]:
                print("Error: Enter a valid range")
            selections = []
            for i in range(int(indices[0]), int(indices[1]) + 1):
                selections.append(str(i))
        # 逗号分隔选择，例如：0, 1, 2
        elif "," in selection:
            selections = selection.replace(" ", "").split(",")
        # 单个值选择，例如：0
        else:
            selections = [selection.replace(" ", "")]

        valid_inputs = 0
        for selection in selections:
            if selection.isdigit() and int(selection) in range(len(sessions)):
                valid_inputs += 1
        if len(selections) == 0:
            print("Enter a valid range")
        elif valid_inputs == len(selections):
            input_valid = True
        else:
            print("Error: Enter a valid session index")

    # 获取用户设备的左右映射关系
    device_side_mapping = user_doc[0].to_dict()["devices"]
    if len(device_side_mapping) == 0:
        print("Error: No devices registered to user")

    # 用于修复数据库中数据错误的正则表达式
    # TODO: 修复数据库后移除此项
    bad_sensor_id_re = re.compile("P\w*O")

    """
    开始读取每个会话的数据并存储在字典中，键=sensorID，值=每个传感器的数据
    为每个设备（左和右）创建此字典并插入到data_by_devices数组中
    字典确保我们可以将后续数据箱的数据追加到同一个传感器，而不是覆盖它
    
    以下是该数组的示例：
    [
        { "Time": [], "P1": [], ... },
        { "Time": [], "P1": [], ... }
    ]
    
    设备和运动ID也收集在各自的数组中，用于后续生成CSV文件名
    """

    device_ids = []  # 存储设备ID
    movement_ids = []  # 存储运动ID
    data_by_devices = []  # 存储每个设备的数据字典
    for selection in selections:
        # 按binId顺序读取传感器数据
        for document in db.collection("data_by_sensor").where("sessionId", "==", sessions[int(selection)]["sessionId"]).order_by("binId").stream():
            doc_dict = document.to_dict()

            # 如果是新设备，将ID添加到device_ids数组并在data_by_devices数组中追加新字典
            device_id = doc_dict["deviceId"]
            if device_id not in device_ids:
                device_ids.append(device_id)
                data_by_devices.append(dict())
                movement_ids.append("")

            device_index = device_ids.index(device_id)
            
            # 如果是新运动，将ID添加到movement_ids数组
            movement_id = doc_dict["movementId"]
            if movement_id not in movement_ids[device_index]:
                movement_ids[device_index] = movement_id

            # 将特定出现的大写O替换为0
            # TODO: 修复数据库后移除此项
            sensor_id = doc_dict["sensorId"]
            if bad_sensor_id_re.match(sensor_id):
                sensor_id = sensor_id.replace("O", "0")
            
            # 选择当前设备的字典
            data_by_sensor = data_by_devices[device_index]

            if sensor_id == "Time":
                data_by_sensor[sensor_id] = [time.astimezone() for time in doc_dict["values"]]

            if sensor_id in data_by_sensor.keys():
                data_by_sensor[sensor_id].extend(doc_dict["values"])
            else:
                data_by_sensor[sensor_id] = doc_dict["values"]

        if data_by_devices == []:
            print("No data for this session" + " Session Index: " + selection)

        # 为每个设备生成CSV文件和图表
        for i in range(len(data_by_devices)):
            # 获取必要的ID和名称，生成CSV文件名
            device_id = device_ids[i]
            movement_id = movement_ids[i]
            current_session = sessions[int(selection)]
            session_id = current_session["sessionId"]

            file_name = data_by_devices[0]["Time"][0].strftime("%m-%d-%Y-%I-%M-%p") + "-"

            if device_id in device_side_mapping:
                file_name += device_side_mapping[device_id] + "-"
                side = device_side_mapping[device_id]

            # 获取会话中的运动数据
            movements = db.collection("sessions").document(session_id).get().to_dict()["movements"]
            movement_data = dict()
            for movement in movements:
                movement_data[movement["name"]] = movement["startTime"].astimezone()

            # 获取设备信息
            device = db.collection("devices").document(device_id).get()

            file_name += device_type + "-" + device_id + "-" + session_id + ".csv"
            file_name = file_name.replace(" ", "")

            """
            现在遍历当前设备字典中的条目并创建2D数组
            为确保正确的顺序，我们首先获取每个设备下的传感器列表
            然后对于此有序列表中的每个传感器，我们获取字典中对应的值并将其附加到2D数组中

            以下是此2D数组的示例：
            [
                [<Time的第1个条目>, <Time的第2个条目>, ...]
                [<P1的第1个条目>, <P1的第2个条目>, ...]
                [<P2的第1个条目>, <P2的第2个条目>, ...]
            ]
            
            然后可以使用zip()函数转置此矩阵以创建CSV文件
            """

            sensors = device.to_dict()["sensors"] if device.exists else []
            if len(sensors) == 0:
                print("No sensors found!")
            
            device_data = data_by_devices[i]
            sensor_data_mat = []

            for sensor in sensors:
                sensor_data_mat.append(device_data[sensor])

            rows = zip(*sensor_data_mat)

            # 写入CSV文件
            with open(file_name, "w", newline="") as f:
                writer = csv.writer(f)
                writer.writerow(sensors)
                writer.writerows(rows)

            print(f"File successfully created for index:{selection} deviceId:{device_id} deviceType:{device_type} sessionId:{session_id} movementId:{movement_id}")

            # 创建图表
            figure(figsize=(20, 10), dpi=80)
            data = pd.read_csv(file_name)
            start = data_by_sensor["Time"][0]
            labels = pd.read_csv(f'labels/labels_{device_type}.csv')

            plot_sensor = labels['plot_sensor'].tolist()
            label_name = labels['label_name'].tolist()
            color = labels['color'].tolist()
            marker = labels['marker'].tolist()
            linestyle = labels['line_style'].tolist()

            for i in range(len(plot_sensor)):
                plt.plot(data[plot_sensor[i]], label=label_name[i], color=color[i], marker=marker[i], linestyle=linestyle[i])

            plt.title(f"Session_{selection}_{device_type}_{side}", fontsize=18)
            plt.legend(bbox_to_anchor=(1.02,1.15),fontsize=18)
            plt.xlabel('time (20 unit = 1 second)', fontsize=18)
            plt.ylabel('Actual sensor value', fontsize=18)

            for mvmt in movement_data.keys():
                section = float((movement_data[mvmt] - start).total_seconds()) * 20
                if section < 0:
                    section = 0
                plt.axvline(x = section, color = 'b')
                plt.text(section+5, 2500, mvmt)

            plt.savefig(f"{user_email}_Session_{selection}_{device_type}_{side}.png")
            plt.legend()
            plt.show()
            plt.close()

        device_ids = []
        movement_ids = []
        data_by_devices = []
