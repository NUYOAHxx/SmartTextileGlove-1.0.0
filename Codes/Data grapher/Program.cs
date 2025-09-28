using System;
using System.Collections.Generic;
using System.Linq;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace DataGrapher
{
    /// <summary>
    /// 数据采集与可视化程序主入口
    /// 用于接收和处理智能手套传感器数据，包括电阻值、ECG信号和BNO姿态数据
    /// 提供实时数据显示、数据记录和TCP通信功能
    /// </summary>
    static class Program
    {
        /// <summary>
        /// 应用程序的主入口点
        /// </summary>
        [STAThread]
        static void Main()
        {
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new SleeveResistance());
        }
    }
}
