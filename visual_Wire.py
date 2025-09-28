import sys
import serial
import serial.tools.list_ports
import re
import logging
import time
# === PyQt5 导入 ===
from PyQt5.QtWidgets import (QApplication, QWidget, QVBoxLayout, QHBoxLayout,
                             QLabel, QComboBox, QPushButton, QTextEdit, QMessageBox,
                             QSplitter, QTabWidget)
from PyQt5.QtCore import QThread, pyqtSignal, Qt, QTimer
from PyQt5.QtGui import QTextCursor
# ===================
import numpy as np
import pyqtgraph as pg
# 配置基础设置
pg.setConfigOption('foreground', 'k')
pg.setConfigOptions(antialias=True, useOpenGL=True)
logging.basicConfig(
    level=logging.INFO,
    format='%(asctime)s - %(levelname)s - %(message)s',
    filename='serial_monitor.log'
)
# 定义复用器参数
NUM_MUX = 4
MUX_CHANNELS = 8
TOTAL_CHANNELS = NUM_MUX * MUX_CHANNELS

class SerialReadThread(QThread):
    data_received = pyqtSignal(str)
    connection_status = pyqtSignal(bool, str)  # 连接状态信号：(is_connected, message)
    def __init__(self, port, baudrate):
        super().__init__()
        self.port = port
        self.baudrate = baudrate
        self.serial = None
        self.is_running = True
        self.retry_count = 0
        self.max_retries = 3
        # === 新增：暂停标志 ===
        self.is_paused = False
    def run(self):
        self.connection_status.emit(False, f"正在连接到 {self.port}...")
        try:
            for attempt in range(self.max_retries):
                try:
                    self.serial = serial.Serial(
                        self.port,
                        self.baudrate,
                        timeout=2,
                        write_timeout=2
                    )
                    if self.serial.is_open:
                        self.connection_status.emit(True, f"已连接到 {self.port}")
                        logging.info(f"成功连接到串口: {self.port}, 波特率: {self.baudrate}")
                        break
                except serial.SerialException as e:
                    error_msg = f"连接失败 ({attempt + 1}/{self.max_retries}): {str(e)}"
                    self.connection_status.emit(False, error_msg)
                    logging.error(error_msg)
                    if attempt < self.max_retries - 1:
                        time.sleep(1)
            else:
                self.connection_status.emit(False, f"无法连接到 {self.port}")
                return
            while self.is_running:
                try:
                    # === 修改：检查暂停标志 ===
                    if self.serial.in_waiting and not self.is_paused:
                        line = self.serial.readline().decode('utf-8', errors='replace').strip()
                        if line:
                            self.data_received.emit(line)
                    else:
                        self.msleep(10)
                except serial.SerialException as e:
                    self.connection_status.emit(False, f"通信错误: {str(e)}")
                    logging.error(f"串口通信错误: {str(e)}")
                    break
                except Exception as e:
                    logging.error(f"读取线程异常: {str(e)}")
                    break
        except Exception as e:
            self.connection_status.emit(False, f"线程错误: {str(e)}")
            logging.error(f"线程异常: {str(e)}")
        finally:
            self._cleanup()
    def _cleanup(self):
        try:
            if self.serial and self.serial.is_open:
                self.serial.close()
                logging.info(f"已关闭串口: {self.port}")
        except Exception as e:
            logging.error(f"关闭串口失败: {str(e)}")
        self.connection_status.emit(False, f"已断开与 {self.port} 的连接")
    def stop(self):
        self.is_running = False
        try:
            if self.serial and self.serial.is_open:
                self.serial.write(b'')
        except:
            pass
        self.wait(2000)
    # === 新增：设置暂停状态的方法 ===
    def set_paused(self, paused: bool):
        self.is_paused = paused

