using System.ComponentModel;
using System.Diagnostics;
using Microsoft.UI.Composition.SystemBackdrops;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Animation;
using Microsoft.UI.Xaml.Media.Imaging;
using Microsoft.Win32;
using Windows.Management.Deployment;

namespace SurfaceTabletMode;

public sealed partial class MainWindow : Window
{
    [System.Runtime.InteropServices.DllImport("user32.dll")]
    private static extern uint GetDpiForWindow(IntPtr hwnd);

    private bool _suppressToggle;
    private bool _busy;
    private readonly DispatcherTimer _timer = new() { Interval = TimeSpan.FromSeconds(2) };

    public MainWindow()
    {
        InitializeComponent();

        // Mica 材质，和设置 / Wintoys 同款
        if (MicaController.IsSupported())
            SystemBackdrop = new MicaBackdrop();

        // 开窗前定好尺寸并居中，记住上次大小
        string sizeFile = Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
            "SurfaceTabletMode", "window-size-v3.txt");
        try
        {
            var display = Microsoft.UI.Windowing.DisplayArea.GetFromWindowId(
                AppWindow.Id, Microsoft.UI.Windowing.DisplayAreaFallback.Nearest);
            var work = display.WorkArea;
            double scale = GetDpiForWindow(
                WinRT.Interop.WindowNative.GetWindowHandle(this)) / 96.0;
            if (scale <= 0) scale = 1.0;
            int width = (int)(980 * scale), height = (int)(700 * scale);
            if (File.Exists(sizeFile))
            {
                var parts = File.ReadAllText(sizeFile).Split('x');
                if (parts.Length == 2 &&
                    int.TryParse(parts[0], out int w) && int.TryParse(parts[1], out int h) &&
                    w > 760 * scale && h > 520 * scale &&
                    w < 1400 * scale && h < 1000 * scale)
                {
                    width = w; height = h;
                }
            }
            width = Math.Min(width, (int)(Math.Min(work.Width * 0.94, 1400 * scale)));
            height = Math.Min(height, (int)(Math.Min(work.Height * 0.94, 1000 * scale)));
            AppWindow.Resize(new Windows.Graphics.SizeInt32(width, height));
            AppWindow.Move(new Windows.Graphics.PointInt32(
                work.X + (work.Width - width) / 2,
                work.Y + (work.Height - height) / 2));
        }
        catch { }
        AppWindow.Closing += (_, _) =>
        {
            try
            {
                if (AppWindow.Presenter is Microsoft.UI.Windowing.OverlappedPresenter presenter &&
                    presenter.State == Microsoft.UI.Windowing.OverlappedPresenterState.Maximized)
                    return;
                Directory.CreateDirectory(Path.GetDirectoryName(sizeFile)!);
                File.WriteAllText(sizeFile,
                    $"{AppWindow.Size.Width}x{AppWindow.Size.Height}");
            }
            catch { }
        };

        // 非打包应用标题栏图标要明确设置
        string iconPath = Path.Combine(AppContext.BaseDirectory, "app.ico");
        if (File.Exists(iconPath))
            AppWindow.SetIcon(iconPath);

        // 任务栏右键菜单顶部强制显示中文名
        AppUserModel.ApplyToWindow(
            WinRT.Interop.WindowNative.GetWindowHandle(this));

        Nav.SelectedItem = Nav.MenuItems[0];
        RefreshState();
        RefreshAbout();

