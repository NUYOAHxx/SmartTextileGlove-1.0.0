import sys
import serial
import serial.tools.list_ports
import time
import threading
import logging
from datetime import datetime
import numpy as np
from collections import deque

# 配置日志
logging.basicConfig(
    level=logging.INFO,
    format='%(asctime)s - %(levelname)s - %(message)s',
    filename='serial_test.log'
)

class SerialTester:
    def __init__(self):
        self.port = None
        self.baudrates = [9600, 19200, 38400, 57600, 115200, 1000000]
        self.test_duration = 5  # 每个波特率测试5秒
        self.results = {}
        self.running = False
        
    def find_serial_ports(self):
        """查找可用的串口"""
        ports = serial.tools.list_ports.comports()
        available_ports = []
        for port in ports:
            try:
                s = serial.Serial(port.device, 9600, timeout=1)
                s.close()
                available_ports.append(port.device)
            except:
                continue
        return available_ports
    
    def test_baudrate(self, port, baudrate):
        """测试特定波特率"""
        result = {
            'baudrate': baudrate,
            'connection_success': False,
            'data_received': False,
            'bytes_received': 0,
            'error_count': 0,
            'test_duration': self.test_duration,
            'start_time': time.time(),
            'end_time': None
        }
        
        try:
            # 创建串口连接
            ser = serial.Serial(
                port=port,
                baudrate=baudrate,
                timeout=1,
                write_timeout=1,
                parity=serial.PARITY_NONE,
                stopbits=serial.STOPBITS_ONE,
                bytesize=serial.EIGHTBITS
            )
            
            result['connection_success'] = True
            logging.info(f"波特率 {baudrate} 连接成功")
            
            # 发送测试数据
            test_data = b"TEST_DATA_1234567890\n"
            ser.write(test_data)
            
            # 接收数据
            received_data = bytearray()
            error_count = 0
            start_time = time.time()
            
            while time.time() - start_time < self.test_duration:
                try:
                    if ser.in_waiting > 0:
                        data = ser.read(ser.in_waiting)
                        received_data.extend(data)
                        result['bytes_received'] += len(data)
                        
                        # 检查数据有效性
                        if len(data) > 0:
                            try:
                                # 尝试解码，检查是否有乱码
                                decoded = data.decode('utf-8', errors='strict')
                                if any(ord(c) > 127 for c in decoded):
                                    error_count += 1
                            except UnicodeDecodeError:
                                error_count += 1
                                
                except serial.SerialException as e:
                    logging.error(f"读取错误: {e}")
                    error_count += 1
                    time.sleep(0.1)
            
            result['error_count'] = error_count
            result['data_received'] = len(received_data) > 0
            result['actual_data_rate'] = result['bytes_received'] / self.test_duration
            result['error_rate'] = error_count / max(1, result['bytes_received'])
            
            ser.close()
            
        except serial.SerialException as e:
            logging.error(f"波特率 {baudrate} 连接失败: {e}")
            result['connection_success'] = False
            result['error_message'] = str(e)
        
        result['end_time'] = time.time()
        return result
    
    def run_comprehensive_test(self, port):
        """运行全面的波特率测试"""
        self.port = port
        self.results = {}
        
        logging.info(f"开始测试串口: {port}")
        print(f"开始测试串口: {port}")
        
        for baudrate in self.baudrates:
            print(f"测试波特率: {baudrate}")
            result = self.test_baudrate(port, baudrate)
            self.results[baudrate] = result
            
            # 短暂暂停
            time.sleep(1)
        
        self.generate_report()
    
    def generate_report(self):
        """生成测试报告"""
        report = []
        report.append("=" * 60)
        report.append("串口通信测试报告")
        report.append("=" * 60)
        report.append(f"测试时间: {datetime.now().strftime('%Y-%m-%d %H:%M:%S')}")
        report.append(f"测试串口: {self.port}")
        report.append("")
        
        report.append("波特率测试结果:")
        report.append("-" * 40)
        
        for baudrate, result in self.results.items():
            report.append(f"波特率: {baudrate}")
            report.append(f"  连接成功: {result['connection_success']}")
            if result['connection_success']:
                report.append(f"  接收数据: {result['data_received']}")
                report.append(f"  接收字节数: {result['bytes_received']}")
                report.append(f"  实际传输速率: {result['actual_data_rate']:.2f} B/s")
                report.append(f"  错误计数: {result['error_count']}")
                report.append(f"  误码率: {result['error_rate']:.6f}")
                if 'error_message' in result:
                    report.append(f"  错误信息: {result['error_message']}")
            else:
                report.append(f"  错误信息: {result.get('error_message', '未知错误')}")
            report.append("")
        
        # 分析可能的原因
        report.append("问题分析:")
        report.append("-" * 40)
        self.analyze_results(report)
        
        report.append("建议:")
        report.append("-" * 40)
        report.append("1. 检查硬件是否支持自动波特率检测")
        report.append("2. 验证固件端的默认波特率设置")
        report.append("3. 检查数据校验位和停止位设置")
        report.append("4. 确认电缆质量和连接稳定性")
        report.append("5. 考虑添加波特率自动检测功能")
        
        # 保存报告
        report_text = "\n".join(report)
        with open('serial_test_report.txt', 'w', encoding='utf-8') as f:
            f.write(report_text)
        
        print(report_text)
        logging.info("测试完成，报告已生成")
    
    def analyze_results(self, report):
        """分析测试结果"""
        successful_connections = [br for br, res in self.results.items() 
                                 if res['connection_success']]
        
        if len(successful_connections) > 1:
            report.append(f"多个波特率连接成功: {successful_connections}")
            report.append("可能原因:")
            report.append("1. 硬件自动协商机制: 设备可能支持自动波特率检测")
            report.append("2. 默认设置覆盖: 固件可能忽略客户端波特率设置")
            report.append("3. 错误检测机制缺失: 串口驱动可能未正确验证波特率")
            report.append("4. 缓冲区处理问题: 数据可能在不同波特率下都能被部分解析")
            
        elif len(successful_connections) == 1:
            report.append(f"唯一成功的波特率: {successful_connections[0]}")
            report.append("设备可能有固定的波特率设置")
            
        else:
            report.append("所有波特率测试均失败")
            report.append("可能原因:")
            report.append("1. 串口设备未就绪或故障")
            report.append("2. 电缆连接问题")
            report.append("3. 权限问题（Linux/Mac）")
            report.append("4. 驱动程序问题")
        
        # 检查误码率模式
        error_rates = []
        for br, res in self.results.items():
            if res['connection_success'] and res['data_received']:
                error_rates.append((br, res['error_rate']))
        
        if error_rates:
            report.append("")
            report.append("误码率分析:")
            for br, rate in sorted(error_rates, key=lambda x: x[1]):
                report.append(f"  波特率 {br}: {rate:.6f}")
            
            # 找出最佳波特率
            best_baudrate = min(error_rates, key=lambda x: x[1])[0]
            report.append(f"推荐使用波特率: {best_baudrate} (最低误码率)")

def main():
    tester = SerialTester()
    
    # 查找可用串口
    ports = tester.find_serial_ports()
    
    if not ports:
        print("未找到可用的串口设备")
        return
    
    print("找到的串口:")
    for i, port in enumerate(ports):
        print(f"{i+1}. {port}")
    
    # 选择要测试的串口
    if len(ports) == 1:
        selected_port = ports[0]
    else:
        try:
            choice = int(input("请选择要测试的串口编号: ")) - 1
            selected_port = ports[choice]
        except:
            print("无效选择，使用第一个串口")
            selected_port = ports[0]
    
    print(f"开始测试: {selected_port}")
    
    # 运行测试
    tester.run_comprehensive_test(selected_port)

if __name__ == "__main__":
    main()