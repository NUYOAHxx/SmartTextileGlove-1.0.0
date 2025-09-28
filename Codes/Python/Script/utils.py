"""
本文件为手部运动预测模型的工具模块，使用LSTM网络基于传感器数据预测手部关节位置。
包含早停机制、数据预处理、模型训练、评估和可视化功能。
"""

import torch
import os
import math
import torch.nn as nn
import pandas as pd
import numpy as np
import seaborn as sns
from sklearn.preprocessing import MinMaxScaler
from sklearn.metrics import mean_squared_error
from sklearn.metrics import r2_score
import matplotlib.pyplot as plt
from itertools import combinations
import random

class EarlyStopping:
    """早停机制：如果验证损失在指定耐心值后没有改善，则停止训练。"""

    def __init__(self, patience=7, verbose=False, delta=0, path='checkpoint.pt', trace_func=print):
        """
        Args:
            patience (int): 验证损失改善后等待的轮数。默认: 7
            verbose (bool): 如果为True，则在每次验证损失改善时打印消息。默认: False
            delta (float): 监测量的最小变化以被视为改善。默认: 0
            path (str): 保存检查点的路径。默认: 'checkpoint.pt'
            trace_func (function): 跟踪打印函数。默认: print
        """
        self.patience = patience
        self.verbose = verbose
        self.counter = 0
        self.best_score = None
        self.early_stop = False
        self.val_loss_min = np.inf
        self.delta = delta
        self.path = path
        self.trace_func = trace_func

    def __call__(self, val_loss, model):

        score = -val_loss

        if self.best_score is None:
            self.best_score = score
            self.save_checkpoint(val_loss, model)
        elif score < self.best_score + self.delta and score < 0:
            self.counter += 1
            self.trace_func(
                f'EarlyStopping counter: {self.counter} out of {self.patience}')
            if self.counter >= self.patience:
                self.early_stop = True
        elif score < 0:
            self.best_score = score
            self.save_checkpoint(val_loss, model)
            self.counter = 0
        else:
            self.counter += 1
            self.trace_func(
                f'EarlyStopping counter: {self.counter} out of {self.patience}')
            if self.counter >= self.patience:
                self.early_stop = True

    def save_checkpoint(self, val_loss, model):
        '''当验证损失降低时保存模型。'''
        if self.verbose:
            self.trace_func(
                f'Validation loss decreased ({self.val_loss_min:.6f} --> {val_loss:.6f}).  Saving model ...')
        torch.save(model.state_dict(), self.path)
        self.val_loss_min = val_loss

