import firebase_admin   
from firebase_admin import credentials, firestore

# 用途：用于测试目的，将设备添加到用户账户
# 注意：datagrapher应用/主板测试文档中的MAC地址字节序与iOS应用/nRF Connect中的字节序是相反的

# 初始化Firebase Firestore数据库连接
db = firestore.client()

# 定义不同测试设备的MAC地址和对应的位置（左/右）
knee_braces = {"D785906065CE": "Left", "EC4DA42ADC7D": "Right"} # 设备9和20
test_boards = {"D48151545096": "Left", "DD4CBE2A8942": "Right"} # 设备1和11
test_test_boards = {"ECD88583253E": "Left", "EDE21D862714": "Right"} # 设备18和7
arvin = {"F887AA9A0BE6": "Left"} # 设备17
sixtwelve = {"EADC89431BB9": "Left", "F639DA0C882C": "Right"} # 设备6和12
eighteen = {"ECD88583253E": "Right"} # 设备18（右）

# 用户ID注释：
# cli@texavie.com  tpBlXmZqDDWcgg8Cr7ZRp6WNQhz2
# test@texavie.com QgBMmY3gTTYthWoNF5SRYhwr7722

# 将sixtwelve设备集合添加到测试用户账户中（使用merge=True保留其他字段）
db.collection('users').document('QgBMmY3gTTYthWoNF5SRYhwr7722').set({
    'devices': sixtwelve
}, merge=True)
