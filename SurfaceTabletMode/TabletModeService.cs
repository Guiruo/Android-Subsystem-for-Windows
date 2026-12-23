using System.ComponentModel;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Security.Principal;
using Microsoft.Win32;

namespace SurfaceTabletMode;

/// <summary>
/// Windows 11 砍掉了手动平板模式开关，姿态只由硬件信号决定：
/// HKLM\SYSTEM\CurrentControlSet\Control\PriorityControl\ConvertibleSlateMode
/// 0 = 平板（slate）姿态，1 = 笔记本姿态。微软文档与 GetSystemMetrics
/// 的 SM_CONVERTIBLESLATEMODE 都是这个口径。本类就是读写这个值，
/// 写完广播 WM_SETTINGCHANGE，让外壳和应用重新查询姿态。
/// </summary>
public static class TabletModeService
{
    private const string KeyPath = @"SYSTEM\CurrentControlSet\Control\PriorityControl";
    private const string ValueName = "ConvertibleSlateMode";
    private const string ConvertibilityName = "ConvertibilityEnabled";

    private const int SM_CONVERTIBLESLATEMODE = 0x2003;
    private const int WM_SETTINGCHANGE = 0x001A;
    private const uint SMTO_ABORTIFHUNG = 0x0002;
    private static readonly IntPtr HWND_BROADCAST = new(0xFFFF);

    [DllImport("user32.dll")]
    private static extern int GetSystemMetrics(int nIndex);

    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    private static extern IntPtr SendMessageTimeout(
        IntPtr hWnd, int msg, IntPtr wParam, string lParam,
        uint flags, uint timeout, out IntPtr result);

    public static bool IsAdmin =>
        new WindowsPrincipal(WindowsIdentity.GetCurrent())
            .IsInRole(WindowsBuiltInRole.Administrator);

    /// <summary>注册表里的原始值；不存在返回 null。</summary>
    public static int? ReadRegistryValue()
    {
        using var key = Registry.LocalMachine.OpenSubKey(KeyPath);
        return key?.GetValue(ValueName) is int v ? v : null;
    }

    /// <summary>ConvertibilityEnabled 原始值；不存在返回 null（按硬件判断）。</summary>
    public static int? ReadConvertibilityEnabled()
    {
        using var key = Registry.LocalMachine.OpenSubKey(KeyPath);
        return key?.GetValue(ConvertibilityName) is int v ? v : null;
    }

    /// <summary>系统指标原始值：0 = 平板姿态，非 0 = 笔记本姿态。</summary>
    public static int ReadSystemMetric() => GetSystemMetrics(SM_CONVERTIBLESLATEMODE);

    /// <summary>当前是否平板模式。优先看注册表，缺失时退回系统指标。</summary>
    public static bool IsTabletMode()
    {
        int? reg = ReadRegistryValue();
        return reg.HasValue ? reg.Value == 0 : ReadSystemMetric() == 0;
    }

    /// <summary>直接写注册表，必须已是管理员。value 为 null 表示删除该值。</summary>
    public static void WriteRegistryValue(int? value)
    {
        using var key = Registry.LocalMachine.CreateSubKey(KeyPath, writable: true)
            ?? throw new InvalidOperationException("无法打开注册表项 " + KeyPath);
        if (value.HasValue)
            key.SetValue(ValueName, value.Value, RegistryValueKind.DWord);
        else
            key.DeleteValue(ValueName, throwOnMissingValue: false);
        BroadcastChange();
    }

    /// <summary>
    /// 设置平板模式开/关。普通权限时用 runas 重新拉起自己做管理员辅助，
    /// 只弹一次管理员权限确认。用户取消时抛 Win32Exception(1223)。
    /// </summary>
    public static async Task SetTabletModeAsync(bool tablet)
        => await SetRegistryValueAsync(tablet ? 0 : 1);

    public static async Task SetRegistryValueAsync(int? value)
    {
        if (IsAdmin)
        {
            WriteRegistryValue(value);
            return;
        }

        string resultFile = Path.Combine(Path.GetTempPath(),
            "SurfaceTabletMode-" + Guid.NewGuid().ToString("N") + ".txt");
        string exe = Environment.ProcessPath
            ?? throw new InvalidOperationException("找不到程序自身路径，请重新打开软件。");
        string arg = value.HasValue ? value.Value.ToString() : "delete";
        var psi = new ProcessStartInfo
        {
            FileName = exe,
            Arguments = $"--admin-set {arg} \"{resultFile}\"",
            UseShellExecute = true,
            Verb = "runas",
        };
        using var proc = Process.Start(psi)
            ?? throw new InvalidOperationException("管理员辅助进程启动失败");
        await proc.WaitForExitAsync();

        string result = "";
        try
        {
            if (File.Exists(resultFile))
            {
                result = File.ReadAllText(resultFile).Trim();
                File.Delete(resultFile);
            }
        }
        catch { }

        if (proc.ExitCode != 0)
            throw new InvalidOperationException(
                string.IsNullOrEmpty(result) ? "写入失败" : result);
    }

    /// <summary>管理员辅助模式入口：--admin-set &lt;0|1|delete&gt; &lt;结果文件&gt;</summary>
    public static int RunAdminHelper(string[] args)
    {
        // args[0] 是 exe 路径，args[1] = --admin-set
        try
        {
            int? value = args[2] == "delete" ? null : int.Parse(args[2]);
            WriteRegistryValue(value);
            File.WriteAllText(args[3], "ok");
            return 0;
        }
        catch
        {
            try { File.WriteAllText(args[3], "写入系统姿态值失败，请重试。"); } catch { }
            return 1;
        }
    }

    private static void BroadcastChange()
    {
        try
        {
            // 微软文档：姿态变化时系统广播 WM_SETTINGCHANGE，
            // LPARAM 为 "ConvertibleSlateMode"。手动改注册表后补发一遍，
            // 让任务栏和应用立刻重新查询，不用等重启。
            SendMessageTimeout(HWND_BROADCAST, WM_SETTINGCHANGE, IntPtr.Zero,
                "ConvertibleSlateMode", SMTO_ABORTIFHUNG, 1000, out _);
        }
        catch { }
    }

    // ---------- 首次运行前原始值备份，方便一键恢复 ----------

    private static string OriginalFile => Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
        "SurfaceTabletMode", "original-value.txt");

    public static void BackupOriginalOnce()
    {
        try
        {
            if (File.Exists(OriginalFile)) return;
            Directory.CreateDirectory(Path.GetDirectoryName(OriginalFile)!);
            int? v = ReadRegistryValue();
            File.WriteAllText(OriginalFile, v.HasValue ? v.Value.ToString() : "missing");
        }
        catch { }
    }

    public static bool HasOriginalBackup => File.Exists(OriginalFile);

    public static async Task RestoreOriginalAsync()
    {
        string text = File.ReadAllText(OriginalFile).Trim();
        int? value = text == "missing" ? null : int.Parse(text);
        await SetRegistryValueAsync(value);
    }
}
