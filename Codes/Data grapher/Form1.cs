using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Data;
using System.Drawing;
using System.Linq;
using System.Text;
using System.Threading.Tasks;
using System.IO.Ports;
using System.Windows.Forms;
using System.Net.Configuration;
using System.IO;
using System.Threading;
using System.Diagnostics;
using System.Drawing.Text;
using System.Globalization;
using System.Windows.Forms.VisualStyles;
using SimpleTCP;
using CsvHelper;

namespace DataGrapher
{
    /// <summary>
    /// 主窗体类，用于处理智能袖套传感器数据的采集、显示和记录
    /// 该程序通过串口接收传感器数据（包括电阻值、ECG、心率传感器BNO数据），
    /// 支持按预定义场景定时采集数据到CSV文件，并将处理后的手部数据发送到Unity进行可视化
    /// </summary>
    public partial class SleeveResistance : Form
    {
        // 全局计数器，用于TCP数据发送控制
        public int Counter = 0;  

        // 私有成员变量分组

        #region 串口通信相关成员
        /// <summary>
        /// 默认串口名称
        /// </summary>
        private string portName = "COM1";
        /// <summary>
        /// 串口对象
        /// </summary>
        private SerialPort serialPort;
        /// <summary>
        /// 串口波特率，设置为1Mbps高速通信
        /// </summary>
        private int BAUDRATE = 1000000;
        /// <summary>
        /// 串口读取超时时间（毫秒）
        /// </summary>
        private int READ_TIMEOUT = 300;
        #endregion

        #region 消息读取和处理相关成员
        /// <summary>
        /// 当前接收的完整数据消息（92字节）
        /// </summary>
        private List<byte> message = new List<byte>();
        /// <summary>
        /// 用于数据对齐的临时缓冲区
        /// </summary>
        private List<byte> dummy_message = new List<byte>();
        /// <summary>
        /// 标志是否找到数据包起始位置
        /// </summary>
        private bool found_starting_point = false;
        /// <summary>
        /// 消息计数器，用于控制日志输出频率
        /// </summary>
        private int msg_counter = 0;
        /// <summary>
        /// 标志是否开始数据采集（根据场景时间表控制）
        /// </summary>
        private bool collect = false;
        /// <summary>
        /// 空的字符串数组，用于串口断开时清空显示
        /// </summary>
        string[] empty = new string[50];
        #endregion

        #region 文件I/O相关成员
        /// <summary>
        /// 数据日志文件的完整路径
        /// </summary>
        private string log_data_filepath = "";
        /// <summary>
        /// 场景配置文件路径
        /// </summary>
        private string scenario_filepath = "";
        /// <summary>
        /// 存储场景配置的DataTable（场景名称和开始时间）
        /// </summary>
        DataTable scenario_data_table = new DataTable();
        /// <summary>
        /// 标志文件是否已正确关闭
        /// </summary>
        private bool written = false;
        /// <summary>
        /// 标志是否已指定日志文件路径
        /// </summary>
        private bool file_specified = false;
        #endregion

        #region 场景管理相关成员
        /// <summary>
        /// 当前活动的场景名称
        /// </summary>
        private string current_scenario_string = "None";
        /// <summary>
        /// 下一个场景的开始时间
        /// </summary>
        private string next_scenario_start_time = "00:00:00";
        /// <summary>
        /// 当前场景在数据表中的索引
        /// </summary>
        private int scenario_index = 0;
        #endregion

        #region 时间管理相关成员
        /// <summary>
        /// 当前系统时间
        /// </summary>
        private DateTime current_time = DateTime.Now;
        /// <summary>
        /// 最近接收消息的时间戳
        /// </summary>
        private DateTime msg_rcv = DateTime.Now;
        /// <summary>
        /// 下一个场景开始的时间点
        /// </summary>
        private DateTime next_start_time = DateTime.Now;
        #endregion

        #region UI控件相关成员
        /// <summary>
        /// 存储所有引脚值显示文本框的列表（未使用，代码中有相关注释）
        /// </summary>
        private List<Control> pinTexts = new List<Control>();
        #endregion