class parameters:
    def __init__(self):
        # 输出特征：手部关节位置坐标
        self.output = ['PinkyMCPY', 'PinkyMCPZ',
                       'PinkyPIPZ',
                       'PinkyDIPZ',
                       'RingMCPY', 'RingMCPZ',
                       'RingPIPZ',
                       'RingDIPZ',
                       'MiddleMCPY', 'MiddleMCPZ',
                       'MiddlePIPZ',
                       'MiddleDIPZ',
                       'IndexMCPY', 'IndexMCPZ',
                       'IndexPIPZ',
                       'IndexDIPZ',
                       'ThumbsCMCY', 'ThumbsCMCZ',
                       'ThumbsMCPY', 'ThumbsMCPZ',
                       'ThumbsIPZ',
                       'HandX', 'HandY', 'HandZ', 'HandW']
        # 输入特征：传感器数据
        self.input = ['Sensor1', 'Sensor2', 'Sensor3', 'Sensor4', 'Sensor5',
                      'Sensor6', 'Sensor7', 'Sensor8', 'Sensor9', 'Sensor10',
                      'Sensor11', 'Sensor12', 'Sensor13', 'Sensor14', 'Sensor15',
                      'Sensor16', 'Sensor17', 'Sensor18', 'Sensor19', 'Sensor20',
                      'Sensor21', 'Sensor22', 'Sensor23', 'Sensor24', 'Sensor25',
                      'IMU1', 'IMU2', 'IMU3', 'IMU4']
        self.outputnames = []
        # 设备选择：优先使用GPU
        self.device = torch.device("cuda" if torch.cuda.is_available() else "cpu")
        # 数据集文件路径：左右手5个受试者的随机运动数据
        self.list_of_excersices = [[["Codes/Python/Datasets/subject1/random1_l.csv",
                                    "Codes/Python/Datasets/subject1/random2_l.csv",
                                    "Codes/Python/Datasets/subject1/random3_l.csv",
                                    "Codes/Python/Datasets/subject1/random4_l.csv",
                                    "Codes/Python/Datasets/subject1/random5_l.csv"],
                                   ["Codes/Python/Datasets/subject2/random1_l.csv",
                                    "Codes/Python/Datasets/subject2/random2_l.csv",
                                    "Codes/Python/Datasets/subject2/random3_l.csv",
                                    "Codes/Python/Datasets/subject2/random4_l.csv",
                                    "Codes/Python/Datasets/subject2/random5_l.csv"],
                                   ["Codes/Python/Datasets/subject3/random1_l.csv",
                                    "Codes/Python/Datasets/subject3/random2_l.csv",
                                    "Codes/Python/Datasets/subject3/random3_l.csv",
                                    "Codes/Python/Datasets/subject3/random4_l.csv",
                                    "Codes/Python/Datasets/subject3/random5_l.csv"],
                                   ["Codes/Python/Datasets/subject4/random1_l.csv",
                                    "Codes/Python/Datasets/subject4/random2_l.csv",
                                    "Codes/Python/Datasets/subject4/random3_l.csv",
                                    "Codes/Python/Datasets/subject4/random4_l.csv",
                                    "Codes/Python/Datasets/subject4/random5_l.csv"],
                                   ["Codes/Python/Datasets/subject5/random1_l.csv",
                                    "Codes/Python/Datasets/subject5/random2_l.csv",
                                    "Codes/Python/Datasets/subject5/random3_l.csv",
                                    "Codes/Python/Datasets/subject5/random4_l.csv",
                                    "Codes/Python/Datasets/subject5/random5_l.csv"]],
                                  [["Codes/Python/Datasets/subject1/random1_r.csv",
                                    "Codes/Python/Datasets/subject1/random2_r.csv",
                                    "Codes/Python/Datasets/subject1/random3_r.csv",
                                    "Codes/Python/Datasets/subject1/random4_r.csv",
                                    "Codes/Python/Datasets/subject1/random5_r.csv"],
                                   ["Codes/Python/Datasets/subject2/random1_r.csv",
                                    "Codes/Python/Datasets/subject2/random2_r.csv",
                                    "Codes/Python/Datasets/subject2/random3_r.csv",
                                    "Codes/Python/Datasets/subject2/random4_r.csv",
                                    "Codes/Python/Datasets/subject2/random5_r.csv"],
                                   ["Codes/Python/Datasets/subject3/random1_r.csv",
                                    "Codes/Python/Datasets/subject3/random2_r.csv",
                                    "Codes/Python/Datasets/subject3/random3_r.csv",
                                    "Codes/Python/Datasets/subject3/random4_r.csv",
                                    "Codes/Python/Datasets/subject3/random5_r.csv"],
                                   ["Codes/Python/Datasets/subject4/random1_r.csv",
                                    "Codes/Python/Datasets/subject4/random2_r.csv",
                                    "Codes/Python/Datasets/subject4/random3_r.csv",
                                    "Codes/Python/Datasets/subject4/random4_r.csv",
                                    "Codes/Python/Datasets/subject4/random5_r.csv"],
                                   ["Codes/Python/Datasets/subject5/random1_r.csv",
                                    "Codes/Python/Datasets/subject5/random2_r.csv",
                                    "Codes/Python/Datasets/subject5/random3_r.csv",
                                    "Codes/Python/Datasets/subject5/random4_r.csv",
                                    "Codes/Python/Datasets/subject5/random5_r.csv"]]]
        self.randomseed = 42  # 随机种子
        self.number_of_output = len(self.output)  # 输出维度
        self.number_of_input = len(self.input)  # 输入维度
        self.train_window = 100  # 时间窗口长度
        self.learning_rate = 0.0001  # 学习率
        self.number_of_hidden_layer = 20  # 隐藏层神经元数量
        self.lstm_layer = 1  # LSTM层数
        self.patience = 10  # 早停耐心值
        self.epochs = 100  # 训练轮数
        self.plot = True  # 是否绘图
        self.mu = 0  # 噪声均值
        self.sigma = 10  # 噪声标准差
        self.minSelectedSensors = 1  # 最小选择传感器数量
        self.maxSelectedSensors = 10  # 最大选择传感器数量
        self.minSensorScale = 0.5  # 最小传感器缩放比例
        self.maxSensorScale = 2.5  # 最大传感器缩放比例