        // 装拆键盘等外部变化时界面自动跟上
        _timer.Tick += (_, _) => { if (!_busy) RefreshState(); };
        _timer.Start();
    }

    private void RefreshState()
    {
        try
        {
            int? reg = TabletModeService.ReadRegistryValue();
            int metric = TabletModeService.ReadSystemMetric();
            int? convertibility = TabletModeService.ReadConvertibilityEnabled();
            bool tablet = reg.HasValue ? reg.Value == 0 : metric == 0;

            _suppressToggle = true;
            ModeToggle.IsOn = tablet;
            _suppressToggle = false;

            ModeIcon.Glyph = tablet ? "\uEBFC" : "\uE7F8";
            ModeTitle.Text = tablet ? "平板模式" : "笔记本模式";
            TabletButton.IsEnabled = !_busy && !tablet;
            LaptopButton.IsEnabled = !_busy && tablet;
            RestoreButton.IsEnabled = !_busy && TabletModeService.HasOriginalBackup;

            StatePosture.Text = tablet ? "平板" : "笔记本";
            StateRegistry.Text = reg.HasValue
                ? $"{reg.Value}（{(reg.Value == 0 ? "平板" : "笔记本")}）"
                : "未设置";
            StateMetric.Text = $"{metric}（{(metric == 0 ? "平板" : "笔记本")}）";
            StateConvertibility.Text = convertibility.HasValue
                ? convertibility.Value == 0
                    ? "0（系统认为不可转换，平板体验可能不触发）"
                    : $"{convertibility.Value}（可转换）"
                : "未设置（按硬件判断）";
        }
        catch (Exception ex)
        {
            ShowStatus(InfoBarSeverity.Error, "读取当前状态失败", FriendlyError(ex));
        }
    }

    private async Task SetModeAsync(bool tablet)
    {
        if (_busy) return;
        if (TabletModeService.IsTabletMode() == tablet)
        {
            RefreshState();
            return;
        }

        _busy = true;
        SetControlsEnabled(false);
        try
        {
            TabletModeService.BackupOriginalOnce();
            await TabletModeService.SetTabletModeAsync(tablet);
            await Task.Delay(400);
            RefreshState();

            bool now = TabletModeService.IsTabletMode();
            if (now == tablet)
            {
                ShowStatus(InfoBarSeverity.Success,
                    tablet ? "已开启平板模式" : "已关闭平板模式",
                    "");
            }
            else
            {
                ShowStatus(InfoBarSeverity.Warning, "写入后已被驱动改回",
                    "当前硬件姿态与目标模式不一致。");
            }
        }
        catch (Win32Exception ex) when (ex.NativeErrorCode == 1223)
        {
            ShowStatus(InfoBarSeverity.Warning, "已取消",
                "未获得管理员权限。");
            RefreshState();
        }
        catch (Exception ex)
        {
            ShowStatus(InfoBarSeverity.Error, "切换失败", FriendlyError(ex));
            RefreshState();
        }
        finally
        {
            _busy = false;
            SetControlsEnabled(true);
            RefreshState();
        }
    }

    private void SetControlsEnabled(bool enabled)
    {
        ModeToggle.IsEnabled = enabled;
        RefreshButton.IsEnabled = enabled;
        RestartExplorerButton.IsEnabled = enabled;
        if (enabled) return;
        TabletButton.IsEnabled = false;
        LaptopButton.IsEnabled = false;
        RestoreButton.IsEnabled = false;
    }

    /// <summary>把异常翻成中文专业提示，不把英文原文甩给用户。</summary>
    private static string FriendlyError(Exception ex)
    {
        switch (ex)
        {
            case AdminCancelledException:
                return "已取消管理员权限确认，未做修改。";
            case Win32Exception win32 when win32.NativeErrorCode == 1223:
                return "已取消管理员权限确认，未做修改。";
            case UnauthorizedAccessException:
            case System.Security.SecurityException:
                return "权限不足，系统拒绝了这次修改。";
            case IOException:
                return "读写失败，请重试。";
        }
        string message = ex.Message.Trim();
        bool hasChinese = message.Any(c => c >= '\u4e00' && c <= '\u9fff');
        return hasChinese && message.Length > 0
            ? message
            : "操作失败，请重试。";
    }

    private void ShowStatus(InfoBarSeverity severity, string title, string message)
    {
        StatusBar.Severity = severity;
        StatusBar.Title = title;
        StatusBar.Message = message;
        StatusBar.ActionButton = null;
        StatusBar.IsOpen = true;
    }

    // Explorer Patcher 多数设置只在资源管理器启动时读取，保存后给出重启入口
    private void ShowSavedStatus(string label)
    {
        StatusBar.Severity = InfoBarSeverity.Success;
        StatusBar.Title = "已保存";
        StatusBar.Message = label;
        var button = new Button { Content = "重启资源管理器" };
        button.Click += RestartExplorerButton_Click;
        StatusBar.ActionButton = button;
        StatusBar.IsOpen = true;
    }

    private async void ModeToggle_Toggled(object sender, RoutedEventArgs e)
    {
        if (_suppressToggle) return;
        await SetModeAsync(ModeToggle.IsOn);
    }

    private async void TabletButton_Click(object sender, RoutedEventArgs e)
        => await SetModeAsync(true);

    private async void LaptopButton_Click(object sender, RoutedEventArgs e)
        => await SetModeAsync(false);

    private void RefreshButton_Click(object sender, RoutedEventArgs e) => RefreshState();

    private void TaskbarSettingsButton_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            Process.Start(new ProcessStartInfo("ms-settings:taskbar")
            {
                UseShellExecute = true
            });
        }
        catch (Exception ex)
        {
            ShowStatus(InfoBarSeverity.Error, "打开设置失败", FriendlyError(ex));
        }
    }

    private void RestartExplorerButton_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            foreach (var proc in Process.GetProcessesByName("explorer"))
            {
                try { proc.Kill(); } catch { }
            }
            Process.Start(new ProcessStartInfo("explorer.exe")
            {
                UseShellExecute = true
            });
            ShowStatus(InfoBarSeverity.Success, "已重启资源管理器",
                "");
        }
        catch (Exception ex)
        {
            ShowStatus(InfoBarSeverity.Error, "重启资源管理器失败", FriendlyError(ex));
        }
    }

    private async void RestoreButton_Click(object sender, RoutedEventArgs e)
    {
        if (_busy) return;
        _busy = true;
        SetControlsEnabled(false);
        try
        {
            await TabletModeService.RestoreOriginalAsync();
            await Task.Delay(400);
            RefreshState();
            ShowStatus(InfoBarSeverity.Success, "已恢复原始值",
                "");
        }
        catch (Win32Exception ex) when (ex.NativeErrorCode == 1223)
        {
            ShowStatus(InfoBarSeverity.Warning, "已取消",
                "未获得管理员权限。");
        }
        catch (Exception ex)
        {
            ShowStatus(InfoBarSeverity.Error, "恢复失败", FriendlyError(ex));
        }
        finally
        {
            _busy = false;
            SetControlsEnabled(true);
            RefreshState();
        }
    }

    // ---------- 导航 ----------
    private void Nav_SelectionChanged(NavigationView sender, NavigationViewSelectionChangedEventArgs args)
    {
        if (args.SelectedItem is not NavigationViewItem item) return;
        string tag = item.Tag?.ToString() ?? "任务栏";
        TabletPage.Visibility = tag == "平板模式" ? Visibility.Visible : Visibility.Collapsed;
        AboutPage.Visibility = tag == "关于" ? Visibility.Visible : Visibility.Collapsed;
        bool isSettings = tag != "平板模式" && tag != "关于";
        SettingsPage.Visibility = isSettings ? Visibility.Visible : Visibility.Collapsed;
        FrameworkElement page = tag == "平板模式" ? TabletPage
            : tag == "关于" ? AboutPage : SettingsPage;
        try
        {
            if (isSettings) BuildSettingsPage(tag);
            if (tag == "关于") RefreshAbout();
        }
        catch (Exception ex)
        {
            ShowStatus(InfoBarSeverity.Error, "打开分区失败", FriendlyError(ex));
        }
        AnimatePage(page);
    }

    private static void AnimatePage(FrameworkElement page)
    {
        var transform = new TranslateTransform { Y = 24 };
        page.RenderTransform = transform;
        page.Opacity = 0;
        var storyboard = new Storyboard();
        var fade = new DoubleAnimation
        {
            From = 0, To = 1, Duration = TimeSpan.FromMilliseconds(220),
            EasingFunction = new CubicEase { EasingMode = EasingMode.EaseOut },
        };
        Storyboard.SetTarget(fade, page);
        Storyboard.SetTargetProperty(fade, "Opacity");
        var slide = new DoubleAnimation
        {
            From = 24, To = 0, Duration = TimeSpan.FromMilliseconds(280),
            EasingFunction = new CubicEase { EasingMode = EasingMode.EaseOut },
        };
        Storyboard.SetTarget(slide, transform);
        Storyboard.SetTargetProperty(slide, "Y");
        storyboard.Children.Add(fade);
        storyboard.Children.Add(slide);
        storyboard.Begin();
    }

    // ---------- Explorer Patcher 设置页 ----------
    private void BuildSettingsPage(string section)
    {
        SettingsTitle.Text = section;
        SettingsPanel.Children.Clear();
        foreach (var setting in SettingsData.All.Where(s => s.Section == section))
            SettingsPanel.Children.Add(BuildSettingCard(setting));
    }

    private Border BuildSettingCard(EpSetting setting)
    {
        var grid = new Grid { ColumnSpacing = 16 };
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
        var label = new TextBlock
        {
            Text = setting.Label,
            VerticalAlignment = VerticalAlignment.Center,
            TextWrapping = TextWrapping.Wrap,
        };
        grid.Children.Add(label);

        FrameworkElement control;
        switch (setting.Kind)
        {
            case EpSettingKind.Choice:
            {
                var combo = new ComboBox { Width = 300, VerticalAlignment = VerticalAlignment.Center };
                int current = EpSettingsService.ReadInt(setting);
                var options = setting.Options.ToList();
                if (options.All(o => o.Value != current))
                    options.Insert(0, new EpOption(current, $"当前值 {current}"));
                foreach (var option in options) combo.Items.Add(option.Label);
                bool suppress = true;
                combo.SelectedIndex = options.FindIndex(o => o.Value == current);
                suppress = false;
                int lastGoodIndex = combo.SelectedIndex;
                combo.SelectionChanged += (_, _) =>
                {
                    if (suppress || combo.SelectedIndex < 0) return;
                    int value = options[combo.SelectedIndex].Value;
                    if (WriteSetting(setting, value, out int readBack))
                    {
                        lastGoodIndex = combo.SelectedIndex;
                        return;
                    }
                    // 保存失败或回读不一致：恢复到真实值，不停留在假状态
                    suppress = true;
                    int realIndex = options.FindIndex(o => o.Value == readBack);
                    if (realIndex < 0)
                    {
                        options.Insert(0, new EpOption(readBack, $"当前值 {readBack}"));
                        combo.Items.Insert(0, $"当前值 {readBack}");
                        realIndex = 0;
                        lastGoodIndex++;
                    }
                    combo.SelectedIndex = realIndex;
                    lastGoodIndex = realIndex;
                    suppress = false;
                };
                control = combo;
                break;
            }
            case EpSettingKind.Text:
            {
                string lastGood = EpSettingsService.ReadText(setting);
                var box = new TextBox
                {
                    Width = 300,
                    Text = lastGood,
                    VerticalAlignment = VerticalAlignment.Center,
                };
                void Save()
                {
                    if (box.Text == lastGood) return;
                    try
                    {
                        EpSettingsService.WriteText(setting, box.Text);
                        lastGood = EpSettingsService.ReadText(setting);
                        box.Text = lastGood;
                        ShowSavedStatus(setting.Label);
                    }
                    catch (Exception ex)
                    {
                        box.Text = lastGood;
                        ShowStatus(InfoBarSeverity.Error, "保存失败", FriendlyError(ex));
                    }
                }
                box.LostFocus += (_, _) => Save();
                box.KeyDown += (_, e) =>
                {
                    if (e.Key == Windows.System.VirtualKey.Enter) Save();
                };
                control = box;
                break;
            }
            default:
            {
                int current = EpSettingsService.ReadInt(setting);
                bool isOn = setting.Kind == EpSettingKind.InvertedBool ? current == 0 : current != 0;
                var toggle = new ToggleSwitch
                {
                    IsOn = isOn,
                    OnContent = "开",
                    OffContent = "关",
                    VerticalAlignment = VerticalAlignment.Center,
                };
                bool suppress = false;
                toggle.Toggled += (_, _) =>
                {
                    if (suppress) return;
                    int value = setting.Kind == EpSettingKind.InvertedBool
                        ? (toggle.IsOn ? 0 : 1)
                        : (toggle.IsOn ? 1 : 0);
                    if (WriteSetting(setting, value, out int readBack)) return;
                    suppress = true;
                    toggle.IsOn = setting.Kind == EpSettingKind.InvertedBool
                        ? readBack == 0
                        : readBack != 0;
                    suppress = false;
                };
                control = toggle;
                break;
            }
        }
        Grid.SetColumn(control, 1);
        grid.Children.Add(control);

        return new Border
        {
            Background = (Brush)Application.Current.Resources["CardBackgroundFillColorDefaultBrush"],
            BorderBrush = (Brush)Application.Current.Resources["CardStrokeColorDefaultBrush"],
            BorderThickness = new Thickness(1),
            CornerRadius = new CornerRadius(8),
            Padding = new Thickness(16, 12, 16, 12),
            Child = grid,
        };
    }

    /// <summary>
    /// 保存一项设置。成功且回读一致返回 true；失败或回读不一致返回 false，
    /// readBack 给出当前真实值，供控件回滚。取消管理员确认单独提示。
    /// </summary>
    private bool WriteSetting(EpSetting setting, int value, out int readBack)
    {
        readBack = value;
        try
        {
            EpSettingsService.WriteInt(setting, value);
            readBack = EpSettingsService.ReadInt(setting);
            if (readBack == value)
            {
                ShowSavedStatus(setting.Label);
                return true;
            }
            ShowStatus(InfoBarSeverity.Warning, "写入后回读不一致",
                $"{setting.Label}：目标 {value}，当前 {readBack}，已恢复显示真实值。");
            return false;
        }
        catch (AdminCancelledException)
        {
            try { readBack = EpSettingsService.ReadInt(setting); } catch { }
            ShowStatus(InfoBarSeverity.Warning, "已取消",
                "已取消管理员权限确认，未做修改。");
            return false;
        }
        catch (Exception ex)
        {
            try { readBack = EpSettingsService.ReadInt(setting); } catch { }
            ShowStatus(InfoBarSeverity.Error, "保存失败", FriendlyError(ex));
            return false;
        }
    }

    // ---------- 关于页 ----------
    private void RefreshAbout()
    {
        try
        {
            string avatarPath = Path.Combine(AppContext.BaseDirectory, "Assets", "avatar.jpg");
            if (File.Exists(avatarPath))
                DeveloperAvatar.ProfilePicture = new BitmapImage(new Uri(avatarPath));
        }
        catch
        {
            // 头像加载失败不影响关于页其余内容
        }
        FillWindowsInfo();
    }

    private void FillWindowsInfo()
    {
        string? edition = null, displayVersion = null, installDate = null, osBuild = null;
        try
        {
            using var key = Registry.LocalMachine.OpenSubKey(
                @"SOFTWARE\Microsoft\Windows NT\CurrentVersion");
            if (key != null)
            {
                string? productName = key.GetValue("ProductName")?.ToString();
                string? editionId = key.GetValue("EditionID")?.ToString();
                string? currentBuild = key.GetValue("CurrentBuild")?.ToString()
                    ?? key.GetValue("CurrentBuildNumber")?.ToString();
                int.TryParse(currentBuild, out int build);

                edition = ComposeEdition(editionId, build, productName);
                displayVersion = key.GetValue("DisplayVersion")?.ToString()?.Trim();

                object? installValue = key.GetValue("InstallDate");
                if (installValue != null &&
                    long.TryParse(installValue.ToString(), out long unixSeconds) &&
                    unixSeconds > 0)
                {
                    installDate = DateTimeOffset.FromUnixTimeSeconds(unixSeconds)
                        .ToLocalTime().ToString("yyyy.MM.dd");
                }

                if (!string.IsNullOrWhiteSpace(currentBuild))
                {
                    osBuild = currentBuild.Trim();
                    object? ubrValue = key.GetValue("UBR");
                    if (ubrValue != null && int.TryParse(ubrValue.ToString(), out int ubr))
                        osBuild = $"{osBuild}.{ubr}";
                }
            }
        }
        catch
        {
            // 读不到的字段整行隐藏
        }

        SetInfoRow(EditionRow, EditionText, edition);
        SetInfoRow(DisplayVersionRow, DisplayVersionText, displayVersion);
        SetInfoRow(InstallDateRow, InstallDateText, installDate);
        SetInfoRow(OsBuildRow, OsBuildText, osBuild);
        SetInfoRow(FeaturePackRow, FeaturePackText, ReadFeaturePack());
    }

    private static void SetInfoRow(Grid row, TextBlock valueText, string? value)
    {
        if (string.IsNullOrWhiteSpace(value))
        {
            row.Visibility = Visibility.Collapsed;
        }
        else
        {
            row.Visibility = Visibility.Visible;
            valueText.Text = value.Trim();
        }
    }

    private static string? ComposeEdition(string? editionId, int build, string? productName)
    {
        var names = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase)
        {
            ["ProfessionalWorkstation"] = "专业工作站版",
            ["ProfessionalWorkstationN"] = "专业工作站版",
            ["Professional"] = "专业版",
            ["ProfessionalN"] = "专业版",
            ["ProfessionalEducation"] = "专业教育版",
            ["Core"] = "家庭版",
            ["CoreN"] = "家庭版",
            ["CoreSingleLanguage"] = "家庭单语言版",
            ["CoreCountrySpecific"] = "家庭中文版",
            ["Home"] = "家庭版",
            ["Enterprise"] = "企业版",
            ["EnterpriseN"] = "企业版",
            ["EnterpriseS"] = "企业版 LTSC",
            ["Education"] = "教育版",
            ["EducationN"] = "教育版",
            ["ServerStandard"] = "服务器标准版",
            ["ServerDatacenter"] = "服务器数据中心版",
        };
        if (!string.IsNullOrWhiteSpace(editionId) &&
            names.TryGetValue(editionId.Trim(), out string? editionName))
        {
            string generation = build >= 22000 ? "Windows 11" : "Windows 10";
            return $"{generation} {editionName}";
        }
        return string.IsNullOrWhiteSpace(productName) ? null : productName.Trim();
    }

    private static string? ReadFeaturePack()
    {
        try
        {
            var manager = new PackageManager();
            foreach (var package in manager.FindPackagesForUser(string.Empty))
            {
                if (string.Equals(package.Id.Name, "MicrosoftWindows.Client.CBS",
                        StringComparison.OrdinalIgnoreCase))
                {
                    var version = package.Id.Version;
                    return $"Windows 功能体验包 {version.Major}.{version.Minor}." +
                           $"{version.Build}.{version.Revision}";
                }
            }
        }
        catch
        {
            // 查不到就隐藏功能包行
        }
        return null;
    }
}
