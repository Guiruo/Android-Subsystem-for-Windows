using System.Runtime.InteropServices;

namespace SurfaceTabletMode;

/// <summary>
/// 给窗口设置 AppUserModel 属性，强制任务栏右键菜单顶部显示中文名「Windows 工作区设置」。
/// 非打包应用光靠 exe 版本信息不够，任务栏命名走 Shell 属性存储。
/// 属性键均为 System.AppUserModel.* 一组，FMTID {9F4C2855-9F79-4B39-A8D0-E1D42DE1D5F3}：
/// RelaunchCommand PID 2、RelaunchIconResource PID 3、
/// RelaunchDisplayNameResource PID 4、ID PID 5。
/// </summary>
internal static class AppUserModel
{
    private const string AppId = "Guiruo.WindowsWorkspace";
    private const string DisplayName = "Windows 工作区设置";

    private static readonly Guid AppUserModelFmtId =
        new("9F4C2855-9F79-4B39-A8D0-E1D42DE1D5F3");

    [StructLayout(LayoutKind.Sequential)]
    private struct PropertyKey
    {
        public Guid FmtId;
        public uint Pid;

        public PropertyKey(uint pid)
        {
            FmtId = AppUserModelFmtId;
            Pid = pid;
        }
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct PropVariant
    {
        public ushort Vt;
        public ushort Reserved1;
        public ushort Reserved2;
        public ushort Reserved3;
        public IntPtr Pointer;
        public IntPtr Pointer2;
    }

    [ComImport]
    [Guid("886D8EEB-8CF2-4446-8D02-CDBA1DBDCF99")]
    [InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    private interface IPropertyStore
    {
        [PreserveSig] int GetCount(out uint count);
        [PreserveSig] int GetAt(uint index, out PropertyKey key);
        [PreserveSig] int GetValue(ref PropertyKey key, out PropVariant value);
        [PreserveSig] int SetValue(ref PropertyKey key, ref PropVariant value);
        [PreserveSig] int Commit();
    }

    [DllImport("shell32.dll")]
    private static extern int SHGetPropertyStoreForWindow(
        IntPtr hwnd, ref Guid iid, out IPropertyStore propertyStore);

    [DllImport("shell32.dll", CharSet = CharSet.Unicode)]
    private static extern int SetCurrentProcessExplicitAppUserModelID(string appId);

    /// <summary>进程级 AppUserModel ID，须在创建窗口前调用。</summary>
    public static void SetProcessId()
    {
        try { SetCurrentProcessExplicitAppUserModelID(AppId); }
        catch { }
    }

    /// <summary>窗口级属性：显示名、图标、重新启动命令。失败静默跳过。</summary>
    public static void ApplyToWindow(IntPtr hwnd)
    {
        if (hwnd == IntPtr.Zero) return;
        IPropertyStore? store = null;
        try
        {
            var iid = typeof(IPropertyStore).GUID;
            if (SHGetPropertyStoreForWindow(hwnd, ref iid, out store) != 0 || store == null)
                return;

            string exePath = Environment.ProcessPath
                ?? Path.Combine(AppContext.BaseDirectory, "WindowsWorkspace.exe");

            SetString(store, pid: 5, AppId);                              // ID
            SetString(store, pid: 4, DisplayName);                        // RelaunchDisplayNameResource
            SetString(store, pid: 3, $"{exePath},0");                    // RelaunchIconResource
            SetString(store, pid: 2, $"\"{exePath}\"");                   // RelaunchCommand
            store.Commit();
        }
        catch { }
        finally
        {
            if (store != null)
            {
                try { Marshal.ReleaseComObject(store); } catch { }
            }
        }
    }

    private static void SetString(IPropertyStore store, uint pid, string value)
    {
        const ushort vtLpwstr = 31;
        var key = new PropertyKey(pid);
        IntPtr text = Marshal.StringToCoTaskMemUni(value);
        try
        {
            var variant = new PropVariant { Vt = vtLpwstr, Pointer = text };
            store.SetValue(ref key, ref variant);
        }
        finally
        {
            Marshal.FreeCoTaskMem(text);
        }
    }
}