def rmse_loss(output, target):
    """计算RMSE损失（均方根误差）"""
    loss_fn = nn.MSELoss()
    RMSE_loss = torch.sqrt(loss_fn(output, target))
    return RMSE_loss

def create_inout_sequences(data, label, seq_length):
    """创建输入输出序列，用于时间序列预测"""
    inout_seq = []
    for i in range(len(data)-seq_length-1):
        train_seq = data[i:(i+seq_length)]
        train_label = label[i+seq_length-1:i+seq_length]
        inout_seq.append((train_seq, train_label))
    return inout_seq

def r2_loss(output, target):
    """计算R²分数（决定系数）"""
    target_mean = torch.mean(target)
    ss_tot = torch.sum((target - target_mean) ** 2)
    ss_res = torch.sum((target - output) ** 2)
    r2 = 1 - ss_res / ss_tot
    return r2

def rmse(actual, predicted):
    """计算每个输出维度的RMSE和总体RMSE"""
    params = parameters()
    results = []
    for i in range(params.number_of_output):
        MSE = mean_squared_error(actual[:, i], predicted[:, i])
        results.append(math.sqrt(MSE))
    MSE = mean_squared_error(actual, predicted)
    results.append(math.sqrt(MSE))
    return results

def r2(actual, predicted):
    """计算每个输出维度的R²分数和加权总体R²分数"""
    params = parameters()
    results = []
    for i in range(params.number_of_output):
        R2 = r2_score(actual[:, i], predicted[:, i])
        results.append(R2)
    R2 = r2_score(actual, predicted, multioutput='variance_weighted')
    #R2= r2_loss(torch.FloatTensor(predicted), torch.FloatTensor(actual))
    results.append(R2)
    return results


def preparedata(which, params, augmented = False, masked = False, scaled = False, noisy = False):
    """准备数据：读取CSV，处理缺失值，数据增强，归一化，创建时间序列"""
    # 读取CSV文件，解析时间列
    all_data = pd.read_csv(which, parse_dates=['Time'])
    all_data = all_data.fillna(all_data.mean())  # 填充缺失值
    labels = all_data[params.output]  # 提取输出标签
    data = all_data[params.input]  # 提取输入特征

    if augmented == True:
        """数据增强：同时应用掩码、缩放和噪声变换"""
        for k in range(params.minSelectedSensors, params.maxSelectedSensors):  # 选择要变换的传感器数量
            selected = list(combinations(params.input, k + 1))
            total_init = 0
            total = []
            for sel in selected:
                    # 掩码传感器
                masked_dataset = data.copy()
                masked_dataset[np.array(sel)] *= 0
                if total_init == 0:
                    total_init = 1
                    total = masked_dataset.copy()
                else:
                    total.append(masked_dataset)

                # 缩放传感器
                scaled_dataset = data.copy()
                scaled_dataset[np.array(sel)] *= random.uniform(params.minSensorScale, params.maxSensorScale)
                total.append(scaled_dataset)

                # 添加噪声传感器
                noisy_dataset = data.copy()
                noise = np.random.normal(params.mu, params.sigma, [data.shape[0], k + 1])
                noisy_dataset[np.array(sel)] += noise
                total.append(noisy_dataset)
        # 将列表转换为DataFrame
        if isinstance(total, list):
            data = pd.concat(total, ignore_index=True)
        else:
            data = total.copy()

    if masked == True:
        """掩码数据增强：随机将传感器数据置零"""
        for k in range(params.minSelectedSensors, params.maxSelectedSensors):  # 选择要变换的传感器数量
            selected = list(combinations(params.input, k + 1))
            total = []
            total_init = 0
            for sel in selected:
                # 掩码传感器
                masked_dataset = data.copy()
                masked_dataset[np.array(sel)] = 0
                if total_init == 0:
                    total_init =1
                    total = masked_dataset.copy()
                else:
                    total.append(masked_dataset)
        # 将列表转换为DataFrame
        if isinstance(total, list):
            data = pd.concat(total, ignore_index=True)
        else:
            data = total.copy()

    if scaled == True:
        """缩放数据增强：随机缩放传感器数据"""
        for k in range(params.minSelectedSensors, params.maxSelectedSensors):  # 选择要变换的传感器数量
            selected = list(combinations(params.input, k + 1))
            total = []
            total_init = 0
            for sel in selected:
                # 缩放传感器
                scaled_dataset = data.copy()
                scaled_dataset[np.array(sel)] *= random.uniform(params.minSensorScale, params.maxSensorScale)
                if total_init == 0:
                    total_init = 1
                    total = scaled_dataset.copy()
                total.append(scaled_dataset)
        # 将列表转换为DataFrame
        if isinstance(total, list):
            data = pd.concat(total, ignore_index=True)
        else:
            data = total.copy()

    if noisy == True:
        """噪声数据增强：向传感器数据添加高斯噪声"""
        for k in range(params.minSelectedSensors, params.maxSelectedSensors):  # 选择要变换的传感器数量
            selected = list(combinations(params.input, k + 1))
            total = []
            total_init = 0
            for sel in selected:
                # 添加噪声传感器
                noisy_dataset = data.copy()
                noise = np.random.normal(params.mu, params.sigma, [data.shape[0], k + 1])
                noisy_dataset[np.array(sel)] += noise
                if total_init == 0:
                    total_init = 1
                    total = noisy_dataset.copy()
                else:
                    total.append(noisy_dataset)
        # 将列表转换为DataFrame
        if isinstance(total, list):
            data = pd.concat(total, ignore_index=True)
        else:
            data = total.copy()

    data = data.values.astype(float)  # 转换为浮点数数组

    # 数据归一化到[-1, 1]
    scaler_data = MinMaxScaler(feature_range=(-1, 1))
    data_normalized = scaler_data.fit_transform(data)
    data_normalized = torch.FloatTensor(data_normalized)

    scaler_label = MinMaxScaler(feature_range=(-1, 1))
    labels_normalized = scaler_label.fit_transform(labels)
    labels = torch.FloatTensor(labels_normalized)

    # 创建输入输出序列
    data_inout_seq = create_inout_sequences(
        data_normalized, labels, params.train_window)

    return data_inout_seq