        #region TCP通信相关成员
        /// <summary>
        /// TCP客户端，用于向Unity发送处理后的手部数据
        /// </summary>
        SimpleTcpClient client;
        #endregion

        #region 数据模型定义
        /// <summary>
        /// 计算手部姿态的数据模型类
        /// 用于从CSV文件中读取Unity演示数据
        /// </summary>
        public class calculatedhand
        {
            /// <summary>
            /// 拇指弯曲角度
            /// </summary>
            public double Thumbs { get; set; }
            /// <summary>
            /// 食指弯曲角度
            /// </summary>
            public double Point { get; set; }
            /// <summary>
            /// 中指弯曲角度
            /// </summary>
            public double Middle { get; set; }
            /// <summary>
            /// 无名指弯曲角度
            /// </summary>
            public double Ring { get; set; }
            /// <summary>
            /// 小指弯曲角度
            /// </summary>
            public double Pinky { get; set; }
        }
        #endregion

        #region 构造函数和初始化
        /// <summary>
        /// 窗体构造函数
        /// 初始化组件并枚举可用COM端口
        /// </summary>
        public SleeveResistance()
        {
            InitializeComponent();

            // 枚举COM端口并更新组合框显示
            enumerateCOMPorts();    

            /* 注释掉的代码：用于自动获取所有_value后缀的文本框
            pinTexts = GetAll(this, typeof(TextBox));
            foreach(TextBox t in pinTexts)
            {
                //Console.WriteLine(t.Name);
            }*/
        }

        /* 注释掉的辅助方法：递归获取指定类型的控件
        /// <summary>
        /// 递归获取窗体中所有指定类型的控件
        /// </summary>
        /// <param name="control">父控件</param>
        /// <param name="type">控件类型</param>
        /// <returns>符合条件的控件列表</returns>
        private List<Control> GetAll(Control control, Type type)
        {
            var controls = control.Controls.Cast<Control>();

            var control_list = controls.SelectMany(ctrl => GetAll(ctrl, type))
                                      .Concat(controls)
                                      .Where(c => c.GetType() == type)
                                      .Where(c => c.Name.Contains("_value"));

            return control_list.ToList();
        }*/
        #endregion

        #region 串口端口管理
        /// <summary>
        /// 枚举系统中的所有可用COM端口并更新UI组合框
        /// </summary>
        private void enumerateCOMPorts()
        {
            string[] ports = SerialPort.GetPortNames();
            com_ports.DataSource = ports;
        }
        #endregion

