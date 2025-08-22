In this folder Use NeuralNetworkTest.py for proof of concept realtime 24-10 NN testing

*Note the resistive thresholds for the 24 sensor array need to be experimentally determined and input into the file
to finalize the weights of hidden layer W1, W2 (those can be done by populating np.random.randn(y,x) into 
each of the 24x10 cells of W1 and the 10x10 cells of W2.
Also the map for each gesture (what the experimental


Tenoutput.py is included for future reference. It includes feedforward, filtering, back propagation and sigma parameterization algorithms in python
use accordingly with increasing progress.


BAND test data-21 channels is old data but should be mapped in similar fashion.
在这个文件夹中，使用 NeuralNetworkTest.py 进行概念验证的实时 24-10 神经网络测试。

*注意：24 传感器阵列的电阻阈值需要通过实验确定，并输入到文件中，以最终确定隐藏层的权重 W1 和 W2（可以通过将 np.random.randn(y,x) 填充到 W1 的 24x10 单元格和 W2 的 10x10 单元格中来完成）。
每个手势的映射（实验的内容）

Tenoutput.py 包含用于将来的参考。它包括前馈、过滤、反向传播和 sigma 参数化算法的 Python 实现，请随着进度的增加相应使用。

BAND 测试数据-21 通道是旧数据，但应以类似方式映射。