class PlotWidget(pg.PlotWidget):
    """自定义绘图控件"""
    def __init__(self, parent=None, title="数据可视化"):
        super().__init__(parent)
        self.setTitle(title)
        self.setBackground('w')
        self.showGrid(x=True, y=True)
        self.setLabel('left', '值')
        self.setLabel('bottom', '时间')
        self.curves = {}
        self.data_x = {}
        self.data_y = {}
        self.max_points = 1000
        self.auto_scale = True
        self.manual_y_range = None  # 手动设置的Y轴范围 (min, max)
    def add_curve(self, name, color=None):
        if color is None:
            colors = ['b', 'g', 'r', 'c', 'm', 'y', 'k']
            color = colors[len(self.curves) % len(colors)]
        self.curves[name] = self.plot(pen=pg.mkPen(color, width=2), name=name)
        self.data_x[name] = np.array([])
        self.data_y[name] = np.array([])
        self.addLegend()
    def update_data(self, name, x, y):
        if name not in self.curves:
            self.add_curve(name)
        self.data_x[name] = np.append(self.data_x[name], x)
        self.data_y[name] = np.append(self.data_y[name], y)
        if len(self.data_x[name]) > self.max_points:
            self.data_x[name] = self.data_x[name][-self.max_points:]
            self.data_y[name] = self.data_y[name][-self.max_points:]
        self.curves[name].setData(self.data_x[name], self.data_y[name])
        if self.data_y[name].size > 0:
            if self.auto_scale and self.manual_y_range is None:
                # 自动缩放模式
                y_min = np.min(self.data_y[name])
                y_max = np.max(self.data_y[name])
                margin = (y_max - y_min) * 0.1 if y_max > y_min else 1.0
                self.setYRange(y_min - margin, y_max + margin)
            elif self.manual_y_range is not None:
                # 手动范围模式
                self.setYRange(self.manual_y_range[0], self.manual_y_range[1])
    def clear_data(self):
        for name in self.curves:
            self.data_x[name] = np.array([])
            self.data_y[name] = np.array([])
            self.curves[name].setData([], [])

    def set_y_range(self, y_min, y_max):
        """设置Y轴范围"""
        self.manual_y_range = (y_min, y_max)
        self.setYRange(y_min, y_max)

    def enable_auto_scale(self, enable=True):
        """启用或禁用自动缩放"""
        self.auto_scale = enable
        if enable:
            self.manual_y_range = None
            # 如果有数据，立即应用自动缩放
            for name in self.curves:
                if self.data_y[name].size > 0:
                    y_min = np.min(self.data_y[name])
                    y_max = np.max(self.data_y[name])
                    margin = (y_max - y_min) * 0.1 if y_max > y_min else 1.0
                    self.setYRange(y_min - margin, y_max + margin)

# === 新增：热力图控件 ===
class HeatmapWidget(pg.GraphicsLayoutWidget):
    """自定义热力图控件，用于显示 4x8 矩阵数据"""
    def __init__(self, parent=None, title="热力图"):
        super().__init__(parent)
        # 创建一个 PlotItem 来容纳图像项
        self.plot_item = self.addPlot()
        # --- 配置坐标轴标签和刻度 ---
        self.plot_item.setLabel('left', '复用器 (MUX)')
        self.plot_item.setLabel('bottom', '通道 (Channel)')
        # 设置 Y 轴（左侧）刻度：4 个复用器，标签为 MUX0, MUX1, MUX2, MUX3
        y_ticks = [(i, f'MUX{i}') for i in range(NUM_MUX)]
        self.plot_item.getAxis('left').setTicks([y_ticks])
        # 设置 X 轴（底部）刻度：8 个通道，标签为 CH0, CH1, ..., CH7
        x_ticks = [(j, f'CH{j}') for j in range(MUX_CHANNELS)]
        self.plot_item.getAxis('bottom').setTicks([x_ticks])
        # ----------------------------
        # === 修改：锁定纵横比以使格子为正方形 ===
        self.plot_item.setAspectLocked(True)
        # ======================================
        # 创建 ImageItem 用于显示热力图数据
        self.image_item = pg.ImageItem()
        self.plot_item.addItem(self.image_item)
        # --- 设置自定义颜色映射：从黄色到红色到蓝色 ---
        colors = [
            (0.0, (255, 255, 0)),  # Yellow
            (0.5, (255, 0, 0)),    # Red
            (1.0, (0, 0, 255))     # Blue
        ]
        # 创建 ColorMap 对象
        colormap = pg.ColorMap(pos=[c[0] for c in colors], color=[c[1] for c in colors], mode='rgb')
        # 获取 LookupTable (LUT) 并应用到 ImageItem
        lut = colormap.getLookupTable(nPts=256)
        self.image_item.setLookupTable(lut)
        # ---------------------------------------
        # 设置数据范围和颜色范围
        self.data_shape = (NUM_MUX, MUX_CHANNELS)  # (行, 列) 对应 (MUX, Channels)
        self.image_item.setImage(np.zeros(self.data_shape))  # 初始化为零矩阵
        # === 修改：设置数据映射范围为 1200-1400 ===
        self.set_data_range(1200, 1400)
        # ======================================
    def set_data_range(self, min_val, max_val):
        """设置热力图的颜色映射范围"""
        self.image_item.setLevels([min_val, max_val])
    def update_data(self, data_matrix):
        """
        更新热力图数据
        :param data_matrix: numpy array, 形状为 (NUM_MUX, MUX_CHANNELS)
        """
        if data_matrix is not None and data_matrix.shape == self.data_shape:
            # 为了使 MUX 0 在顶部，需要翻转数据的行顺序
            display_data = np.flipud(data_matrix)
            self.image_item.setImage(display_data, autoLevels=False)
        elif data_matrix is not None:
            print(f"Warning: Heatmap data shape mismatch. Expected {self.data_shape}, got {data_matrix.shape}")

