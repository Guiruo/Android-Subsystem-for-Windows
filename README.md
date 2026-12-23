# Windows 工作区设置

将 Explorer Patcher 的全部设置集中到原生 Windows 界面中统一管理，
并提供 Surface 平板模式手动开关（Windows 10 有的手动开关，Windows 11 砍掉了）。

## 原理

改系统姿态信号注册表值，和原来的「关闭Windows平板模式.reg」是同一个值：

`HKLM\SYSTEM\CurrentControlSet\Control\PriorityControl\ConvertibleSlateMode`

- `0` = 平板姿态
- `1` = 笔记本姿态

写完广播 `WM_SETTINGCHANGE`（LPARAM 为 `ConvertibleSlateMode`），
让任务栏和应用立刻重新查询姿态。

## 使用

双击 `build.bat` 编译，成品在 `publish\WindowsWorkspace.exe`，
自带运行时，之后直接双击 exe 即可，也可以固定到开始菜单。

界面里有大开关和「开启 / 关闭平板模式」两个按钮，
当前状态区会显示注册表值、系统指标和 ConvertibilityEnabled。
切换时弹一次管理员权限确认（写入系统注册表需要管理员权限），平时开窗不需要。

装拆 Type Cover 时 Surface 驱动可能把值改回硬件姿态，再点一次开关即可。
切换后任务栏没变化，先确认设置 > 个性化 > 任务栏 >
任务栏行为里「为触控交互优化任务栏」已打开，还不行就点
「重启资源管理器」。「恢复原始值」可回到本软件首次切换前的值。

## EXE 安装程序

双击 `build-installer.bat` 一键生成安装包：它先按 `build.bat` 的流程
发布软件（不启动），再检查 Inno Setup 6，没有就用 winget 自动安装，
简体中文向导语言文件已随包内嵌在 `installer/ChineseSimplified.isl`
（Inno Setup 本身不自带简体中文，官方仓库也已无中文文件，所以不再
联网下载），向导中英双语并列、默认简体中文，最后编译出
安装包。生成成功后窗口会打印安装包路径，文件在
`output\WindowsWorkspaceSettings-Setup-3.1.75.exe`。

双击这个安装包即可安装：中文向导，默认装到
`C:\Program Files\WindowsWorkspaceSettings`，开始菜单建
「Windows 工作区设置」快捷方式，桌面快捷方式可选（默认不勾），
完成页可勾选立即启动。卸载在系统「设置 > 应用」里进行，
卸载只删安装目录和快捷方式，不删 AppData 里的用户配置，
也不动 Explorer Patcher 的设置。

## 快捷方式参数

不想开界面时，可以给 exe 建快捷方式并加参数，双击直接切换：

- `WindowsWorkspace.exe --tablet` 开启平板模式
- `WindowsWorkspace.exe --laptop` 关闭平板模式
- `WindowsWorkspace.exe --toggle` 在两种模式间切换

## 开发

纯正 WinUI 3（Windows App SDK）非打包应用，Mica 材质、原生控件与动画。
WinUI 3 的 XAML 编译器是 Windows 专属，工程需在 Windows 上编译。
开发者：归若

## 2.0.0

导航式界面整合 Explorer Patcher 设置：任务栏、系统托盘、文件资源管理器、
开始菜单、窗口切换、天气、聚焦、其他、更新、高级共 114 项设置，
读写 Explorer Patcher 使用的同一套注册表。Explorer Patcher 本体需另行安装。

## 2.0.1

修复 Virtualized_ 虚拟化设置项的读写映射（任务栏位置、自动隐藏、天气开关、
开始菜单四项、ForceStartSize、NoStartMenuMorePrograms、禁用窗口圆角、
文件资源管理器控制界面、注册为 Shell 扩展、禁用现代搜索栏），与 Explorer Patcher 属性
界面走同一真实位置；补齐 LogonLogoffShutdownSounds 与 SearchboxTaskbarMode
的特殊写入；补齐残留英文标签汉化。

## 2.1.0

导航顺序调整为任务栏、系统托盘、文件资源管理器、开始菜单、窗口切换、天气、
聚焦、其他、更新、高级、平板模式、关于；删除 Explorer Patcher 内核页；
新增关于页，显示开发者头像、软件介绍与当前系统版本。

## 2.2.0

软件更名为「Windows 工作区设置」，可执行文件改为 `WindowsWorkspace.exe`；
软件图标换成设置面板加任务栏的彩色图标，由 `make-icon.ps1` 绘制生成。

## 2.2.2

全面自查修复：注册表写入被系统拒绝时自动以管理员权限重试（额外按钮等
受保护值可正常保存），取消确认明确提示；保存失败或回读不一致时控件
恢复真实值；错误提示全部中文；文本设置清空恢复默认并通知天气小组件刷新。

## 3.1.75

软件名定为「Windows 工作区设置」，版本号 3.1.75；新增 EXE 安装程序
打包（`build-installer.bat` + `installer.iss`，Inno Setup 6），
可生成中文向导的 `WindowsWorkspaceSettings-Setup-3.1.75.exe`。