        #region 串口数据处理
        /// <summary>
        /// 串口数据接收事件处理程序
        /// 这是程序的核心数据处理逻辑
        /// </summary>
        /// <param name="sender">事件发送者</param>
        /// <param name="e">串口数据接收事件参数</param>
        private void serialDataHandler(object sender, SerialDataReceivedEventArgs e)
        {
            // 记录接收时间
            msg_rcv = DateTime.Now;
            
            // 检查是否满足数据采集条件并更新状态指示
            if (found_starting_point && collect && file_specified && statusStrip1.BackColor != Color.Green)
            {
                statusStrip1.BackColor = Color.Green;
                timer1.Enabled = true; // 启用TCP数据发送定时器
            }
            
            SerialPort sData = sender as SerialPort;

            string[] data;
            string[] ordered_data;

            try
            {
                // 对齐并读取完整的数据包（92字节）
                alignAndRead(sData, 92);

                // 验证接收到的数据包完整性
                if((message.Count == 92) && (message[91] == 10)) // 最后字节应该是LF(10)
                {
                    // 解码原始字节数据为数值字符串数组
                    data = decodeData(message.ToArray());
                    if(data != null)
                    {
                        // 重新排序数据以匹配UI显示和日志格式
                        ordered_data = orderData(data);
                    }
                    else
                    {
                        found_starting_point = false;
                        ordered_data = empty;
                    }
                    
                    message.Clear(); // 清空消息缓冲区
                }
                else
                {
                    // 数据包损坏，重置对齐状态
                    found_starting_point = false;
                    this.Invoke((MethodInvoker)delegate { consoleBox.AppendText("Corrupt data recieved\r\n"); });
                    ordered_data = empty;
                    message.Clear();
                }

                // 根据不同状态处理接收到的数据
                if (program_timer.Enabled && found_starting_point && collect && file_specified)
                {
                    // 场景采集模式：记录数据到文件并更新显示
                    string data_line = current_scenario_string + "," + 
                                     msg_rcv.ToString("HH:mm:ss.fff") + "," + 
                                     String.Join(",", ordered_data);
                    StreamWriterWrapper.Instance.WriteLine(log_data_filepath, data_line);

                    // 在UI线程中更新引脚值显示
                    this.Invoke((MethodInvoker)delegate { updatePinValues(ordered_data); });
                 

                    // 每10个消息输出一次日志
                    if (msg_counter % 10 == 0)
                    {
                        this.Invoke((MethodInvoker)delegate { 
                            consoleBox.AppendText("New Data Added to Scenario: " + current_scenario_string + "\r\n"); 
                        });
                        msg_counter = 0;
                    }

                    msg_counter++;
                }
                else if (!file_specified)
                {
                    // 未指定日志文件：仅显示数据但不记录
                    if (msg_counter % 5 == 0)
                    {
                        this.Invoke((MethodInvoker)delegate { 
                            consoleBox.AppendText("Data Incoming, but no log file specified...please specify a log file now\r\n"); 
                        });
                        msg_counter = 0;
                    }
                    msg_counter++;
                    this.Invoke((MethodInvoker)delegate { updatePinValues(ordered_data); });
                }
                else
                {
                    //if (msg_counter % 5 == 0)
                    //{
                    //    this.Invoke((MethodInvoker)delegate { consoleBox.AppendText("Data Incoming\r\n"); });
                    //    msg_counter = 0;
                    //}
                    //msg_counter++;

                    this.Invoke((MethodInvoker)delegate { updatePinValues(ordered_data); });
                }

            }
            catch(Exception ex)
            {
                // 异常处理：输出到控制台
                Console.WriteLine(ex.Message + ':' + ex.StackTrace);
            }
        }

        /// <summary>
        /// 重新排序解码后的数据数组
        /// 将原始数据重新排列以匹配UI控件索引和日志格式要求
        /// </summary>
        /// <param name="data">解码后的原始数据数组</param>
        /// <returns>重新排序后的数据数组</returns>
        private string[] orderData(string[] data)
        {
            string[] ordered_data = new string[data.Length];

            // 重新映射电阻通道数据（P0-P31）
            ordered_data[0] = data[3];   // P0
            ordered_data[1] = data[7];   // P1
            ordered_data[2] = data[11];  // P2
            ordered_data[3] = data[15];  // P3
            ordered_data[4] = data[31];  // P4
            ordered_data[5] = data[27];  // P5

            ordered_data[6] = data[23];  // P6
            ordered_data[7] = data[19];  // P7
            ordered_data[8] = data[2];   // P8
            ordered_data[9] = data[6];   // P9
            ordered_data[10] = data[10]; // P10
            ordered_data[11] = data[14]; // P11
            ordered_data[12] = data[30]; // P12

            ordered_data[13] = data[26]; // P13
            ordered_data[14] = data[22]; // P14
            ordered_data[15] = data[18]; // P15
            ordered_data[16] = data[16]; // P16
            ordered_data[17] = data[20]; // P17
            ordered_data[18] = data[24]; // P18

            ordered_data[19] = data[28]; // P19
            ordered_data[20] = data[12]; // P20
            ordered_data[21] = data[8];  // P21
            ordered_data[22] = data[4];  // P22
            ordered_data[23] = data[0];  // P23
            ordered_data[24] = data[17]; // P24
            ordered_data[25] = data[21]; // P25

            ordered_data[26] = data[25]; // P26
            ordered_data[27] = data[29]; // P27
            ordered_data[28] = data[13]; // P28
            ordered_data[29] = data[9];  // P29
            ordered_data[30] = data[5];  // P30
            ordered_data[31] = data[1];  // P31

            // ECG数据（P32）
            ordered_data[32] = data[32];

            // BNO传感器数据（P33-P43）
            // 加速度计数据 (AX, AY, AZ)
            ordered_data[33] = data[33];
            ordered_data[34] = data[34];
            ordered_data[35] = data[35];
            // 四元数数据 (QW, QX, QY, QZ)
            ordered_data[36] = data[36];
            ordered_data[37] = data[37];
            ordered_data[38] = data[38];
            ordered_data[39] = data[39];
            // 其他BNO数据 (CS, CA, CG, CM)
            ordered_data[40] = data[40];
            ordered_data[41] = data[41];
            ordered_data[42] = data[42];
            ordered_data[43] = data[43];

            return ordered_data;
        }

