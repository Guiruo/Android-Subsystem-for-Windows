using System.ComponentModel;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Security;
using Microsoft.Win32;

namespace SurfaceTabletMode;

/// <summary>
/// ExplorerPatcher 设置读写。settings.reg 里的 Virtualized_{EP_CLSID}_ 前缀值名不是真注册表值，
/// ExplorerPatcher 属性界面（ep_gui/GUI.c 的 GUI_Internal_RegSetValueExW / GUI_Internal_RegQueryValueExW）
/// 会拦截并映射到真实位置，这里逐项照搬同一套映射，读和写都走真实位置。
/// </summary>
/// <summary>用户取消了管理员权限确认。</summary>
public sealed class AdminCancelledException : Exception
{
    public AdminCancelledException() : base("已取消管理员权限确认") { }
}

public static class EpSettingsService
{
    private const string VirtualizedPrefix =
        "Virtualized_{D17F1E1A-5919-4427-8F89-A1A8503CA3EB}_";
    private const string EpRegPath = @"Software\ExplorerPatcher";
    private const string EpRegPathOld =
        @"Software\Microsoft\Windows\CurrentVersion\Explorer\ExplorerPatcher";
    private const string EpClsid = "{D17F1E1A-5919-4427-8F89-A1A8503CA3EB}";

    // ---------- 通用注册表小工具 ----------

    private static int? ReadDword(string keyPath, string valueName)
    {
        using var key = Registry.CurrentUser.OpenSubKey(keyPath);
        return key?.GetValue(valueName) switch
        {
            int i => i,
            long l => (int)l,
            _ => null,
        };
    }

    private static bool IsAccessDenied(Exception ex) =>
        ex is UnauthorizedAccessException or SecurityException ||
        (ex is IOException io && io.HResult == unchecked((int)0x80070005));

    /// <summary>
    /// 普通权限写入被系统拒绝时（例如 TaskbarDa 受系统保护），
    /// 自动以管理员权限用 reg.exe 重试同一 HKCU 路径；同账户确认后
    /// HKCU 仍是本人。用户取消确认时抛 AdminCancelledException。
    /// </summary>
    private static void TryOrElevate(Action action, string elevatedRegArgs,
        bool allowElevatedFailure = false)
    {
        try
        {
            action();
        }
        catch (Exception ex) when (IsAccessDenied(ex))
        {
            RunElevatedAndWait(
                Path.Combine(Environment.SystemDirectory, "reg.exe"),
                elevatedRegArgs, allowFailure: allowElevatedFailure);
        }
    }

    private static string RegKey(string keyPath) => $"\"HKCU\\{keyPath}\"";
    private static string RegValueName(string valueName) =>
        valueName.Length == 0 ? "/ve" : $"/v \"{valueName}\"";

    private static void WriteDword(string keyPath, string valueName, int value)
    {
        TryOrElevate(() =>
        {
            using var key = Registry.CurrentUser.CreateSubKey(keyPath);
            key.SetValue(valueName, value, RegistryValueKind.DWord);
        }, $"ADD {RegKey(keyPath)} {RegValueName(valueName)} /t REG_DWORD /d {(uint)value} /f");
    }

    private static void DeleteValue(string keyPath, string valueName)
    {
        TryOrElevate(() =>
        {
            using var key = Registry.CurrentUser.OpenSubKey(keyPath, writable: true);
            key?.DeleteValue(valueName, throwOnMissingValue: false);
        }, $"DELETE {RegKey(keyPath)} {RegValueName(valueName)} /f",
            allowElevatedFailure: true);
    }

