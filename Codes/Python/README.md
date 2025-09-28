# 智能纺织手套手部运动预测系统 (Smart Textile Glove Hand Motion Prediction System)

本项目是一个基于Python和PyTorch实现的智能纺织手套手部运动预测系统。系统利用采集到的多通道传感器数据，通过一个双向长短期记忆网络（LSTM）来实时、动态地追踪和预测多关节手的姿态。该项目旨在复现论文 *Stretchable Smart Textile Gloves for Dynamic Tracking of Articulated Hands* 中的核心实验和算法。

## ✨ 功能特性 (Features)

- **先进的神经网络模型**: 采用基于PyTorch实现的双向LSTM模型，有效捕捉时间序列数据中的长期依赖关系。
- **多种验证策略**: 内置三种科学严谨的交叉验证方法，以全面评估模型的性能和泛化能力：
  - **被试内交叉验证 (Intra-subject Cross Validation)**
  - **被试间交叉验证 (Inter-subject Cross Validation)**
  - **自监督预训练 (Self-supervised Pretraining)**
- **丰富的数据增强技术**: 支持多种数据增强方法（如掩码、缩放、添加噪声），以提高模型的鲁棒性和泛化能力。
- **自动化评估与可视化**: 自动计算并保存均方根误差（RMSE）和决定系数（R2）等关键性能指标，并支持将预测结果与真实值进行可视化对比。
- **高度可配置**: 所有实验参数（如学习率、隐藏层大小、时间窗口等）均通过参数类进行统一管理，易于调整和扩展。
- **封装与可复用性**: 项目被组织成一个可安装的Python包，核心功能模块化，便于代码的维护和复用。

## 📂 项目结构 (Project Structure)

`Codes/Python/` 目录是本项目Python实现的核心，其结构如下：

```
Codes/Python/
├── Datasets/              # 存放所有实验用的原始数据集
│   ├── subject1/
│   │   ├── random1_l.csv
│   │   └── ...
│   └── ...
├── Script/                # 存放核心执行脚本和工具模块
│   ├── main.py            # 📍 程序主入口，负责运行所有实验流程
│   └── utils.py           # 🛠️ 核心工具包，包含模型定义、数据处理、训练评估等功能
├── build/                 # Python包构建时生成的临时目录
├── dist/                  # Python包的发布文件存放目录
├── SmartTextileGlove.egg-info/ # Python包的元数据信息
├── README.md              # 📖 项目说明文档 (本文档)
├── requirements.txt       # 📦 项目的第三方库依赖列表
└── setup.py               # 📜 项目打包和安装的配置文件
```

**关键文件说明:**

- **`main.py`**: 整个项目的启动器。它负责读取配置、加载数据，并依次执行被试内、被试间和自监督学习三种模式下的模型训练和评估。
- **`utils.py`**: 功能的核心库。几乎所有的具体实现都在此文件中，包括`LSTM`模型类、`preparedata`数据处理函数、`train`训练函数、`eval`评估函数以及参数管理的`parameters`类等。
- **`setup.py`**: 定义了项目的元数据和依赖，允许你通过`pip`将整个项目安装为本地的一个Python包，方便管理。
- **`Datasets/`**: 包含了5个被试者在左右手上进行的随机动作数据，是模型训练和评估的基础。

## 🚀 环境设置与安装 (Setup and Installation)

为了成功运行本项目，建议您在一个独立的虚拟环境中进行安装。

1.  **创建并激活虚拟环境** (推荐使用 Conda 或 venv):
    ```bash
    # 使用 Conda
    conda create -n smartglove python=3.9
    conda activate smartglove

    # 或者使用 venv
    python -m venv smartglove_env
    source smartglove_env/bin/activate  # on Windows use `smartglove_env\Scripts\activate`
    ```

2.  **克隆项目仓库**:
    ```bash
    git clone https://github.com/arvintashakori/SmartTextileGlove.git
    cd SmartTextileGlove/Codes/Python
    ```

3.  **安装项目及依赖**:
    运行以下命令来安装所有必需的Python库。`-e`参数表示以“可编辑”模式安装，这意味着您对源代码的任何修改都会立即生效，非常适合开发和调试。
    ```bash
    pip install -e .
    ```
    此命令会自动读取 `requirements.txt` 和 `setup.py` 文件来完成安装。

## 🏃‍ 运行指南 (Usage)

所有安装步骤完成后，您可以直接运行主脚本来复现论文中的实验结果。

1.  **进入脚本目录**:
    ```bash
    cd Script
    ```

2.  **执行主程序**:
    ```bash
    python main.py
    ```

程序开始运行后，它将按顺序执行三种交叉验证策略。训练过程中的损失等信息会打印在控制台。

运行结束后，`Script` 目录下会自动创建一个名为 `Results/` 的新目录，其中包含了所有实验的详细评估结果（R2 和 RMSE 指标），这些结果以 `.csv` 格式保存，方便您进行后续的分析和绘图。

## 🧠 核心逻辑解析 (Core Logic Explained)

本项目通过三种不同的实验设置来验证模型的有效性：

1.  **同一被试内交叉验证 (Intra-subject Cross Validation)**:
    - **目的**: 评估模型在同一个用户身上的表现。
    - **方法**: 对每个被试，使用其5次试验中的4次作为训练集，剩下1次作为测试集，并重复5次，确保每次试验都作为测试集出现一次。

2.  **不同被试间交叉验证 (Inter-subject Cross Validation)**:
    - **目的**: 评估模型的泛化能力，即模型在从未见过的用户身上的表现。
    - **方法**: 采用“留一法”，每次选择一个被试的所有数据作为测试集，其余所有被试的数据作为训练集。

3.  **自监督预训练 (Self-supervised Pretraining)**:
    - **目的**: 探索如何通过数据增强技术在有限的标签数据上提升模型性能。
    - **方法**: 首先，对原始训练数据应用多种增强变换（增强、掩码、缩放、加噪声）来创建一个更大的、多样化的数据集，并在此数据集上对模型进行预训练。然后，再使用原始的、未经增强的训练数据对模型进行微调。最后，在测试集上评估模型的性能，并与未使用预训练的模型进行对比。

## 📦 依赖库 (Dependencies)

本项目依赖于以下Python库，它们会在安装步骤中通过`pip install -e .`自动安装：

```
matplotlib==3.2.0
numpy==1.23.4
pandas==1.2.4
scikit_learn==1.1.3
seaborn==0.11.1
torch==1.9.1+cu102
```
