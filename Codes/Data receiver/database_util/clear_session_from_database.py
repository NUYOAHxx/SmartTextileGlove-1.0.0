import firebase_admin
from firebase_admin import credentials, firestore

# 用途：清除测试用户的所有会话数据
# 当测试用户的会话记录超过100条时，可以使用此脚本清空之前的会话记录
# 注意：此操作会永久删除用户的所有会话数据，请谨慎使用

# 初始化Firebase应用（如果尚未初始化）
if not firebase_admin._apps:
    cred = credentials.Certificate("path/to/your/serviceAccountKey.json")  # 替换为你的服务账户密钥文件路径
    firebase_admin.initialize_app(cred)

# 获取Firestore数据库实例
db = firestore.client()

if __name__ == "__main__":
    # 清空测试用户的所有会话数据
    # 用户ID: test@texavie.com (QgBMmY3gTTYthWoNF5SRYhwr7722)
    db.collection('users').document('QgBMmY3gTTYthWoNF5SRYhwr7722').set({
        'sessions': []
    }, merge=True)
    
    print("测试用户的会话数据已成功清空")