def plot(actual, predicted, params, type, name):
    """绘制预测结果：散点图或时间序列图"""
    if type == 'scatter':
        # 散点图：实际值 vs 预测值
        for i in range(params.number_of_output):
            fig = plt.figure(figsize=(20, 10))
            p = sns.relplot(x=actual[:, i], y=predicted[:, i])
            plt.title(params.output[i])
            p.set(xlabel='实际值', ylabel='预测值')
            plt.savefig(name + "_" + params.output[i] + "_" + type + ".pdf")
            plt.show(block=False)
    if type == 'time':
        # 时间序列图
        for i in range(params.number_of_output):

            fig = plt.figure(figsize=(20, 10))
            sns.lineplot(data=actual[:, i])
            sns.lineplot(data=predicted[:, i])
            fig.legend(labels=['实际值', '预测值'])
            plt.title(params.output[i])
            plt.savefig(name+"_"+params.output[i]+"_"+type+".pdf")
            plt.show(block=False)
    

def train(data, model, device, params, optimizer, loss_function, valid, patience):
    """训练LSTM模型，包含早停机制和验证"""
    # 跟踪训练损失
    train_losses = []
    # 跟踪验证损失
    valid_losses = []
    # 跟踪每个epoch的平均训练损失
    avg_train_losses = []
    # 跟踪每个epoch的平均验证损失
    avg_valid_losses = []

    # 初始化早停对象
    early_stopping = EarlyStopping(patience=patience, verbose=True)

    for epoch in range(1, params.epochs+1):
        model.train()  # 设置为训练模式
        for seq, labels in data:
            optimizer.zero_grad()  # 清零梯度

            # 初始化隐藏状态
            model.hidden_cell = (torch.zeros(2*params.lstm_layer, 1, model.hidden_layer_size).to(device),
                                 torch.zeros(2*params.lstm_layer, 1, model.hidden_layer_size).to(device))

            y_pred = model(seq.to(device))  # 前向传播

            y_pred = y_pred.view(1, -1)

            single_loss = loss_function(y_pred, labels.to(device))  # 计算损失
            single_loss.backward()  # 反向传播
            optimizer.step()  # 更新参数
            train_losses.append(single_loss.item())

        ######################
        # 验证模型 #
        ######################
        model.eval()  # 设置为评估模式
        total_R2 = 0
        count = 0
        for seq, labels in valid:
            with torch.no_grad():
                # 初始化隐藏状态
                model.hidden_cell = (torch.zeros(2*params.lstm_layer, 1, model.hidden_layer_size).to(device),
                                     torch.zeros(2*params.lstm_layer, 1, model.hidden_layer_size).to(device))
                pred = model(seq.to(device))
                y_pred = pred.view(1, -1)
                loss = loss_function(y_pred, labels.to(device))
                valid_losses.append(loss.item())

        # 打印训练/验证统计信息
        # 计算每个epoch的平均损失
        train_loss = np.average(train_losses)
        valid_loss = np.average(valid_losses)
        avg_train_losses.append(train_loss)
        avg_valid_losses.append(valid_loss)

        epoch_len = len(str(params.epochs))

        print_msg = (f'[{epoch:>{epoch_len}}/{params.epochs:>{epoch_len}}] '
                     + f'train_loss: {train_loss:.5f} '
                     + f'valid_loss: {valid_loss:.5f}')

        print(print_msg)

        # 清空列表以跟踪下一个epoch
        train_losses = []
        valid_losses = []

        # 早停检查验证损失是否降低，如果降低则保存当前模型
        early_stopping(valid_loss, model)

        if early_stopping.early_stop:
            print("早停")
            break

    # 加载最佳模型检查点
    model.load_state_dict(torch.load('checkpoint.pt'))

    return model