class MainWindow(QWidget):
    def __init__(self):
        super().__init__()
        self.is_connected = False
        self.is_paused = False
        # === 新增：用于图表的复用器选择 ===
        self.selected_mux = None # None 表示显示全部
        # === 新增：用于选择ADC通道 (CH) 显示 ===
        self.selected_channel = None # None 表示显示全部
        # =============================
        self.initUI()
        self.serial_thread = None
        self.start_time = time.time()
        self.last_update_time = 0
        # ==== 双缓冲机制 (仅用于主数据显示) ====
        self.buffer_a = []
        self.buffer_b = []
        self.current_write_buffer = self.buffer_a
        # === 新增：数据历史记录 (存储 (timestamp, 2d_matrix) 元组) ===
        from collections import deque
        self.data_history = deque(maxlen=50) # 使用循环缓冲区，限制为50条记录
        self.max_history_entries = 50 # 限制历史记录条目数
        # ========================
        # === 新增：数据包重组相关变量 ===
        self.packet_buffer = {}  # 存储不完整的数据包 {packet_id: {total_packets, received_packets, data_parts}}
        self.current_packet_id = None
        # =============================
        # 定时器控制
        self.display_timer = QTimer(self)
        self.display_timer.timeout.connect(self.process_and_display)
        self.display_timer.start(50)  # 改为50ms，略大于数据产生周期(48ms)
        
        # 数据包清理定时器
        self.cleanup_timer = QTimer(self)
        self.cleanup_timer.timeout.connect(self.cleanup_expired_packets)
        self.cleanup_timer.start(1000)  # 每秒清理一次过期数据包

    def initUI(self):
        main_layout = QVBoxLayout()
        # --- 配置和控制布局 ---
        config_layout = QHBoxLayout()
        self.port_label = QLabel("串口:")
        self.port_combobox = QComboBox()
        self.baudrate_label = QLabel("波特率:")
        self.baudrate_combobox = QComboBox()
        self.baudrate_combobox.addItems(["115200", "1000000"])
        self.baudrate_combobox.setCurrentText("115200") # 默认波特率改为115200
        self.refresh_button = QPushButton("刷新串口")
        self.refresh_button.clicked.connect(self.refresh_ports)
        self.connect_button = QPushButton("连接")
        self.connect_button.clicked.connect(self.toggle_connection)
        # === 新增：暂停按钮 ===
        self.pause_button = QPushButton("暂停")
        self.pause_button.clicked.connect(self.toggle_pause)
        self.pause_button.setEnabled(False)
        # ===================
        self.clear_data_button = QPushButton("清除数据")
        self.clear_data_button.clicked.connect(self.clear_all_data)
        self.clear_data_button.setEnabled(False)
        self.status_label = QLabel("状态: 未连接")
        # --- 添加控件到 config_layout ---
        config_layout.addWidget(self.port_label)
        config_layout.addWidget(self.port_combobox)
        config_layout.addWidget(self.baudrate_label)
        config_layout.addWidget(self.baudrate_combobox)
        config_layout.addWidget(self.refresh_button)
        config_layout.addWidget(self.connect_button)
        # === 添加暂停按钮 ===
        config_layout.addWidget(self.pause_button)
        # ===================
        config_layout.addWidget(self.clear_data_button)
        config_layout.addWidget(self.status_label)
        # === 新增：复用器选择下拉框 ===
        self.mux_selector_label = QLabel("显示复用器:")
        self.mux_selector = QComboBox()
        # 填充选项：显示所有MUX 或者 单独选择每个MUX
        self.mux_selector.addItem("全部")
        for i in range(NUM_MUX):
            self.mux_selector.addItem(f"MUX{i}")
        self.mux_selector.setCurrentIndex(0) # 默认选择 "全部"
        self.mux_selector.currentIndexChanged.connect(self.change_selected_mux)
        config_layout.addWidget(self.mux_selector_label)
        config_layout.addWidget(self.mux_selector)

        # === 新增：ADC通道选择下拉框 ===
        self.channel_selector_label = QLabel("显示ADC通道:")
        self.channel_selector = QComboBox()
        self.channel_selector.addItem("全部")
        for ch in range(MUX_CHANNELS):
            self.channel_selector.addItem(f"CH{ch}")
        self.channel_selector.setCurrentIndex(0) # 默认选择 "全部"
        self.channel_selector.currentIndexChanged.connect(self.change_selected_channel)
        config_layout.addWidget(self.channel_selector_label)
        config_layout.addWidget(self.channel_selector)
        # =============================

        # === 新增：Y轴范围设置控件 ===
        self.y_range_label = QLabel("Y轴范围:")
        self.y_min_label = QLabel("最小值:")
        self.y_min_spinbox = pg.SpinBox()
        self.y_min_spinbox.setRange(-1000, 5000)
        self.y_min_spinbox.setValue(1000)
        self.y_min_spinbox.setDecimals(0)
        self.y_min_spinbox.setSuffix("")
        self.y_min_spinbox.setFixedHeight(30)  # 增加高度
        self.y_min_spinbox.setFixedWidth(80)  # 设置固定宽度
        self.y_min_spinbox.valueChanged.connect(self.update_y_range)

        self.y_max_label = QLabel("最大值:")
        self.y_max_spinbox = pg.SpinBox()
        self.y_max_spinbox.setRange(-1000, 5000)
        self.y_max_spinbox.setValue(2000)
        self.y_max_spinbox.setDecimals(0)
        self.y_max_spinbox.setSuffix("")
        self.y_max_spinbox.setFixedHeight(30)  # 增加高度
        self.y_max_spinbox.setFixedWidth(80)  # 设置固定宽度
        self.y_max_spinbox.valueChanged.connect(self.update_y_range)

        self.auto_scale_button = QPushButton("自动缩放")
        self.auto_scale_button.setCheckable(True)
        self.auto_scale_button.setChecked(True)
        self.auto_scale_button.setFixedHeight(30)  # 增加高度
        self.auto_scale_button.setFixedWidth(80)  # 设置固定宽度
        self.auto_scale_button.clicked.connect(self.toggle_auto_scale)

        # 将Y轴范围控件添加到配置布局
        y_range_layout = QHBoxLayout()
        y_range_layout.addWidget(self.y_range_label)
        y_range_layout.addWidget(self.y_min_label)
        y_range_layout.addWidget(self.y_min_spinbox)
        y_range_layout.addWidget(self.y_max_label)
        y_range_layout.addWidget(self.y_max_spinbox)
        y_range_layout.addWidget(self.auto_scale_button)
        y_range_layout.setSpacing(5)  # 减少控件间距
        config_layout.addLayout(y_range_layout)
        # ===============================

        # 将配置布局添加到主布局
        main_layout.addLayout(config_layout)
        # --- 配置和控制布局结束 ---

        main_splitter = QSplitter(Qt.Orientation.Vertical)
        tab_widget = QTabWidget()
        self.plot_widget = PlotWidget(title="Nordic nRF52 数据可视化")
        tab_widget.addTab(self.plot_widget, "图表")
        # === 热力图控件 ===
        self.heatmap_widget = HeatmapWidget(title="Nordic nRF52 当前数据热力图")
        tab_widget.addTab(self.heatmap_widget, "热力图")
        # ==========================
        main_splitter.addWidget(tab_widget)
        bottom_splitter = QSplitter(Qt.Orientation.Horizontal)
        # === 修改：数据文本框标题 ===
        self.data_textedit = QTextEdit()
        self.data_textedit.setReadOnly(True)
        self.data_textedit.setPlaceholderText("历史数据矩阵将显示在这里...")
        # =========================
        bottom_splitter.addWidget(self.data_textedit)
        self.log_textedit = QTextEdit()
        self.log_textedit.setReadOnly(True)
        self.log_textedit.setPlaceholderText("系统日志将显示在这里...")
        bottom_splitter.addWidget(self.log_textedit)
        bottom_splitter.setSizes([500, 500])
        main_splitter.addWidget(bottom_splitter)
        main_splitter.setSizes([600, 300])
        main_layout.addWidget(main_splitter)
        self.setLayout(main_layout)
        self.setWindowTitle("Nordic nRF52 串口数据监控")
        self.setGeometry(300, 300, 1200, 800)
        self.show()
        self.log_message("系统已启动")
        self.refresh_ports()

    def refresh_ports(self):
        self.port_combobox.clear()
        ports = serial.tools.list_ports.comports()
        selected_index = -1

        for index, port in enumerate(ports):
            port_item = f"{port.device} - {port.description}"
            self.port_combobox.addItem(port_item)

            # 检查是否是目标串口设备 (基于描述符)
            if "USB-SERIAL CH340" in port.description:
                selected_index = index
                self.log_message(f"找到目标串口设备: {port_item}")

        # 如果找到了目标设备，设置为默认选择
        if selected_index >= 0:
            self.port_combobox.setCurrentIndex(selected_index)
            self.log_message(f"已自动选择串口: {self.port_combobox.currentText()}")
        else:
            self.log_message("未找到 USB-SERIAL CH340 设备，将使用第一个可用串口")

        self.log_message(f"已刷新串口列表，发现 {len(ports)} 个串口")

    def toggle_connection(self):
        if self.is_connected:
            self.disconnect()
        else:
            self.connect()

    def connect(self):
        port = self.port_combobox.currentText().split(" - ")[0]
        baudrate = int(self.baudrate_combobox.currentText())
        self.log_message(f"尝试连接到 {port}，波特率 {baudrate}")
        self.connect_button.setEnabled(False)
        if self.serial_thread and self.serial_thread.isRunning():
            self.serial_thread.stop()
        self.plot_widget.clear_data()
        self.start_time = time.time()
        self.last_update_time = 0
        self.buffer_a.clear()
        self.buffer_b.clear()
        self.current_write_buffer = self.buffer_a
        # === 新增：重置数据历史 ===
        self.data_history.clear()
        # === 重置数据包缓冲区 ===
        self.packet_buffer.clear()
        self.current_packet_id = None
        # ======================
        # 重置暂停状态
        self.is_paused = False
        self.pause_button.setText("暂停")
        self.pause_button.setEnabled(True)
        self.serial_thread = SerialReadThread(port, baudrate)
        self.serial_thread.data_received.connect(self.handle_data)
        self.serial_thread.connection_status.connect(self.update_connection_status)
        self.serial_thread.start()
        # 启动清理定时器
        self.cleanup_timer.start(1000)

    def disconnect(self):
        self.log_message("正在断开连接...")
        if self.serial_thread:
            self.serial_thread.stop()
            self.serial_thread = None
        # 停止清理定时器
        self.cleanup_timer.stop()
        self.update_connection_status(False, "已断开连接")

    def update_connection_status(self, is_connected, message):
        self.is_connected = is_connected
        self.status_label.setText(f"状态: {message}")
        self.connect_button.setText("断开连接" if is_connected else "连接")
        self.connect_button.setEnabled(True)
        # === 更新暂停按钮状态 ===
        self.pause_button.setEnabled(is_connected)
        # ======================
        self.clear_data_button.setEnabled(is_connected)
        self.log_message(message)

    # === 新增：切换暂停状态 ===
    def toggle_pause(self):
        self.is_paused = not self.is_paused
        if self.serial_thread:
            self.serial_thread.set_paused(self.is_paused)
        self.pause_button.setText("继续" if self.is_paused else "暂停")
        self.log_message(f"数据接收已{'暂停' if self.is_paused else '恢复'}")
    # ========================

    # === 新增：处理复用器选择变化 ===
    def change_selected_mux(self, index):
        """
        当用户在下拉框中选择不同的复用器时调用。
        :param index: 下拉框中选中项的索引。
        """
        if index == 0:
            self.selected_mux = None # 0 对应 "全部"
        else:
            self.selected_mux = index - 1 # 1-4 对应 复用器 0-3
        self.log_message(f"图表显示设置为: {'全部复用器' if self.selected_mux is None else f'MUX{self.selected_mux}'}")
        # 可选：清除当前图表数据或保留，这里选择保留
        # self.plot_widget.clear_data()
    # =============================

    # === 新增：处理ADC通道选择变化 ===
    def change_selected_channel(self, index):
        """
        当用户在下拉框中选择不同的ADC通道(CH)时调用。
        :param index: 下拉框中选中项的索引。
        """
        if index == 0:
            self.selected_channel = None # 0 对应 "全部"
        else:
            self.selected_channel = index - 1 # 1-8 对应 通道 CH0-CH7
        self.log_message(f"ADC通道显示设置为: {'全部通道' if self.selected_channel is None else f'CH{self.selected_channel}'}")
        # 可选：清除当前图表数据或保留，这里选择保留
        # self.plot_widget.clear_data()
    # =============================

    # === 新增：更新Y轴范围 ===
    def update_y_range(self):
        """当用户更改Y轴范围设置时调用"""
        if not self.auto_scale_button.isChecked():
            y_min = self.y_min_spinbox.value()
            y_max = self.y_max_spinbox.value()
            if y_min >= y_max:
                self.log_message("警告: Y轴最小值必须小于最大值")
                return
            self.plot_widget.set_y_range(y_min, y_max)
            self.log_message(f"Y轴范围已设置为: {y_min} - {y_max}")

    def toggle_auto_scale(self):
        """切换自动缩放模式"""
        if self.auto_scale_button.isChecked():
            # 启用自动缩放
            self.plot_widget.enable_auto_scale(True)
            self.auto_scale_button.setText("自动缩放")
            self.y_min_spinbox.setEnabled(False)
            self.y_max_spinbox.setEnabled(False)
            self.log_message("已启用自动缩放模式")
        else:
            # 启用手动范围
            self.plot_widget.enable_auto_scale(False)
            self.auto_scale_button.setText("手动范围")
            self.y_min_spinbox.setEnabled(True)
            self.y_max_spinbox.setEnabled(True)
            # 立即应用当前设置的范围
            self.update_y_range()
            self.log_message("已启用手动范围模式")
    # =============================

    def handle_data(self, data):
        """处理接收到的串口数据，支持多包数据重组"""
        try:
            # 检查是否是分包数据
            if len(data) >= 2 and data[0] in ['?', ':', '!']:
                complete_data = self._handle_packet_data(data)
                if complete_data is None:
                    return  # 数据包还未完整接收
                data = complete_data
            
            # 解析完整的数据字符串
            values_str = data.split(',')
            if len(values_str) != TOTAL_CHANNELS:
                self.log_message(f"警告: 接收到的数据长度不符合预期 ({len(values_str)} != {TOTAL_CHANNELS})")
                return
            
            # 数据完整性检查
            if not self.validate_data(values_str):
                self.log_message("警告: 数据完整性检查失败")
                return
                
            values_float = []
            for val_str in values_str:
                try:
                    val_float = float(val_str.strip())
                    values_float.append(val_float)
                except ValueError:
                    self.log_message(f"警告: 数据点 '{val_str}' 无法转换为浮点数")
                    values_float.append(np.nan) # 使用 NaN 表示无效数据
                    
            timestamp = time.time() - self.start_time
            # 写入当前缓冲区 (存储时间戳和浮点数列表)
            self.current_write_buffer.append((timestamp, values_float))
            
        except Exception as e:
            self.log_message(f"数据解析错误: {str(e)}")

    def _handle_packet_data(self, data):
        """处理分包数据并重组完整数据包"""
        try:
            packet_type = data[0]
            packet_info = ord(data[1])  # 包序号或总包数
            payload = data[2:]  # 实际数据部分
            
            if packet_type == '?':  # 第一个包
                total_packets = packet_info
                packet_id = time.time()  # 使用时间戳作为包ID
                self.current_packet_id = packet_id
                
                self.packet_buffer[packet_id] = {
                    'total_packets': total_packets,
                    'received_packets': 1,
                    'data_parts': {1: payload}
                }
                self.log_message(f"开始接收数据包 (总共 {total_packets} 包)")
                return None
                
            elif packet_type == ':':  # 中间包
                packet_index = packet_info
                if self.current_packet_id and self.current_packet_id in self.packet_buffer:
                    buffer_info = self.packet_buffer[self.current_packet_id]
                    buffer_info['data_parts'][packet_index] = payload
                    buffer_info['received_packets'] += 1
                    self.log_message(f"接收到数据包 {packet_index}/{buffer_info['total_packets']}")
                return None
                
            elif packet_type == '!':  # 最后一个包
                packet_index = packet_info
                if self.current_packet_id and self.current_packet_id in self.packet_buffer:
                    buffer_info = self.packet_buffer[self.current_packet_id]
                    buffer_info['data_parts'][packet_index] = payload
                    buffer_info['received_packets'] += 1
                    
                    # 检查是否接收完所有包
                    if buffer_info['received_packets'] == buffer_info['total_packets']:
                        # 重组完整数据
                        complete_data = ""
                        for i in range(1, buffer_info['total_packets'] + 1):
                            if i in buffer_info['data_parts']:
                                complete_data += buffer_info['data_parts'][i]
                        
                        # 清理缓冲区
                        del self.packet_buffer[self.current_packet_id]
                        self.current_packet_id = None
                        
                        self.log_message(f"数据包重组完成，数据长度: {len(complete_data)}")
                        return complete_data
                    else:
                        self.log_message(f"警告: 数据包接收不完整 ({buffer_info['received_packets']}/{buffer_info['total_packets']})")
                return None
                
        except Exception as e:
            self.log_message(f"数据包处理错误: {str(e)}")
            return None

    def process_and_display(self):
        processing_buffer = self.current_write_buffer
        if self.current_write_buffer is self.buffer_a:
            self.current_write_buffer = self.buffer_b
            self.buffer_b.clear()
        else:
            self.current_write_buffer = self.buffer_a
            self.buffer_a.clear()
        if not processing_buffer:
            return
        # 处理最新数据 (只处理最后一帧以减少延迟)
        timestamp, values_float = processing_buffer[-1]
        processing_buffer.clear() # 清空已处理的缓冲区
        # --- 转换为 NumPy 数组和矩阵 ---
        values_array = np.array(values_float)
        current_matrix_2d = None
        if values_array.size == TOTAL_CHANNELS:
            try:
                # 固件数据组织: [ADC0_MUX0, ADC1_MUX0, ADC2_MUX0, ADC3_MUX0, ADC0_MUX1, ADC1_MUX1, ...]
                # 需要重新组织为: 每行代表一个MUX的所有通道
                current_matrix_2d = values_array.reshape((NUM_MUX, MUX_CHANNELS))  # 直接重塑为4x8矩阵
                
            except ValueError as e:
                self.log_message(f"重塑矩阵时出错: {e}")
                current_matrix_2d = np.full((NUM_MUX, MUX_CHANNELS), np.nan) # 用 NaN 填充错误矩阵
        else:
            self.log_message(f"处理时数据长度异常 ({values_array.size} != {TOTAL_CHANNELS})")
            current_matrix_2d = np.full((NUM_MUX, MUX_CHANNELS), np.nan)
        # --- 更新热力图 (仅显示当前矩阵) ---
        if current_matrix_2d is not None:
            self.heatmap_widget.update_data(current_matrix_2d)
        # --- 热力图更新结束 ---
        # --- 更新历史记录 ---
        # 将 (timestamp, 2D_matrix) 元组添加到历史记录
        # 存储副本以防后续修改影响历史记录
        self.data_history.append((timestamp, np.copy(current_matrix_2d) if current_matrix_2d is not None else None))
        # 使用deque自动限制长度，无需手动pop
        
        # 动态调整热力图范围
        if current_matrix_2d is not None and not np.all(np.isnan(current_matrix_2d)):
            min_val = np.nanmin(current_matrix_2d)
            max_val = np.nanmax(current_matrix_2d)
            margin = (max_val - min_val) * 0.1
            self.heatmap_widget.set_data_range(min_val - margin, max_val + margin)
        # --- 历史记录更新结束 ---
        # --- 更新图表 ---
        # 显示范围由选择器控制，这里遍历全部通道并在循环内过滤
        start_index = 0
        end_index = TOTAL_CHANNELS

        # 根据新的数据布局更新图表
        # 数据现在按 [ADC0_MUX0, ADC1_MUX0, ADC2_MUX0, ADC3_MUX0, ADC0_MUX1, ADC1_MUX1, ...] 组织
        for i in range(start_index, end_index):
            float_val = values_float[i]
            # 计算实际的ADC和MUX索引
            mux_index = i // NUM_MUX  # 实际为通道索引 (0-7)
            adc_index = i % NUM_MUX   # ADC索引 (0-3)
            channel_name = f"ADC{adc_index}-MUX{mux_index}"
            
            # 过滤：复用器(ADC组)选择
            if self.selected_mux is not None and adc_index != self.selected_mux:
                continue
            # 过滤：ADC通道(CH)选择
            if self.selected_channel is not None and mux_index != self.selected_channel:
                continue
                
            if not np.isnan(float_val):
                self.plot_widget.update_data(channel_name, timestamp, float_val)
        # --- 图表更新结束 ---
        # --- 更新文本显示 (显示历史记录) ---
        history_lines = ["=== 历史数据矩阵 ==="]
        history_lines.append(f"数据包缓冲区状态: {len(self.packet_buffer)} 个未完成的包")
        history_lines.append("")
        
        # 为了方便阅读，按时间倒序显示（最新的在前）
        for ts, matrix in reversed(list(self.data_history)): # reversed 使最新在前
            history_lines.append(f"--- 时间戳: {ts:.3f}s ---")
            if matrix is not None and matrix.size > 0:
                # === 修正：更健壮的矩阵格式化 ===
                try:
                    # 处理全为 NaN 的情况
                    if np.all(np.isnan(matrix)):
                         history_lines.append("[所有数据为 NaN]")
                    else:
                        # 显示矩阵布局说明
                        history_lines.append("矩阵布局: 行=复用器(MUX0-3), 列=通道(CH0-7)")
                        matrix_str = np.array2string(
                            matrix,
                            separator=', ',
                            precision=1,
                            suppress_small=True,
                            floatmode='fixed'
                        )
                        history_lines.append(matrix_str)
                except Exception as e: # 捕获所有可能的格式化异常
                    history_lines.append(f"[格式化错误: {type(e).__name__}: {e}]")
                    # 降级显示：使用更基础的 repr 或手动格式化
                    try:
                        # 尝试用 repr 显示
                        history_lines.append(repr(matrix))
                    except:
                        # 最后的后备方案
                        history_lines.append(f"[[矩阵数据 (无法格式化)]]")
            else:
                history_lines.append("[无效数据]")
            history_lines.append("") # 添加空行分隔
        self.data_textedit.setPlainText("\n".join(history_lines))
        self.log_message(f"更新显示: {timestamp:.3f}s, 矩阵形状: {current_matrix_2d.shape if current_matrix_2d is not None else 'None'}")
        # --- 文本显示更新结束 ---

    def log_message(self, message):
        timestamp = time.strftime("%Y-%m-%d %H:%M:%S")
        log_entry = f"[{timestamp}] {message}"
        logging.info(message)
        self.log_textedit.append(log_entry)
        # 限制日志行数
        if self.log_textedit.document().blockCount() > 500:
            cursor = self.log_textedit.textCursor()
            cursor.movePosition(QTextCursor.Start)
            cursor.movePosition(QTextCursor.Down, QTextCursor.KeepAnchor, 50)
            cursor.removeSelectedText()

    def clear_all_data(self):
        self.data_textedit.clear()
        self.plot_widget.clear_data()
        self.buffer_a.clear()
        self.buffer_b.clear()
        # === 新增：清除历史记录 ===
        self.data_history.clear()
        # === 清除数据包缓冲区 ===
        self.packet_buffer.clear()
        self.current_packet_id = None
        # === 重置Y轴范围设置 ===
        if not self.auto_scale_button.isChecked():
            # 如果是手动模式，切换回自动模式
            self.auto_scale_button.setChecked(True)
            self.toggle_auto_scale()
        # 更新热力图为零矩阵
        zero_matrix = np.zeros((NUM_MUX, MUX_CHANNELS))
        self.heatmap_widget.update_data(zero_matrix)
        # 动态调整热力图范围
        self.heatmap_widget.set_data_range(1200, 1400)
        # ======================
        self.start_time = time.time()
        self.last_update_time = 0
        self.log_message("已清除所有显示的数据")
    
    def validate_data(self, values_str):
        """验证数据完整性"""
        if len(values_str) != TOTAL_CHANNELS:
            return False
        
        # 检查数据范围合理性
        valid_count = 0
        for val_str in values_str:
            try:
                val = float(val_str.strip())
                if 0 <= val <= 10000:  # 假设合理范围
                    valid_count += 1
            except ValueError:
                continue
        
        # 如果超过80%的数据有效，则认为数据可用
        return valid_count / TOTAL_CHANNELS >= 0.8
    
    def cleanup_expired_packets(self):
        """清理过期的数据包"""
        current_time = time.time()
        expired_ids = []
        for packet_id, buffer_info in self.packet_buffer.items():
            if current_time - packet_id > 5.0:  # 5秒超时
                expired_ids.append(packet_id)
        
        for packet_id in expired_ids:
            del self.packet_buffer[packet_id]
            self.log_message(f"清理过期数据包 (ID: {packet_id})")
            
        # 如果当前包ID已过期，重置它
        if self.current_packet_id and self.current_packet_id not in self.packet_buffer:
            self.current_packet_id = None

    # === 修改：退出提示框标题 ===
    def closeEvent(self, event):
        """窗口关闭时的清理工作"""
        self.log_message("程序正在退出...")
        self.disconnect()
        # 显示成功退出的消息框
        msg_box = QMessageBox(self)
        msg_box.setIcon(QMessageBox.Icon.Information)
        msg_box.setWindowTitle("成功退出")
        msg_box.setText("程序已成功退出。")
        msg_box.setStandardButtons(QMessageBox.StandardButton.Ok)
        msg_box.exec()
        event.accept()
    # ========================

if __name__ == '__main__':
    # === PyQt6 QApplication 初始化 ===
    app = QApplication(sys.argv)
    app.setStyle('Fusion')
    window = MainWindow()
    # PyQt6 推荐使用 exec()
    sys.exit(app.exec())