        /// <summary>
        /// 数据包对齐和读取核心算法
        /// 通过寻找CRLF(13,10)结束符来对齐数据包起始位置
        /// 确保读取到完整的92字节数据包
        /// </summary>
        /// <param name="sData">串口对象</param>
        /// <param name="msg_length">期望的消息长度（92字节）</param>
        private void alignAndRead(SerialPort sData, int msg_length)
        {
            byte[] message_bytes = new byte[1];
            byte current_byte = 0xFF;
            int endPacketCounter = 0;
            int indexOfFirstPacketEnd = 0;
            int indexOfSecondPacketEnd = 0;
            
            // 第一阶段：寻找数据包对齐窗口
            // 通过检测连续的两个CRLF序列来确定92字节数据包的起始位置
            while (!found_starting_point)
            {
                sData.Read(message_bytes, 0, 1);
                current_byte = message_bytes[0];
                
                dummy_message.Add(current_byte);
                
                // 检测第二个数据包结束标志
                if (endPacketCounter == 1 && current_byte == 10) // LF
                {
                    if (dummy_message[dummy_message.Count - 2] == 13) // CR
                    {
                        indexOfSecondPacketEnd = dummy_message.Count - 2;
                        // 检查两个CRLF之间的距离是否正好是消息长度
                        if ((indexOfSecondPacketEnd - indexOfFirstPacketEnd) == msg_length)
                        {
                            found_starting_point = true;
                            endPacketCounter = 2;
                            this.Invoke((MethodInvoker)delegate { 
                                consoleBox.AppendText("Found the align pack \r\n"); 
                            });
                            dummy_message.Clear();
                            break;
                        }
                        else
                        {
                            // 窗口大小不匹配，更新第一个结束位置为当前
                            indexOfFirstPacketEnd = dummy_message.Count - 2;
                            indexOfSecondPacketEnd = 0;
                        }
                    }
                }
                else if (current_byte == 10) // 发现LF，开始计数
                {
                    this.Invoke((MethodInvoker)delegate { consoleBox.AppendText("Align with 10 \r\n"); });

                    if (dummy_message[dummy_message.Count - 2] == 13) // 前一个字节是CR
                    {
                        endPacketCounter = 1;
                        indexOfFirstPacketEnd = dummy_message.Count - 2;
                    }
                }
            }

            // 第二阶段：读取完整的消息数据
            // 现在已经对齐，从正确位置读取92个字节
            while (message.Count < msg_length)
            {
                sData.Read(message_bytes, 0, 1);
                current_byte = message_bytes[0];
                message.Add(current_byte);
            }
        }

