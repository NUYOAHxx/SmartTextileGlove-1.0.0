# 本程序实现了前馈神经网络，用于手势识别分类任务。
# 网络支持多层结构，使用sigmoid激活函数和反向传播算法进行训练。
# 通过随机梯度下降（SGD）优化权重和偏置，实现对传感器数据的分类输出。
# 支持的手势识别包括拳头、指向、捏合等，共10种输出类别。
# 该网络从传感器电阻值映射的输入数据中学习模式，并输出最高激活的类别索引。

#### Libraries
# Standard library
#Found this from http://neuralnetworksanddeeplearning.com/chap1.html#implementing_our_network_to_classify_digits
import random

# Third-party libraries
import numpy as np

class Network(object):

    def __init__(self, sizes):
        """
        `sizes`列表包含网络各层的神经元数量。
        例如，如果列表是[2,3,1]，则它将是一个三层网络，
        第一层包含2个神经元，第二层3个神经元，
        第三层1个神经元。偏置和权重
        使用高斯随机初始化，均值为0，方差为1。
        注意，第一层被认为是输入层，按照惯例我们
        不会为这些神经元设置任何偏置，因为偏置仅用于
        计算后续层的输出。
        """
        self.num_layers = len(sizes)
        self.sizes = sizes
        self.biases = [np.random.randn(y, 1) for y in sizes[1:]]
        self.weights = [np.random.randn(y, x)
                        for x, y in zip(sizes[:-1], sizes[1:])]
                  

    def feedforward(self, a):
        """给定输入`a`，返回网络的输出。"""
        for b, w in zip(self.biases, self.weights):
            a = sigmoid(np.dot(w, a)+b)
        return a

    def SGD(self, training_data, epochs, mini_batch_size, eta,
            test_data=None):
        """使用小批量随机梯度下降训练神经网络。
        `training_data`是元组`(x, y)`列表，代表训练输入和期望输出。
        其他非可选参数含义显而易见。如果提供`test_data`，则每个
        epoch后将针对测试数据评估网络，并打印部分进度。
        这有助于跟踪进度，但会显著减慢速度。"""
        if test_data: n_test = len(test_data)
        n = len(training_data)
        for j in xrange(epochs):
            random.shuffle(training_data)
            mini_batches = [
                training_data[k:k+mini_batch_size]
                for k in xrange(0, n, mini_batch_size)]
            for mini_batch in mini_batches:
                self.update_mini_batch(mini_batch, eta)
            if test_data:
                print "Epoch {0}: {1} / {2}".format(
                    j, self.evaluate(test_data), n_test)
            else:
                print "Epoch {0} complete".format(j)

    def update_mini_batch(self, mini_batch, eta):
        """通过反向传播应用梯度下降，更新网络的权重和偏置，针对单个小批量。
        `mini_batch`是元组`(x, y)`列表，`eta`是学习率。"""
        nabla_b = [np.zeros(b.shape) for b in self.biases]
        nabla_w = [np.zeros(w.shape) for w in self.weights]
        for x, y in mini_batch:
            delta_nabla_b, delta_nabla_w = self.backprop(x, y)
            nabla_b = [nb+dnb for nb, dnb in zip(nabla_b, delta_nabla_b)]
            nabla_w = [nw+dnw for nw, dnw in zip(nabla_w, delta_nabla_w)]
        self.weights = [w-(eta/len(mini_batch))*nw
                        for w, nw in zip(self.weights, nabla_w)]
        self.biases = [b-(eta/len(mini_batch))*nb
                       for b, nb in zip(self.biases, nabla_b)]

    def backprop(self, x, y):
        """返回元组`(nabla_b, nabla_w)`，代表成本函数C_x的梯度。
        `nabla_b`和`nabla_w`是逐层的numpy数组列表，类似于`self.biases`和`self.weights`。"""
        nabla_b = [np.zeros(b.shape) for b in self.biases]
        nabla_w = [np.zeros(w.shape) for w in self.weights]
        # 前向传播
        activation = x
        activations = [x] # 存储所有激活值，按层
        zs = [] # 存储所有z向量，按层
        for b, w in zip(self.biases, self.weights):
            z = np.dot(w, activation)+b
            zs.append(z)
            activation = sigmoid(z)
            activations.append(activation)
        # 反向传播
        delta = self.cost_derivative(activations[-1], y) * \
            sigmoid_prime(zs[-1])
        nabla_b[-1] = delta
        nabla_w[-1] = np.dot(delta, activations[-2].transpose())
        # 注意，下面循环中的变量l的使用方式与书中第二章的记号略有不同。
        # 这里，l=1表示最后一层神经元，l=2表示倒数第二层，依此类推。
        # 这是对书中方案的重编号，利用Python支持列表负索引的特点。
        for l in xrange(2, self.num_layers):
            z = zs[-l]
            sp = sigmoid_prime(z)
            delta = np.dot(self.weights[-l+1].transpose(), delta) * sp
            nabla_b[-l] = delta
            nabla_w[-l] = np.dot(delta, activations[-l-1].transpose())
        return (nabla_b, nabla_w)

    def evaluate(self, test_data):
        """返回神经网络输出正确结果的测试输入数量。
        注意，神经网络的输出假设为最终层中激活最高的神经元的索引。"""
        test_results = [(np.argmax(self.feedforward(x)), y)
                        for (x, y) in test_data]
        return sum(int(x == y) for (x, y) in test_results)

    def cost_derivative(self, output_activations, y):
        """返回输出激活的偏导数向量 ∂C_x / ∂a。"""
        return (output_activations-y)

#### Miscellaneous functions
def sigmoid(z):
    """Sigmoid激活函数。"""
    return 1.0/(1.0+np.exp(-z))

def sigmoid_prime(z):
    """Sigmoid函数的导数。"""
    return sigmoid(z)*(1-sigmoid(z))