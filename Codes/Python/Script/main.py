"""
程序用途：该程序实现了一个基于LSTM的手部运动预测系统，通过三种方法进行模型训练和评估：
1. 同一被试内交叉验证（Intra-subject Cross Validation）：使用同一被试的不同试验数据进行训练和验证
2. 不同被试间交叉验证（Inter-subject Cross Validation）：使用其他被试的数据训练模型，在目标被试上验证
3. 自监督预训练（Self-supervised Pretraining）：通过数据增强（增强、掩码、缩放、噪声）进行预训练，然后在正常数据上微调

程序会运行10次不同随机种子，确保结果的稳定性，并保存RMSE和R2评估指标到CSV文件。
"""

import torch
import pandas as pd
from utils import LSTM, parameters, preparedata, eval, plot, train, rmse, r2
import torch.nn as nn
import numpy as np
import os

if __name__ == '__main__':
    # 创建结果保存目录
    if not os.path.exists('Results'):
        os.makedirs('Results')
    
    # 获取模型参数
    params = parameters()
    device = params.device
    
    # 运行10次不同随机种子以确保结果稳定性
    for randSeed in range(10): # runing 10 times with different seed values
        params.randomseed = randSeed
        RANDOM_SEED = params.randomseed
        np.random.seed(RANDOM_SEED)
        torch.manual_seed(RANDOM_SEED)
        
        # 处理左右手（0: 左手，1: 右手）
        for hand in range(2):  # 0: for left hand 1: for right hand

            # ==========================================
            # 同一被试内交叉验证（Intra-subject Cross Validation）
            # ==========================================
            for subjectID in range(5):
                # 加载该被试的5个试验数据
                data_trial = []
                for trialID in range(5):
                    data_trial.append(preparedata(params.list_of_excersices[hand][subjectID][trialID], params))
                
                # 对每个试验作为测试集，其他试验作为训练集
                for trialID in range(5):
                    # 创建LSTM模型
                    model = LSTM(input_size=params.number_of_input, hidden_layer_size=params.number_of_hidden_layer,
                                 output_size=params.number_of_output, lstm_layer=params.lstm_layer)
                    model = model.to(device)
                    loss_function = nn.SmoothL1Loss(beta=0.5)
                    optimizer = torch.optim.Adam(model.parameters(), lr=params.learning_rate)

                    # 初始化训练数据列表
                    RMSE_list = []
                    R2_list = []
                    init_flag = 0
                    # 组合除测试试验外的所有训练数据
                    for trainingID in range(5):
                        if trainingID != trialID:
                            if init_flag == 0:
                                training_data = data_trial[trainingID]
                                init_flag = 1
                            else:
                                training_data = training_data + data_trial[trainingID]
                    
                    # 打印训练信息
                    print("Training intra-subject CV model_" + str(trialID) + "_subject_" + str(subjectID) + "_hand_" + str(
                        hand)+ "_randSeed_" + str(randSeed))
                    
                    # 训练模型
                    model = train(training_data, model, device, params, optimizer, loss_function, data_trial[trialID],
                                  params.patience)
                    
                    # 评估模型
                    actual, predicted = eval(data_trial[trialID], model, device,
                                             "intra-subject CV model_" + str(trialID) + "_subject_" + str(
                                                 subjectID) + "_hand_" + str(hand) + "_randSeed_" + str(randSeed))
                    
                    # 绘制预测结果图表（如果启用绘图）
                    if params.plot == True:
                        plot(actual, predicted, params, 'scatter',
                             "Results/Subject" + str(subjectID) + "_hand_" + str(hand)+ "_randSeed_" + str(randSeed))
                        plot(actual, predicted, params, 'time', "Results/Subject" + str(subjectID) + "_hand_" + str(hand)+ "_randSeed_" + str(randSeed))
                    
                    # 计算评估指标
                    RMSE_list.append(rmse(actual, predicted))
                    R2_list.append(r2(actual, predicted))

                    # 保存同一被试内交叉验证结果
                    df_r2 = pd.DataFrame(R2_list)
                    df_r2.to_csv("Results/r2_intra_subject" + str(subjectID) + "_hand_" + str(hand) + "_randSeed_" + str(randSeed) + ".csv")
                    df_r2.describe().to_csv(
                        "Results/r2_intra_subject" + str(subjectID) + "_summary_hand_" + str(hand) + "_randSeed_" + str(randSeed) + ".csv")

                    df_rmse = pd.DataFrame(RMSE_list)
                    df_rmse.to_csv("Results/rmse_intra_subject" + str(subjectID) + "_hand_" + str(hand) + "_randSeed_" + str(randSeed) + ".csv")
                    df_rmse.describe().to_csv(
                        "Results/rmse_intra_subject" + str(subjectID) + "_summary_hand_" + str(hand) + "_randSeed_" + str(randSeed) + ".csv")

            # ==========================================
            # 不同被试间交叉验证（Inter-subject Cross Validation）
            # ==========================================
            # 为每个被试准备数据（每个被试只使用第一个试验）
            user_data = []
            for subjectID in range(5):
                for trialID in range(1):
                    if trialID == 0:
                        data_trial = preparedata(params.list_of_excersices[hand][subjectID][trialID], params)
                    else:
                        data_trial = data_trial + preparedata(params.list_of_excersices[hand][subjectID][trialID], params)
                user_data.append(data_trial)

            # 初始化评估指标列表
            RMSE_list = []
            R2_list = []

            # 对每个被试作为测试集，其他被试作为训练集
            for subjectID in range(5):
                # 创建LSTM模型
                model = LSTM(input_size=params.number_of_input, hidden_layer_size=params.number_of_hidden_layer,
                             output_size=params.number_of_output, lstm_layer=params.lstm_layer)
                model = model.to(device)
                loss_function = nn.SmoothL1Loss(beta=0.5)
                optimizer = torch.optim.Adam(model.parameters(), lr=params.learning_rate)

                # 组合除测试被试外的所有训练数据
                init_flag = 0
                for trainingID in range(5):
                    if trainingID != subjectID:
                        if init_flag == 0:
                            training_data = user_data[trainingID]
                            init_flag = 1
                        else:
                            training_data = training_data + user_data[trainingID]
                
                # 打印训练信息
                print("Training inter-subject CV model subject_" + str(subjectID) + "_hand_" + str(hand)+ "_randSeed_" + str(randSeed))
                
                # 训练模型
                model = train(training_data, model, device, params, optimizer, loss_function, user_data[subjectID],
                              params.patience)
                
                # 评估模型
                actual, predicted = eval(user_data[subjectID], model, device,
                                         "inter-subject CV model_" + "subject_" + str(subjectID) + "_hand_" + str(hand)+ "_randSeed_" + str(randSeed))
                
                # 绘制预测结果图表（如果启用绘图）
                if params.plot == True:
                    plot(actual, predicted, params, 'scatter', "Results/Subject" + str(subjectID) + "_hand_" + str(hand)+ "_randSeed_" + str(randSeed))
                    plot(actual, predicted, params, 'time', "Results/Subject" + str(subjectID) + "_hand_" + str(hand)+ "_randSeed_" + str(randSeed))
                
                # 计算评估指标
                RMSE_list.append(rmse(actual, predicted))
                R2_list.append(r2(actual, predicted))

                # 保存不同被试间交叉验证结果
                df_r2 = pd.DataFrame(R2_list)
                df_r2.to_csv("Results/r2_inter_subject_hand_" + str(hand) + "_randSeed_" + str(randSeed) + ".csv")
                df_r2.describe().to_csv("Results/r2_inter_subject_summary_hand_" + str(hand) + "_randSeed_" + str(randSeed) + ".csv")

                df_rmse = pd.DataFrame(RMSE_list)
                df_rmse.to_csv("Results/rmse_inter_subject_hand_" + str(hand) + "_randSeed_" + str(randSeed) + ".csv")
                df_rmse.describe().to_csv("Results/rmse_inter_subject_summary_hand_" + str(hand) + "_randSeed_" + str(randSeed) + ".csv")
                
        # ==========================================
        # 自监督预训练（Self-supervised Pretraining）
        # ==========================================
        # 通过数据增强技术进行模型预训练，提高模型泛化能力
        for hand in range(2):
            for subjectID in range(5):
                # 初始化不同类型的数据集
                data_trial_normal = []
                data_trial_augmented = []
                data_trial_masked = []
                data_trial_scaled = []
                data_trial_noisy = []

                # 加载数据集（每个被试使用2个试验）
                print("Loading datasets")
                for trialID in range(2):
                    print("Trial"+str(trialID))
                    print("Normal data")
                    # 正常数据
                    data_trial_normal.append(preparedata(params.list_of_excersices[hand][subjectID][trialID], params))
                    print("Augmented data")
                    # 数据增强（时间扭曲等）
                    data_trial_augmented.append(preparedata(params.list_of_excersices[hand][subjectID][trialID], params, augmented = True))
                    print("Masked data")
                    # 掩码数据（部分特征被掩盖）
                    data_trial_masked.append(preparedata(params.list_of_excersices[hand][subjectID][trialID], params, masked = True))
                    print("Scaled data")
                    # 缩放数据（幅度变化）
                    data_trial_scaled.append(preparedata(params.list_of_excersices[hand][subjectID][trialID], params, scaled = True))
                    print("Noisy data")
                    # 噪声数据（添加高斯噪声）
                    data_trial_noisy.append(preparedata(params.list_of_excersices[hand][subjectID][trialID], params, noisy=True))

                # 创建正常模型
                model_normal = LSTM(input_size=params.number_of_input, hidden_layer_size=params.number_of_hidden_layer, output_size=params.number_of_output, lstm_layer=params.lstm_layer)
                model_normal = model_normal.to(device)

                # 创建增强模型
                model_augmented = LSTM(input_size=params.number_of_input, hidden_layer_size=params.number_of_hidden_layer, output_size=params.number_of_output, lstm_layer=params.lstm_layer)
                model_augmented = model_augmented.to(device)

                # 定义损失函数和优化器
                loss_function_normal = nn.SmoothL1Loss(beta=0.5)
                optimizer_normal = torch.optim.Adam(model_normal.parameters(), lr=params.learning_rate)

                loss_function_augmented = nn.SmoothL1Loss(beta=0.5)
                optimizer_augmented = torch.optim.Adam(model_augmented.parameters(), lr=params.learning_rate)

                # 训练正常模型（使用第一个试验训练，第二个试验验证）
                print("Training normal model")
                model_normal = train(data_trial_normal[0], model_normal, device, params, optimizer_normal, loss_function_normal, data_trial_normal[1], params.patience)

                # 训练增强模型（使用增强数据进行预训练）
                print("Training augmented model")
                model_augmented = train(data_trial_augmented[0], model_augmented, device, params, optimizer_augmented, loss_function_augmented, data_trial_augmented[1], params.patience)

                # 在增强模型上使用正常数据进行微调
                print("Fine-tuning augmented model on normal dataset")
                model_augmented = train(data_trial_normal[0], model_augmented, device, params, optimizer_augmented, loss_function_augmented, data_trial_augmented[1], params.patience)
                
                # 初始化评估指标
                R2_normal = []
                RMSE_normal = []

                # 评估正常模型在不同类型数据上的性能
                #evaluate normal model
                actual, predicted = eval(data_trial_normal[1], model_normal, device, "normal_model_normal_data_subject"+str(subjectID)+"_hand_"+str(hand)+"_seed_"+str(randSeed))
                RMSE_normal.append(rmse(actual, predicted))
                R2_normal.append(r2(actual, predicted))

                actual, predicted = eval(data_trial_masked[1], model_normal, device, "normal_model_masked_data_subject"+str(subjectID)+"_hand_"+str(hand)+"_seed_"+str(randSeed))
                RMSE_normal.append(rmse(actual, predicted))
                R2_normal.append(r2(actual, predicted))

                actual, predicted = eval(data_trial_scaled[1], model_normal, device, "normal_model_scaled_data_subject"+str(subjectID)+"_hand_"+str(hand)+"_seed_"+str(randSeed))
                RMSE_normal.append(rmse(actual, predicted))
                R2_normal.append(r2(actual, predicted))

                actual, predicted = eval(data_trial_noisy[1], model_normal, device, "normal_model_noisy_data_subject"+str(subjectID)+"_hand_"+str(hand)+"_seed_"+str(randSeed))
                RMSE_normal.append(rmse(actual, predicted))
                R2_normal.append(r2(actual, predicted))

                # 初始化增强模型评估指标
                R2_augmented = []
                RMSE_augmented = []
                
                # 评估增强模型在不同类型数据上的性能
                # evaluate augmented model
                actual, predicted = eval(data_trial_normal[1], model_augmented, device, "augmented_model_normal_data_subject"+str(subjectID)+"_hand_"+str(hand)+"_seed_"+str(randSeed))
                RMSE_augmented.append(rmse(actual, predicted))
                R2_augmented.append(r2(actual, predicted))

                actual, predicted = eval(data_trial_masked[1], model_augmented, device, "augmented_model_masked_data_subject"+str(subjectID)+"_hand_"+str(hand)+"_seed_"+str(randSeed))
                RMSE_augmented.append(rmse(actual, predicted))
                R2_augmented.append(r2(actual, predicted))

                actual, predicted = eval(data_trial_scaled[1], model_augmented, device, "augmented_model_scaled_data_subject"+str(subjectID)+"_hand_"+str(hand)+"_seed_"+str(randSeed))
                RMSE_augmented.append(rmse(actual, predicted))
                R2_augmented.append(r2(actual, predicted))

                actual, predicted = eval(data_trial_noisy[1], model_augmented, device, "augmented_model_noisy_data_subject"+str(subjectID)+"_hand_"+str(hand)+"_seed_"+str(randSeed))
                RMSE_augmented.append(rmse(actual, predicted))
                R2_augmented.append(r2(actual, predicted))

                # 保存正常模型评估结果
                df_r2_normal = pd.DataFrame(R2_normal)
                df_rmse_normal = pd.DataFrame(RMSE_normal)
                df_r2_normal.to_csv("Results/r2_normal_subject_"+str(subjectID)+"_hand_"+str(hand)+"_seed_"+str(randSeed)+".csv")
                df_r2_normal.describe().to_csv("Results/r2_normal_summary_subject_"+str(subjectID)+"_hand_"+str(hand)+"_seed_"+str(randSeed)+".csv")

                df_rmse_normal.to_csv("Results/rmse_normal_subject_"+str(subjectID)+"_hand_"+str(hand)+"_seed_"+str(randSeed)+".csv")
                df_rmse_normal.describe().to_csv("Results/rmse_normal_summary_subject_"+str(subjectID)+"_hand_"+str(hand)+"_seed_"+str(randSeed)+".csv")

                # 保存增强模型评估结果
                df_r2_augmented = pd.DataFrame(R2_augmented)
                df_rmse_augmented = pd.DataFrame(RMSE_augmented)
                

                df_r2_augmented.to_csv("Results/r2_augmented_subject_"+str(subjectID)+"_hand_"+str(hand)+"_seed_"+str(randSeed)+".csv")
                df_r2_augmented.describe().to_csv("Results/r2_augmented_summary_subject_"+str(subjectID)+"_hand_"+str(hand)+"_seed_"+str(randSeed)+".csv")

                df_rmse_augmented.to_csv("Results/rmse_augmented_subject_"+str(subjectID)+"_hand_"+str(hand)+"_seed_"+str(randSeed)+".csv")
                df_rmse_augmented.describe().to_csv("Results/rmse_augmented_summary_subject_"+str(subjectID)+"_hand_"+str(hand)+"_seed_"+str(randSeed)+".csv")