    private static void WriteString(string keyPath, string valueName, string value)
    {
        try
        {
            using var key = Registry.CurrentUser.CreateSubKey(keyPath);
            key.SetValue(valueName, value, RegistryValueKind.String);
        }
        catch (Exception ex) when (IsAccessDenied(ex))
        {
            // 文本值可能含引号与反斜杠，走 .reg 文件导入避免命令行转义问题
            string escaped = value.Replace("\\", "\\\\").Replace("\"", "\\\"");
            string namePart = valueName.Length == 0
                ? "@"
                : "\"" + valueName.Replace("\\", "\\\\").Replace("\"", "\\\"") + "\"";
            string regFile = Path.Combine(Path.GetTempPath(),
                "WindowsWorkspace-" + Guid.NewGuid().ToString("N") + ".reg");
            try
            {
                File.WriteAllText(regFile,
                    "Windows Registry Editor Version 5.00\r\n\r\n" +
                    $"[HKEY_CURRENT_USER\\{keyPath}]\r\n{namePart}=\"{escaped}\"\r\n",
                    System.Text.Encoding.Unicode);
                RunElevatedAndWait(
                    Path.Combine(Environment.SystemDirectory, "reg.exe"),
                    $"import \"{regFile}\"");
            }
            finally
            {
                try { File.Delete(regFile); } catch { }
            }
        }
    }

    private static void DeleteKeyTree(string keyPath)
    {
        TryOrElevate(
            () => Registry.CurrentUser.DeleteSubKeyTree(keyPath, false),
            $"DELETE {RegKey(keyPath)} /f",
            allowElevatedFailure: true);
    }

    private static void WriteBinary(string keyPath, string valueName, byte[] data)
    {
        TryOrElevate(() =>
        {
            using var key = Registry.CurrentUser.OpenSubKey(keyPath, writable: true)
                ?? throw new InvalidOperationException("无法打开注册表项");
            key.SetValue(valueName, data, RegistryValueKind.Binary);
        }, $"ADD {RegKey(keyPath)} {RegValueName(valueName)} /t REG_BINARY /d {Convert.ToHexString(data)} /f");
    }

    // ---------- Win32 ----------

    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    private static extern IntPtr FindWindowW(string? lpClassName, string? lpWindowName);

    [DllImport("user32.dll")]
    private static extern IntPtr SendMessageW(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);

    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    private static extern IntPtr SendMessageTimeoutW(IntPtr hWnd, uint msg, IntPtr wParam,
        string lParam, uint fuFlags, uint uTimeout, out IntPtr lpdwResult);

    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    private static extern bool SendNotifyMessageW(IntPtr hWnd, uint msg, IntPtr wParam, string lParam);

    [DllImport("user32.dll")]
    private static extern bool PostMessageW(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);

