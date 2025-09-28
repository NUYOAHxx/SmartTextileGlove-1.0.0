using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace DataGrapher
{
    /// <summary>
    /// 流写入器包装类 - 单例模式实现
    /// 用于高效批量写入数据到文件，减少频繁的文件I/O操作
    /// 在应用程序关闭时将所有缓冲数据一次性写入对应文件
    /// </summary>
    public sealed class StreamWriterWrapper
    {
        private static readonly StreamWriterWrapper instance = new StreamWriterWrapper();

        // https://csharpindepth.com/Articles/Singleton#lazy
        // Fourth version
        static StreamWriterWrapper()
        {
        }

        public static StreamWriterWrapper Instance
        {
            get
            {
                return instance;
            }
        }

        Dictionary<string, StringBuilder> lines = new Dictionary<string, StringBuilder>();

        public void WriteLine(string FilePath, string Line)
        {
            if (!lines.ContainsKey(FilePath))
            {
                lines[FilePath] = new StringBuilder();
            }

            lines[FilePath].AppendLine(Line);
        }

        // must get called by SleeveResistanceGrapher.form_closing()
        public void Dispose()
        {
            foreach (KeyValuePair<string, StringBuilder> kvp in lines)
            {
                using (StreamWriter sw = File.AppendText(kvp.Key))
                {
                    sw.Write(kvp.Value.ToString());
                }
            }
        }
    }
}