        /// <summary>
        /// 解码接收到的原始字节数据
        /// 将二进制数据转换为可读的数值字符串
        /// 数据格式：64字节电阻值 + 4字节ECG + 22字节BNO传感器数据 = 92字节
        /// </summary>
        /// <param name="message">原始字节数组</param>
        /// <returns>解码后的数值字符串数组</returns>
        private string[] decodeData(byte[] message)
        {
            List<string> decoded = new List<string>();

            // 提取各部分数据
            byte[] resistances = new byte[64];
            Array.Copy(message, 0, resistances, 0, resistances.Length); // 前64字节：32个16位电阻值

            byte[] ecg = new byte[4];
            Array.Copy(message, 64, ecg, 0, ecg.Length); // 第65-68字节：32位ECG值

            byte[] bno = new byte[22];
            Array.Copy(message, 68, bno, 0, bno.Length); // 第69-90字节：11个16位BNO传感器值

            byte lsb, lsb8, msb16, msb24;
            ushort num_combined_2byte;
            uint num_combined_4byte;

            #region 解码电阻值（32个16位值）
            // 每个电阻值由2个字节组成，低字节在前，高字节在后
            int j = 0;
            for (int i = 0; i < resistances.Length / 2; i++)
            {
                j = i * 2;
                lsb = resistances[j];      // 低字节
                lsb8 = resistances[j + 1]; // 高字节

                // 组合成16位无符号整数：高字节左移8位 | 低字节
                num_combined_2byte = (ushort)((lsb8 << 8) | (lsb));
                decoded.Add(num_combined_2byte.ToString());
            }
            #endregion

            #region 解码ECG值（32位值）
            // ECG使用32位整数，大端序（高字节在前）
            lsb = ecg[0];     // 最低字节
            lsb8 = ecg[1];    // 次低字节
            msb16 = ecg[2];   // 次高字节
            msb24 = ecg[3];   // 最高字节

            // 组合成32位无符号整数
            num_combined_4byte = (uint)(msb24 << 24 | ((msb16 << 16) | ((lsb8 << 8) | (lsb))));
            decoded.Add(num_combined_4byte.ToString());
            #endregion

            #region 解码BNO传感器数据（11个16位值）
            // BNO数据也使用16位整数格式，与电阻值相同
            j = 0;
            for (int i = 0; i < bno.Length / 2; i++)
            {
                j = i * 2;
                lsb = bno[j];
                lsb8 = bno[j + 1];

                num_combined_2byte = (ushort)((lsb8 << 8) | (lsb));
                decoded.Add(num_combined_2byte.ToString());
            }
            #endregion

            // 总共：32(电阻) + 1(ECG) + 11(BNO) = 44个数值
            return decoded.ToArray();
        }

        /// <summary>
        /// 更新UI中所有引脚值显示文本框
        /// 将解码和排序后的数据更新到对应的显示控件
        /// </summary>
        /// <param name="data">排序后的数据数组</param>
        private void updatePinValues(string[] data)
        {
            // TODO: 可以通过反射或LINQ更优雅地实现此功能，而不是硬编码每个控件

            // 更新32个电阻通道显示 (P0-P31)
            P0_value.Text = data[0];
            P1_value.Text = data[1];
            P2_value.Text = data[2];
            P3_value.Text = data[3];
            P4_value.Text = data[4];
            P5_value.Text = data[5];
            P6_value.Text = data[6];
            P7_value.Text = data[7];
            P8_value.Text = data[8];
            P9_value.Text = data[9];
            P10_value.Text = data[10];
            P11_value.Text = data[11];
            P12_value.Text = data[12];
            P13_value.Text = data[13];
            P14_value.Text = data[14];
            P15_value.Text = data[15];
            P16_value.Text = data[16];
            P17_value.Text = data[17];
            P18_value.Text = data[18];
            P19_value.Text = data[19];
            P20_value.Text = data[20];
            P21_value.Text = data[21];
            P22_value.Text = data[22];
            P23_value.Text = data[23];
            P24_value.Text = data[24];
            P25_value.Text = data[25];
            P26_value.Text = data[26];
            P27_value.Text = data[27];
            P28_value.Text = data[28];
            P29_value.Text = data[29];
            P30_value.Text = data[30];
            P31_value.Text = data[31];

            // 注意：BNO数据（P32-P43）的显示控件可能在UI设计中未完全实现
        }
        #endregion

        #region 空的事件处理方法（UI布局相关）
        // 这些方法由设计器生成，通常为空实现
        private void tableLayoutPanel1_Paint(object sender, PaintEventArgs e)
        {
        }

        private void tableLayoutPanel4_Paint(object sender, PaintEventArgs e)
        {
        }

        private void tableLayoutPanel5_Paint(object sender, PaintEventArgs e)
        {
        }
        #endregion