    [DllImport("user32.dll")]
    private static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint lpdwProcessId);

    [DllImport("user32.dll")]
    private static extern bool AllowSetForegroundWindow(uint dwProcessId);

    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern IntPtr CreateEventW(IntPtr lpEventAttributes, bool bManualReset,
        bool bInitialState, string lpName);

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern bool CloseHandle(IntPtr hObject);

    [StructLayout(LayoutKind.Sequential)]
    private struct Rect { public int Left, Top, Right, Bottom; }

    [StructLayout(LayoutKind.Sequential)]
    private struct AppBarData
    {
        public uint cbSize;
        public IntPtr hWnd;
        public uint uCallbackMessage;
        public uint uEdge;
        public Rect rc;
        public IntPtr lParam;
    }

    [DllImport("shell32.dll")]
    private static extern IntPtr SHAppBarMessage(uint dwMessage, ref AppBarData pData);

    private const uint WM_COMMAND = 0x0111;
    private const uint WM_SETTINGCHANGE = 0x001A;
    private const uint WM_WININICHANGE = 0x001A;
    private static readonly IntPtr HwndBroadcast = new(0xFFFF);
    private const uint SMTO_ABORTIFHUNG = 0x0002;
    private const uint SMTO_NOTIMEOUTIFNOTHUNG = 0x0008;
    private const uint ABM_GETSTATE = 0x00000004;
    private const uint ABM_SETSTATE = 0x0000000A;
    private const int ABS_AUTOHIDE = 0x00000001;
    private const int ERROR_ALREADY_EXISTS = 183;
    private const int ERROR_ACCESS_DENIED = 5;

    private static IntPtr TrayWindow => FindWindowW("Shell_TrayWnd", null);

    // TVSD（ExplorerPatcher utility.h）：dwSize/lSignature/dwFlags/uStuckPlace/...
    // uStuckPlace 在偏移 12，结构体总长 48。
    private const int TvsdSize = 48;
    private const int TvsdStuckPlaceOffset = 12;

    private static bool TryReadStuckPlace(byte[]? data, out int place)
    {
        place = 3;
        if (data == null || data.Length != TvsdSize) return false;
        if (BitConverter.ToUInt32(data, 0) != TvsdSize) return false;
        if (BitConverter.ToInt32(data, 4) != -2) return false;
        place = (int)BitConverter.ToUInt32(data, TvsdStuckPlaceOffset);
        return true;
    }

    private static int ClampForWin11Taskbar(int place)
    {
        // ExplorerPatcher 读 TaskbarPosition 时：Windows 11 任务栏样式下不允许左/右，强制底部。
        int style = ReadDword(EpRegPath, "OldTaskbar") ?? 2;
        if (style == 0 && place != 1 && place != 3) return 3;
        return place;
    }

    // ---------- 读取 ----------

    public static int ReadInt(EpSetting setting)
    {
        if (setting.ValueName.StartsWith(VirtualizedPrefix, StringComparison.Ordinal))
        {
            string name = setting.ValueName[VirtualizedPrefix.Length..];
            return ReadVirtualized(name, setting.DefaultValue);
        }
        if (setting.Kind == EpSettingKind.DeleteKeyBool)
        {
            using var k = Registry.CurrentUser.OpenSubKey(setting.KeyPath);
            return k?.GetValue("") is string ? 1 : 0;
        }
        return ReadDword(setting.KeyPath, setting.ValueName) ?? setting.DefaultValue;
    }

    private static int ReadVirtualized(string name, int defaultValue)
    {
        switch (name)
        {
            case "TaskbarPosition":
            {
                IntPtr tray = TrayWindow;
                if (tray != IntPtr.Zero)
                    return ClampForWin11Taskbar(
                        (int)SendMessageW(tray, 0x0400 + 0x1CA, 5, 0));
                using var key = Registry.CurrentUser.OpenSubKey(
                    @"SOFTWARE\Microsoft\Windows\CurrentVersion\Explorer\StuckRectsLegacy");
                if (TryReadStuckPlace(key?.GetValue("Settings") as byte[], out int place))
                    return ClampForWin11Taskbar(place);
                return defaultValue;
            }
            case "MMTaskbarPosition":
            {
                using var key = Registry.CurrentUser.OpenSubKey(
                    @"SOFTWARE\Microsoft\Windows\CurrentVersion\Explorer\MMStuckRectsLegacy");
                if (key != null)
                {
                    foreach (string valueName in key.GetValueNames())
                    {
                        if (TryReadStuckPlace(key.GetValue(valueName) as byte[], out int place))
                            return ClampForWin11Taskbar(place);
                    }
                }
                return defaultValue;
            }
            case "AutoHideTaskbar":
            {
                var abd = new AppBarData { cbSize = (uint)Marshal.SizeOf<AppBarData>() };
                return SHAppBarMessage(ABM_GETSTATE, ref abd) == (IntPtr)ABS_AUTOHIDE ? 1 : 0;
            }
            case "PeopleBand":
                return ReadDword(
                    @"SOFTWARE\Microsoft\Windows\CurrentVersion\Explorer\Advanced\People",
                    "PeopleBand") ?? defaultValue;
            case "Start_MaximumFrequentApps":
            case "StartDocked_DisableRecommendedSection":
            case "StartUI_EnableRoundedCorners":
            case "StartUI_ShowMoreTiles":
            case "FileExplorerCommandUI":
                return ReadDword(EpRegPath, name) ?? defaultValue;
            case "ForceStartSize":
                return ReadDword(@"SOFTWARE\Policies\Microsoft\Windows\Explorer",
                    "ForceStartSize") ?? defaultValue;
            case "NoStartMenuMorePrograms":
                return ReadDword(
                    @"SOFTWARE\Microsoft\Windows\CurrentVersion\Policies\Explorer",
                    "NoStartMenuMorePrograms") ?? defaultValue;
            case "DisableRoundedCorners":
                return IsDwmServiceEventPresent() ? 1 : 0;
            case "RegisterAsShellExtension":
            {
                using var key = Registry.LocalMachine.OpenSubKey(
                    $@"Software\Classes\CLSID\{EpClsid}\InprocServer32");
                return key != null ? 1 : 0;
            }
            case "DisableModernSearchBar":
            {
                using var key = Registry.CurrentUser.OpenSubKey(
                    @"SOFTWARE\Classes\CLSID\{1d64637d-31e9-4b06-9124-e83fb178ac6e}\TreatAs");
                return string.Equals(key?.GetValue("") as string,
                    "{64bc32b5-4eec-4de7-972d-bd8bd0324537}",
                    StringComparison.OrdinalIgnoreCase) ? 1 : 0;
            }
            default:
                return defaultValue;
        }
    }

    private static bool IsDwmServiceEventPresent()
    {
        IntPtr handle = CreateEventW(IntPtr.Zero, false, false,
            @"Global\ep_dwm_2_D17F1E1A-5919-4427-8F89-A1A8503CA3EB");
        if (handle != IntPtr.Zero)
        {
            bool exists = Marshal.GetLastWin32Error() == ERROR_ALREADY_EXISTS;
            CloseHandle(handle);
            return exists;
        }
        return Marshal.GetLastWin32Error() == ERROR_ACCESS_DENIED;
    }

    public static string ReadText(EpSetting setting)
    {
        using var key = Registry.CurrentUser.OpenSubKey(setting.KeyPath);
        return key?.GetValue(setting.ValueName) as string ?? setting.DefaultText;
    }

    // ---------- 写入 ----------

    public static void WriteInt(EpSetting setting, int value)
    {
        if (setting.ValueName.StartsWith(VirtualizedPrefix, StringComparison.Ordinal))
        {
            string name = setting.ValueName[VirtualizedPrefix.Length..];
            WriteVirtualized(name, value);
            return;
        }
        if (setting.Kind == EpSettingKind.DeleteKeyBool)
        {
            if (value != 0)
                WriteString(setting.KeyPath, "", "");
            else
                DeleteKeyTree(setting.KeyPath);
            return;
        }

        if (setting.ValueName == "LogonLogoffShutdownSounds")
        {
            int excluded = value != 0 ? 0 : 1;
            foreach (string label in new[] { "SystemExit", "WindowsLogoff", "WindowsLogon" })
            {
                string path = $@"AppEvents\EventLabels\{label}";
                using var probe = Registry.CurrentUser.OpenSubKey(path);
                if (probe != null) WriteDword(path, "ExcludeFromCPL", excluded);
            }
        }

        WriteDword(setting.KeyPath, setting.ValueName, value);

        if (setting.ValueName == "SearchboxTaskbarMode")
        {
            // 任务栏只在收到 TraySettings 通知时重读此值，光写注册表不生效。
            IntPtr tray = TrayWindow;
            if (tray != IntPtr.Zero)
                SendMessageTimeoutW(tray, WM_SETTINGCHANGE, IntPtr.Zero, "TraySettings",
                    SMTO_ABORTIFHUNG | SMTO_NOTIMEOUTIFNOTHUNG, 1000, out _);
            SendMessageTimeoutW(HwndBroadcast, WM_SETTINGCHANGE, IntPtr.Zero, "TraySettings",
                SMTO_ABORTIFHUNG | SMTO_NOTIMEOUTIFNOTHUNG, 1000, out _);
        }
    }

    private static void WriteVirtualized(string name, int value)
    {
        switch (name)
        {
            case "TaskbarPosition":
            {
                IntPtr tray = TrayWindow;
                if (tray != IntPtr.Zero)
                {
                    SendMessageW(tray, 0x0400 + 0x1CA, 6, value);
                }
                else
                {
                    const string path =
                        @"SOFTWARE\Microsoft\Windows\CurrentVersion\Explorer\StuckRectsLegacy";
                    using var key = Registry.CurrentUser.OpenSubKey(path);
                    if (key?.GetValue("Settings") is byte[] data &&
                        TryReadStuckPlace(data, out _))
                    {
                        BitConverter.GetBytes((uint)value)
                            .CopyTo(data, TvsdStuckPlaceOffset);
                        WriteBinary(path, "Settings", data);
                    }
                }
                break;
            }
            case "MMTaskbarPosition":
            {
                const string path =
                    @"SOFTWARE\Microsoft\Windows\CurrentVersion\Explorer\MMStuckRectsLegacy";
                using var key = Registry.CurrentUser.OpenSubKey(path);
                if (key != null)
                {
                    foreach (string valueName in key.GetValueNames())
                    {
                        if (key.GetValue(valueName) is byte[] data &&
                            TryReadStuckPlace(data, out _))
                        {
                            BitConverter.GetBytes((uint)value)
                                .CopyTo(data, TvsdStuckPlaceOffset);
                            WriteBinary(path, valueName, data);
                        }
                    }
                    SendNotifyMessageW(HwndBroadcast, WM_WININICHANGE,
                        IntPtr.Zero, "TraySettings");
                }
                break;
            }
            case "AutoHideTaskbar":
            {
                var abd = new AppBarData
                {
                    cbSize = (uint)Marshal.SizeOf<AppBarData>(),
                    lParam = value,
                };
                SHAppBarMessage(ABM_SETSTATE, ref abd);
                break;
            }
            case "PeopleBand":
            {
                int current = ReadVirtualized("PeopleBand", 0);
                if ((current != 0) == (value != 0)) break;
                IntPtr tray = TrayWindow;
                if (tray == IntPtr.Zero)
                    throw new InvalidOperationException("未找到任务栏窗口");
                PostMessageW(tray, WM_COMMAND, 435, 0);
                GetWindowThreadProcessId(tray, out uint pid);
                if (pid != 0) AllowSetForegroundWindow(pid);
                // WM_COMMAND 是切换命令，等任务栏把 PeopleBand 写回再返回，
                // 否则调用方立即回读会误报不一致。
                for (int i = 0; i < 20; i++)
                {
                    Thread.Sleep(50);
                    if ((ReadVirtualized("PeopleBand", 0) != 0) == (value != 0)) break;
                }
                break;
            }
            case "Start_MaximumFrequentApps":
            case "StartDocked_DisableRecommendedSection":
            case "StartUI_EnableRoundedCorners":
            case "StartUI_ShowMoreTiles":
                WriteDword(EpRegPathOld, name, value);
                WriteDword(EpRegPath, name, value);
                break;
            case "ForceStartSize":
                SetPolicy(@"SOFTWARE\Policies\Microsoft\Windows\Explorer",
                    "ForceStartSize", value);
                break;
            case "NoStartMenuMorePrograms":
                SetPolicy(@"SOFTWARE\Microsoft\Windows\CurrentVersion\Policies\Explorer",
                    "NoStartMenuMorePrograms", value);
                break;
            case "DisableRoundedCorners":
                RegisterDwmService(value != 0);
                break;
            case "FileExplorerCommandUI":
            {
                const string clsidPath =
                    @"SOFTWARE\Classes\CLSID\{d93ed569-3b3e-4bff-8355-3c44f6a52bb5}";
                if (value is 0 or 3 or 4)
                    DeleteKeyTree(clsidPath);
                else
                    WriteString(clsidPath + @"\InProcServer32", "", "");
                WriteDword(EpRegPath, "FileExplorerCommandUI", value);
                break;
            }
            case "RegisterAsShellExtension":
            {
                bool registered = ReadVirtualized("RegisterAsShellExtension", 0) != 0;
                if (registered == (value != 0)) break;
                string dll = Path.Combine(
                    Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles),
                    "ExplorerPatcher", "ExplorerPatcher.amd64.dll");
                string args = value != 0 ? $"\"{dll}\"" : $"/u \"{dll}\"";
                RunElevatedAndWait(
                    Path.Combine(Environment.SystemDirectory, "regsvr32.exe"), args);
                break;
            }
            case "DisableModernSearchBar":
            {
                const string guid = "{64bc32b5-4eec-4de7-972d-bd8bd0324537}";
                foreach (string clsidPath in new[]
                {
                    @"SOFTWARE\Classes\WOW6432Node\CLSID\{1d64637d-31e9-4b06-9124-e83fb178ac6e}",
                    @"SOFTWARE\Classes\CLSID\{1d64637d-31e9-4b06-9124-e83fb178ac6e}",
                })
                {
                    if (value != 0)
                        WriteString(clsidPath + @"\TreatAs", "", guid);
                    else
                        DeleteKeyTree(clsidPath);
                }
                break;
            }
            default:
                throw new InvalidOperationException("未知的设置项，无法保存");
        }
    }

    /// <summary>ExplorerPatcher SetPolicy：runas reg.exe 写策略键，值 0 时删值。</summary>
    private static void SetPolicy(string policyPath, string policyName, int value)
    {
        string args = value != 0
            ? $"ADD \"HKCU\\{policyPath}\" /V {policyName} /T REG_DWORD /D {value} /F"
            : $"DELETE \"HKCU\\{policyPath}\" /V {policyName} /F";
        RunElevatedAndWait(Path.Combine(Environment.SystemDirectory, "reg.exe"), args,
            allowFailure: value == 0);
    }

    /// <summary>ExplorerPatcher RegisterDWMService：管理员权限下用 sc.exe 创建/启动或停止/删除 ep_dwm 服务。
    /// 命令写临时 .cmd 再 runas 执行，避免 cmd /c 多层引号把 sc 参数拆坏（1639）。</summary>
    private static void RegisterDwmService(bool disableRoundedCorners)
    {
        bool currentlyDisabled = IsDwmServiceEventPresent();
        if (currentlyDisabled == disableRoundedCorners) return;

        const string serviceName = "ep_dwm_D17F1E1A-5919-4427-8F89-A1A8503CA3EB";
        string exe = Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles),
            "ExplorerPatcher", "ep_dwm_svc.exe");
        string script = disableRoundedCorners
            ? "@echo off\r\n" +
              $"sc.exe create {serviceName} binPath= \"\\\"{exe}\\\" {serviceName} Global\\ep_dwm_2_D17F1E1A-5919-4427-8F89-A1A8503CA3EB\" DisplayName= \"ExplorerPatcher Desktop Window Manager Service\" start= auto\r\n" +
              $"sc.exe description {serviceName} \"Service for managing aspects related to the Desktop Window Manager.\"\r\n" +
              $"sc.exe start {serviceName}\r\n"
            : "@echo off\r\n" +
              $"sc.exe stop {serviceName}\r\n" +
              $"sc.exe delete {serviceName}\r\n";
        string bat = Path.Combine(Path.GetTempPath(), "ep_dwm_service.cmd");
        File.WriteAllText(bat, script);
        try
        {
            RunElevatedAndWait(Path.Combine(Environment.SystemDirectory, "cmd.exe"),
                $"/c \"{bat}\"");
        }
        finally
        {
            try { File.Delete(bat); } catch { }
        }
    }

    private static void RunElevatedAndWait(string file, string args, bool allowFailure = false)
    {
        var psi = new ProcessStartInfo(file, args)
        {
            Verb = "runas",
            UseShellExecute = true,
            WindowStyle = ProcessWindowStyle.Hidden,
        };
        Process? proc;
        try
        {
            proc = Process.Start(psi);
        }
        catch (Win32Exception ex) when (ex.NativeErrorCode == 1223)
        {
            throw new AdminCancelledException();
        }
        using var process = proc
            ?? throw new InvalidOperationException("无法启动管理员辅助进程");
        process.WaitForExit();
        if (!allowFailure && process.ExitCode != 0)
            throw new InvalidOperationException(
                $"管理员辅助进程执行失败，退出代码 {process.ExitCode}");
    }

    public static void WriteText(EpSetting setting, string value)
    {
        // 与 Explorer Patcher 属性界面一致：输入为空时删除该值，恢复默认
        if (value.Length == 0)
            DeleteValue(setting.KeyPath, setting.ValueName);
        else
            WriteString(setting.KeyPath, setting.ValueName, value);

        if (setting.ValueName is "WeatherLocation" or "WeatherLanguage")
        {
            // 通知天气小组件重新拉取数据
            IntPtr weather = FindWindowW(
                "ExplorerPatcher_Weather_{A6EA9C2D-4982-4827-9204-0AC532959F6D}", null);
            if (weather != IntPtr.Zero)
                PostMessageW(weather, 0x0400 + 10, IntPtr.Zero, IntPtr.Zero);
        }
    }
}
