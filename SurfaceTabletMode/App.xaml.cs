using Microsoft.UI.Xaml;

namespace SurfaceTabletMode;

public partial class App : Application
{
    private Window? _window;

    public App()
    {
        InitializeComponent();
        UnhandledException += (_, e) =>
        {
            try
            {
                string dir = Path.Combine(
                    Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                    "SurfaceTabletMode");
                Directory.CreateDirectory(dir);
                File.AppendAllText(Path.Combine(dir, "crash.log"),
                    $"[{DateTime.Now:yyyy-MM-dd HH:mm:ss}] {e.Exception}\r\n\r\n");
            }
            catch { }
        };
    }

    protected override void OnLaunched(LaunchActivatedEventArgs args)
    {
        var cmd = Environment.GetCommandLineArgs();

        // 管理员辅助模式：主程序用 runas 拉起自己，只写注册表就退出，不开窗口
        if (cmd.Length == 4 && cmd[1] == "--admin-set")
        {
            Environment.Exit(TabletModeService.RunAdminHelper(cmd));
            return;
        }

        // 快捷方式模式：--tablet 开 / --laptop 关 / --toggle 切换，不开窗口
        if (cmd.Length >= 2 && cmd[1] is "--tablet" or "--laptop" or "--toggle")
        {
            try
            {
                TabletModeService.BackupOriginalOnce();
                bool target = cmd[1] switch
                {
                    "--tablet" => true,
                    "--laptop" => false,
                    _ => !TabletModeService.IsTabletMode(),
                };
                TabletModeService.SetTabletModeAsync(target)
                    .GetAwaiter().GetResult();
                Environment.Exit(0);
            }
            catch
            {
                Environment.Exit(1);
            }
            return;
        }

        AppUserModel.SetProcessId();
        _window = new MainWindow();
        _window.Activate();
    }
}