        #region 串口连接管理
        /// <summary>
        /// 连接/断开串口按钮点击事件处理程序
        /// 切换串口连接状态
        /// </summary>
        /// <param name="sender">事件发送者</param>
        /// <param name="e">事件参数</param>
        private void connect_disconnect_button_Click(object sender, EventArgs e)
        {
            // 如果串口对象未初始化，创建新的串口实例
            if(serialPort == null)
            {
                serialPort = new SerialPort(portName, BAUDRATE, Parity.None, 8, StopBits.One);
                serialPort.DataReceived += new SerialDataReceivedEventHandler(serialDataHandler);
                serialPort.ReadTimeout = READ_TIMEOUT;
            }

            if (!serialPort.IsOpen)
            {
                // 打开串口连接
                bool port_connection_success = false;

                // 重试机制：如果打开失败则重试
                while (!port_connection_success)
                {
                    
                    serialPort.Open();
                    serialPort.DiscardInBuffer();
                    this.Invoke((MethodInvoker)delegate { consoleBox.AppendText("Opening serial port...\r\n"); });

                    if (serialPort.IsOpen) port_connection_success = true;
                    else this.Invoke((MethodInvoker)delegate { consoleBox.AppendText("Cannot open port, trying again..."); });

                }

                this.Invoke((MethodInvoker)delegate { consoleBox.AppendText("Opened\r\n"); });
            }
            else
            {
                // 关闭串口连接
                serialPort.Close();
                this.Invoke((MethodInvoker)delegate { consoleBox.AppendText("Closed serial port\r\n"); });
                
                // 清空显示
                updatePinValues(empty);
                serialPort.Dispose();
                serialPort = null;
            }
        }

        /// <summary>
        /// COM端口选择组合框变化事件
        /// 更新当前选中的端口名称
        /// </summary>
        /// <param name="sender"></param>
        /// <param name="e"></param>
        private void com_ports_SelectedIndexChanged(object sender, EventArgs e)
        {
            portName = com_ports.SelectedItem.ToString();
        }
        #endregion