def eval(data, model, device, name):
    """评估模型性能，计算R²和RMSE指标"""
    model.eval()
    total_R2 = 0
    count = 0
    params = parameters()
    for seq, labels in data:
        with torch.no_grad():
            # 初始化隐藏状态
            model.hidden_cell = (torch.zeros(2*params.lstm_layer, 1, model.hidden_layer_size).to(device),
                                 torch.zeros(2*params.lstm_layer, 1, model.hidden_layer_size).to(device))
            pred = model(seq.to(device))
            y_pred = pred.view(1, -1)
            #loss = r2_loss(y_pred, labels.to(device))
            #total_R2 = total_R2 + loss.item() * 100
            count = count + 1
            if count == 1:
                actual = labels.detach().cpu().numpy()
                predicted = y_pred.detach().cpu().numpy()
            else:
                actual = np.concatenate(
                    (actual, labels.detach().cpu().numpy()), axis=0)
                predicted = np.concatenate(
                    (predicted, y_pred.detach().cpu().numpy()), axis=0)

    print(f'R2 {name}:      {r2_loss(torch.FloatTensor(predicted),torch.FloatTensor(actual)):10.10f}%')
    print(f'RMSE {name}:      {rmse_loss(torch.FloatTensor(predicted),torch.FloatTensor(actual)):10.10f}')
    return actual, predicted


class LSTM(nn.Module):
    """双向LSTM模型，用于时间序列预测"""
    def __init__(self, input_size, hidden_layer_size, output_size, lstm_layer):
        super().__init__()
        self.params = parameters()

        self.hidden_layer_size = hidden_layer_size  # 隐藏层大小

        self.drp = nn.Dropout(p=0.2)  # Dropout层，防止过拟合

        # 双向LSTM层
        self.lstm = nn.LSTM(input_size, hidden_layer_size,
                            num_layers=lstm_layer, bidirectional=True)

        # 全连接层
        self.linear1 = nn.Linear(2*hidden_layer_size, hidden_layer_size)
        self.linear2 = nn.Linear(hidden_layer_size, output_size)

        # 初始化隐藏状态
        self.hidden_cell = (torch.zeros(2*self.params.lstm_layer, 1, self.hidden_layer_size),
                            torch.zeros(2*self.params.lstm_layer, 1, self.hidden_layer_size))

    def forward(self, input_seq):
        """前向传播"""
        dropout = self.drp(input_seq)  # 输入dropout
        lstm_out, self.hidden_cell = self.lstm(
            dropout.view(len(input_seq), 1, -1), self.hidden_cell)  # LSTM前向传播
        out = self.drp(lstm_out)  # LSTM输出dropout
        buffer = self.linear1(out.view(len(input_seq), -1))  # 第一层全连接
        predictions = self.linear2(buffer)  # 第二层全连接，得到最终预测
        return predictions[-1]  # 返回最后一个时间步的预测
