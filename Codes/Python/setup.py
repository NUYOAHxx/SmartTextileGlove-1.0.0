"""
程序用途：SmartTextileGlove 项目安装配置文件
本文件用于配置Python包的安装设置，包括项目名称、版本、依赖项等信息。
通过setuptools自动从requirements.txt文件读取依赖包，并设置Python版本要求。
"""

from io import open
from os import path
from setuptools import find_packages, setup

here = path.abspath(path.dirname(__file__))

# 获取依赖项函数：从requirements.txt文件中读取依赖包列表
def requirements(): # get requirements from requirements.txt
    list_requirements = []
    requirements_path = path.join(here, 'requirements.txt')
    with open(requirements_path) as f:
        for line in f:
            list_requirements.append(line.rstrip())
    return list_requirements

# 项目配置设置
setup(
      name='SmartTextileGlove',  # 项目名称
      version='1.0.0',  # 版本号
      description='SmartTextileGlove: Stretchable Smart Textile Gloves for Dynamic Tracking of Articulated Hands',  # 项目描述
      url='https://github.com/arvintashakori/SmartTextileGlove/',  # 项目仓库地址
      author='Arvin Tashakori',  # 作者
      license='All rights reserved for Arvin Tashakori 2022-2023',  # 许可证
      author_email='arvin@ece.ubc.ca',  # 作者邮箱
      packages=find_packages(exclude=['']),  # 包含的包，排除空目录
      python_requires='>=3.9',  # 最低Python版本要求
      install_requires=requirements()  # 安装依赖项
)