        #region 日志文件管理
        /// <summary>
        /// CSV文件路径文本框按键事件
        /// 按Enter键确认文件路径
        /// </summary>
        /// <param name="sender"></param>
        /// <param name="e"></param>
        private void csv_file_path_TextChanged(object sender, KeyEventArgs e)
        {
            if(e.KeyCode == Keys.Enter)
            {
                if (csv_file_path.Text != "")
                {
                    log_data_filepath = csv_file_path.Text + ".csv";
                    log_data_filepath = Path.GetFullPath(log_data_filepath);
                    consoleBox.AppendText("Log File: " + log_data_filepath + "\n");
                    file_specified = true;

                // 如果文件不存在，创建新文件并写入CSV头部
                if (!File.Exists(log_data_filepath))
                {
                    // CSV文件头：包含场景、时间、32个电阻通道、ECG、BNO传感器数据
                    // TODO: 需要确认BNO数据的具体含义并更新头部注释
                    StreamWriterWrapper.Instance.WriteLine(log_data_filepath, 
                        "Scenario,Time,P0,P1,P2,P3,P4,P5,P6,P7,P8,P9,P10,P11,P12,P13,P14,P15," +
                        "P16,P17,P18,P19,P20,P21,P22,P23,P24,P25,P26,P27,P28,P29,P30,P31," +
                        "ECG,AX,AY,AZ,QW,QX,QY,QZ,CS,CA,CG,CM");
                }
            }
            else
            {
                consoleBox.AppendText("Log File Path Cannot be Empty");
            }
        }
        #endregion

        #region 窗体生命周期管理
        /// <summary>
        /// 窗体关闭事件处理程序
        /// 确保日志文件正确关闭
        /// </summary>
        /// <param name="sender"></param>
        /// <param name="e"></param>
        private void SleeveResistance_FormClosing(object sender, FormClosingEventArgs e)
        {
            if (!written)
            {
                StreamWriterWrapper.Instance.Dispose();
            }
        }

        /// <summary>
        /// 窗体加载事件（目前为空实现）
        /// </summary>
        /// <param name="sender"></param>
        /// <param name="e"></param>
        private void SleeveResistance_Load(object sender, EventArgs e)
        {

        }

        private void csv_submit_Click(object sender, EventArgs e)
        {
            if(csv_file_path.Text != "")
            {
                log_data_filepath = csv_file_path.Text + ".csv";
                log_data_filepath = Path.GetFullPath(log_data_filepath);
                consoleBox.AppendText("Log File: " + log_data_filepath + "\n");
                file_specified = true;

                if (!File.Exists(log_data_filepath))
                {
                    //TODO{update this to also include accelerations?}
                    StreamWriterWrapper.Instance.WriteLine(log_data_filepath, "Scenario,Time,P0,P1,P2,P3,P4,P5,P6,P7,P8,P9,P10,P11,P12,P13,P14,P15,P16,P17,P18,P19,P20,P21,P22,P23,P24,P25,P26,P27,P28,P29,P30,P31,ECG,AX,AY,AZ,QW,QX,QY,QZ,CS,CA,CG,CM");
                    //sw.WriteLine("W,X,Y,Z");
                }
            }
            else
            {
                consoleBox.AppendText("Log File Path Cannot be Empty");
            }



        }
        #endregion

        #region 场景定时管理
        /// <summary>
        /// 程序主定时器滴答事件
        /// 控制场景切换和数据采集时机
        /// 每秒检查一次当前时间与下一个场景开始时间的比较
        /// </summary>
        /// <param name="sender"></param>
        /// <param name="e"></param>
        private void program_timer_Tick(object sender, EventArgs e)
        {
            current_time = DateTime.Now;
            computer_time.Text = current_time.ToString("HH:mm:ss");

            // 检查是否到达下一个场景的开始时间
            if(DateTime.Compare(current_time, next_start_time) > 0)
            {
                collect = true; // 开始数据采集
                
                // 检查是否还有更多场景且当前场景不是停止指令
                if(scenario_index < scenario_data_table.Rows.Count && 
                   (scenario_data_table.Rows[scenario_index][0].ToString() != "Stop" && 
                    scenario_data_table.Rows[scenario_index][0].ToString() != "stop"))
                {
                    // 更新当前场景显示
                    current_scenario.Text = scenario_data_table.Rows[scenario_index][0].ToString();
                    current_scenario_string = current_scenario.Text;
                    
                    if (scenario_index < scenario_data_table.Rows.Count - 1)
                    {
                        // 更新下一个场景信息
                        next_scenario.Text = scenario_data_table.Rows[scenario_index + 1][0].ToString();
                        next_scenario_start_time = scenario_data_table.Rows[scenario_index+1][1].ToString();
                        next_scenario_countdown.Text = scenario_data_table.Rows[scenario_index][1].ToString();
                        current_scenario_timer.Text = scenario_data_table.Rows[scenario_index + 1][1].ToString();
                    }
                    else if (scenario_data_table.Rows[scenario_index][0].ToString() == "Stop" || 
                            scenario_data_table.Rows[scenario_index][0].ToString() == "stop")
                    {
                        // 遇到停止指令，结束整个采集过程
                        program_timer.Stop();
                        collect = false;
                        StreamWriterWrapper.Instance.Dispose();
                        written = true;
                        this.Invoke((MethodInvoker)delegate { consoleBox.AppendText("Collection Finished"); });
                        statusStrip1.BackColor = Color.Red;
                        timer1.Enabled = false;
                    }

                    scenario_index++; // 推进到下一个场景
                    
                    // 解析下一个场景的开始时间
                    next_start_time = DateTime.ParseExact(next_scenario_start_time, "HH:mm:ss", 
                                                        CultureInfo.GetCultureInfo("en-US"));
                }
            }
        }

        /// <summary>
        /// 开始按钮点击事件
        /// 初始化场景序列并启动主定时器
        /// </summary>
        /// <param name="sender"></param>
        /// <param name="e"></param>
        private void start_button_Click(object sender, EventArgs e)
        {
            try
            {
                // 重置场景索引
                scenario_index = 0;
                current_scenario.Text = current_scenario_string;
                
                // 设置初始显示
                next_scenario.Text = scenario_data_table.Rows[scenario_index][0].ToString();
                next_scenario_start_time = scenario_data_table.Rows[scenario_index][1].ToString();
                current_scenario_timer.Text = next_scenario_start_time;
                
                // 启动主定时器
                program_timer.Start();
            }
            catch(IndexOutOfRangeException ex)
            {
                // 场景文件加载异常处理
                consoleBox.AppendText("Problem loading scenario list...please make sure you have specified a scenario configuration file\r\n");
            }

            // 设置第一个场景的开始时间
            next_start_time = DateTime.ParseExact(next_scenario_start_time, "HH:mm:ss", 
                                                CultureInfo.GetCultureInfo("en-US"));
        }






        #region 场景文件加载
        /// <summary>
        /// 场景文件选择按钮点击事件
        /// 打开文件对话框并加载场景配置文件
        /// </summary>
        /// <param name="sender"></param>
        /// <param name="e"></param>
        private void scenario_file_chooser_Click(object sender, EventArgs e)
        {
            if (openFileDialog1.ShowDialog() == DialogResult.OK)
            {
                scenario_filepath = openFileDialog1.FileName;
                chosen_scenario_file.Text = scenario_filepath;
            }

            // 初始化场景数据表
            scenario_data_table = new DataTable();
            scenario_data_table.Columns.Add("Scenario Name:");
            scenario_data_table.Columns.Add("Start Time:");
            string filePath = scenario_filepath;
            StreamReader streamReader = new StreamReader(filePath);
            string[] totalData = new string[File.ReadAllLines(filePath).Length];
            while (!streamReader.EndOfStream)
            {
                totalData = streamReader.ReadLine().Split(',');
                scenario_data_table.Rows.Add(totalData[0], totalData[1]);
            }
            dataGridView1.DataSource = scenario_data_table;
        }

        private void tableLayoutPanel5_Paint(object sender, PaintEventArgs e)
        {

        }

        private void stop_button_Click(object sender, EventArgs e)
        {

            program_timer.Stop();
            if(!written) StreamWriterWrapper.Instance.Dispose();
            written = true;
        }

        #region UI事件（空实现）
        /// <summary>
        /// 状态栏点击事件（空实现）
        /// </summary>
        private void statusStrip1_ItemClicked(object sender, ToolStripItemClickedEventArgs e)
        {
        }
        #endregion

        #region TCP数据发送到Unity
        /// <summary>
        /// TCP数据发送定时器滴答事件
        /// 负责将处理后的手部姿态数据发送到Unity进行实时可视化
        /// 当前实现使用预录制的CSV演示数据
        /// </summary>
        /// <param name="sender"></param>
        /// <param name="e"></param>
        private void timer1_Tick(object sender, EventArgs e)
        {
            if (Counter == 0)
            {
                // 首次运行：初始化TCP客户端连接
                Counter = 1;
                client = new SimpleTcpClient();
                client.Delimiter = 0x13;//enter
                client.StringEncoder = Encoding.UTF8;
                //client.DataReceived += Client_DataReceived;
                client.Connect("127.0.0.1", Convert.ToInt32("3000"));
            }
            else
            {
                Counter++;
                //client.WriteLine("p2,p3,p4,p5,p6,p7,p8,p9,p10,p11,p12,p18,p19,p20,p21,p22,p23,p24,p25,p26,p27,p28,p29,frame");//, TimeSpan.FromSeconds(1));
                var reader = new StreamReader(@"C:\Users\Arvin\Dropbox\2019-2020\projects\Shared\ECE\Prof. Servati\github\Datafeed\Datafeed1\V1\UnityDatafeedV1.0\Unity\Assets\exp100demo.csv");
                var csv = new CsvReader(reader, System.Globalization.CultureInfo.CurrentCulture);
                csv.Configuration.HasHeaderRecord = false;
                var record = csv.GetRecords<calculatedhand>();
                List<calculatedhand> records = record.ToList();
                const int number_of_data = 1148;

                if (Counter < number_of_data)
                {
                    client.WriteLine(records[Counter].Thumbs.ToString()+","+ records[Counter].Point.ToString()+","+ records[Counter].Middle.ToString()+","+ records[Counter].Ring.ToString()+","+ records[Counter].Pinky.ToString()+", frame:\n");
                }
                else
                {
                    timer1.Enabled = false;
                }
            }

        }

        /// <summary>
        /// SQL提交按钮点击事件（误命名，实际用于启动Unity数据发送）
        /// 启用TCP数据发送定时器，开始向Unity发送演示数据
        /// </summary>
        /// <param name="sender"></param>
        /// <param name="e"></param>
        private void sql_submit_Click(object sender, EventArgs e)
        {
            timer1.Enabled = true;
        }
    }
}
