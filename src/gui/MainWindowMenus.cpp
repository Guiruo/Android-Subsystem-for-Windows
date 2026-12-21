// WSA-Next © 2026 Marek Wesołowski - wesmar
// Main window: the navigation pane's menus, context menus, accelerators and the enabled / checked state of items.
#include "gui/MainWindow.h"
#include "gui/MainWindowDetail.h"
#include "core/Update.h"
#include "host/Folders.h"
#include "host/Host.h"
#include "install/Package.h"
#include "support/Config.h"
#include "support/Text.h"
#include <algorithm>
#include <format>

namespace WN::Ui {
using namespace MainWindowDetail;

void MainWindow::BuildMenus() {
    auto& m = m_menu;
    auto item = [&m](HMENU menu, UINT id, UINT text, const wchar_t* shortcut = L"", bool radio = false) {
        m.AddItem(menu, id, Text::Get(text), shortcut, radio);
    };

    // The pane, top to bottom: identity, Home, then the sections. The button rows (Apps, Donate,
    // Update app) are placed over their rows by Layout; their buttons are in kButtons.
    m.SetIdentity(L"Android 15", Text::Get(IDS_NAV_SUBTITLE));  // the release's name, every language
    m.AddHome(Text::Get(IDS_NAV_HOME));
    m.AddSection(Text::Get(IDS_NAV_SECTION_INSTALL));

    HMENU file = m.AddMenu(Text::Get(IDS_MENU_FILE), Icon::Folder);
    item(file, CmdInstall, IDS_MI_INSTALL, L"Ctrl+I");
    item(file, CmdCancel, IDS_CANCEL, L"Esc");
    item(file, CmdCheck, IDS_MI_CHECK, L"F5");
    m.AddSeparator(file);
    item(file, CmdLaunch, IDS_MI_LAUNCH, L"Ctrl+R");
    item(file, CmdStopWsa, IDS_MI_STOP_WSA, L"Ctrl+Shift+R");
    item(file, CmdInstallApk, IDS_MI_INSTALL_APK, L"Ctrl+O");
    item(file, CmdOpenFolder, IDS_MI_OPEN_FOLDER);
    item(file, CmdChangeFolder, IDS_MI_CHANGE_FOLDER);
    m.AddSeparator(file);
    // Android's data, one submenu: copies of it, where it is, its disk.
    HMENU data = m.AddSubmenu(file, Text::Get(IDS_MI_GROUP_DATA));
    item(data, CmdBackup, IDS_MI_BACKUP);
    item(data, CmdRestore, IDS_MI_RESTORE);
    item(data, CmdDiscardPrevious, IDS_MI_DISCARD_PREVIOUS);
    m.AddSeparator(data);
    item(data, CmdMoveData, IDS_MI_MOVE_DATA);
    item(data, CmdDataBack, IDS_MI_DATA_BACK);
    m.AddSeparator(data);
    m_dataSizeMenu = m.AddSubmenu(data, Text::Get(IDS_MI_DATA_SIZE));
    for (std::size_t i = 0; i < std::size(Core::DataSize::kSizesGb); ++i)
        m.AddItem(m_dataSizeMenu, static_cast<UINT>(CmdDataSizeFirst + i), Core::DataSize::SizeText(std::uint64_t{Core::DataSize::kSizesGb[i]} << 30), {},
                  true);
    item(data, CmdCompactData, IDS_MI_COMPACT);
    m.AddSeparator(file);
    item(file, CmdUninstall, IDS_MI_UNINSTALL);
    m.AddSeparator(file);
    item(file, CmdExit, IDS_MI_EXIT, L"Ctrl+Q");

    m_sourceMenu = m.AddMenu(Text::Get(IDS_MENU_SOURCE), Icon::Globe);
    item(m_sourceMenu, CmdSourceGitHub, IDS_MI_SRC_GITHUB, L"", true);
    item(m_sourceMenu, CmdSourceMirror, IDS_MI_SRC_MIRROR, L"", true);
    item(m_sourceMenu, CmdSourceLocal, IDS_MI_SRC_LOCAL, L"", true);
    item(m_sourceMenu, CmdSourceCustom, IDS_MI_SRC_CUSTOM, L"Ctrl+E", true);
    m.AddSeparator(m_sourceMenu);
    item(m_sourceMenu, CmdReleases, IDS_MI_RELEASES);

    m.AddSection(Text::Get(IDS_NAV_SECTION_DEVICE));

    // Android: the two things opened most often, then one submenu per subject.
    HMENU android = m.AddMenu(Text::Get(IDS_MENU_ANDROID), Icon::Phone);
    item(android, CmdAndroidSettings, IDS_MI_ANDROID_SETTINGS);
    item(android, CmdAndroidFiles, IDS_MI_ANDROID_FILES);
    m.AddItem(android, CmdUsbDevices, Text::Get(IDS_USB_TITLE) + L"…", L"Ctrl+U");
    m.AddSeparator(android);

    HMENU play = m.AddSubmenu(android, L"Google Play");  // a product name, the same in every language
    item(play, CmdRegister, IDS_TRAY_REGISTER);
    item(play, CmdRefreshGooglePlay, IDS_MI_REFRESH_GOOGLE_PLAY);

    HMENU files = m.AddSubmenu(android, Text::Get(IDS_MI_GROUP_FILES));
    item(files, CmdShareFolders, IDS_MI_SHARE_FOLDERS);
    item(files, CmdOpenSharedFolder, IDS_MI_OPEN_SHARED);
    m.AddSeparator(files);
    item(files, CmdWindowsDrives, IDS_MI_WINDOWS_DRIVES);
    m_foldersMenu = m.AddSubmenu(files, Text::Get(IDS_MI_WINDOWS_FOLDERS));
    item(m_foldersMenu, CmdWindowsFolderAdd, IDS_MI_WINDOWS_FOLDER_ADD);  // the folders go above it as it opens
    m.AddSeparator(files);
    item(files, CmdAndroidDrive, IDS_MI_ANDROID_DRIVE);

    HMENU integration = m.AddSubmenu(android, Text::Get(IDS_MI_GROUP_WINDOWS));
    item(integration, CmdAppsInWindows, IDS_MI_APPS_IN_WINDOWS);
    item(integration, CmdAppsFolder, IDS_MI_APPS_FOLDER);
    m.AddSeparator(integration);
    item(integration, CmdShareClipboard, IDS_MI_SHARE_CLIPBOARD);
    item(integration, CmdAndroidProxy, IDS_MI_ANDROID_PROXY);
    m.AddSeparator(android);

    HMENU performance = m.AddSubmenu(android, Text::Get(IDS_MI_GROUP_PERFORMANCE));
    HMENU memory = m.AddSubmenu(performance, Text::Get(IDS_MI_MEMORY));
    item(memory, CmdMemoryDefault, IDS_MI_MEMORY_DEFAULT, L"", true);
    for (std::size_t i = 0; i < std::size(kMemorySizesGb); ++i)
        m.AddItem(memory, static_cast<UINT>(CmdMemory4 + i), Text::Format(IDS_MI_MEMORY_GB, kMemorySizesGb[i]), {}, true);
    m.AddSeparator(performance);
    item(performance, CmdGles31, IDS_MI_GLES31);  // built on WSA-Next's own host graphics libraries
    item(performance, CmdVulkanApps, IDS_MI_VULKAN_APPS);
    m.AddSeparator(performance);
    item(performance, CmdReturnMemory, IDS_MI_RETURN_MEMORY);

    HMENU keymapper = m.AddSubmenu(android, Text::Get(IDS_MI_KEYMAPPER));
    item(keymapper, CmdKeymapper, IDS_MI_KEYMAPPER_ON);
    item(keymapper, CmdKeymapperHelp, IDS_MI_KEYMAPPER_HELP);
    item(keymapper, CmdNativeMouse, IDS_MI_NATIVE_MOUSE);
    m.AddSeparator(keymapper);
    item(keymapper, CmdKeymapImport, IDS_MI_KEYMAP_IMPORT);
    item(keymapper, CmdKeymapFolder, IDS_MI_KEYMAP_FOLDER);
    m.AddSeparator(keymapper);
    // The keys in the shortcut column; the menus are built anew when one changes (EditShortcutKey).
    item(keymapper, CmdScreenshotKey, IDS_MI_SCREENSHOT_KEY, Host::ScreenshotKey().c_str());
    item(keymapper, CmdMuteKey, IDS_MI_MUTE_KEY, Host::MuteKey().c_str());
    item(keymapper, CmdScreenshotFolder, IDS_MI_SCREENSHOT_FOLDER);
    item(keymapper, CmdOpenScreenshots, IDS_MI_OPEN_SCREENSHOTS);

    HMENU background = m.AddSubmenu(android, Text::Get(IDS_MI_GROUP_BACKGROUND));
    item(background, CmdKeepRunning, IDS_MI_KEEP_RUNNING, L"", true);
    item(background, CmdRunReady, IDS_MI_RUN_READY, L"", true);
    item(background, CmdRunNeeded, IDS_MI_RUN_NEEDED, L"", true);
    m.AddSeparator(background);
    item(background, CmdStopWithLastWindow, IDS_MI_STOP_WITH_LAST_WINDOW);
    m.AddSeparator(background);
    item(background, CmdTray, IDS_MI_TRAY);
    m.AddSeparator(android);

    HMENU hardware = m.AddSubmenu(android, Text::Get(IDS_MI_GROUP_HARDWARE));
    item(hardware, CmdBtToggle, IDS_SYS_BLUETOOTH);
    item(hardware, CmdNfc, IDS_MI_NFC);

    HMENU root = m.AddSubmenu(android, Text::Get(IDS_MI_GROUP_SECURITY));
    item(root, CmdElevation, IDS_MI_ELEVATION);
    item(root, CmdElevationSu, IDS_MI_ELEVATION_SU);
    item(root, CmdElevationMagisk, IDS_MI_ELEVATION_MAGISK);
    item(root, CmdElevationKernelSu, IDS_MI_ELEVATION_KERNELSU);
    m.AddSeparator(root);
    item(root, CmdScreenLock, IDS_MI_SCREEN_LOCK);
    HMENU remember = m.AddSubmenu(root, Text::Get(IDS_MI_HELLO_REMEMBER));
    item(remember, CmdHelloRememberOff, IDS_MI_HELLO_REMEMBER_OFF, L"", true);
    item(remember, CmdHelloRemember5, IDS_MI_HELLO_REMEMBER_5, L"", true);
    item(remember, CmdHelloRemember30, IDS_MI_HELLO_REMEMBER_30, L"", true);
    item(remember, CmdHelloRememberLock, IDS_MI_HELLO_REMEMBER_LOCK, L"", true);

    HMENU developer = m.AddSubmenu(android, Text::Get(IDS_MI_GROUP_DEVELOPER));
    item(developer, CmdDeveloperMode, IDS_MI_DEV_MODE);
    item(developer, CmdCopyAdb, IDS_MI_COPY_ADB);

    HMENU bluetooth = m.AddMenu(Text::Get(IDS_MENU_BLUETOOTH), Icon::Bluetooth);
    item(bluetooth, CmdBtStart, IDS_MI_BT_START, L"Ctrl+B");
    item(bluetooth, CmdBtStop, IDS_MI_BT_STOP);
    m.AddSeparator(bluetooth);
    item(bluetooth, CmdBtAutostart, IDS_MI_BT_AUTOSTART);
    m.AddSeparator(bluetooth);
    item(bluetooth, CmdBtLog, IDS_MI_BT_LOG);

    m.AddButtonRow(CmdApps);  // the Apps page: the apps panel filling the content

    m.AddSection(Text::Get(IDS_NAV_SECTION_PERSONAL));

    HMENU view = m.AddMenu(Text::Get(IDS_MENU_VIEW), Icon::View);
    item(view, CmdApps, IDS_MI_APPS, L"Ctrl+P");
    m.AddSeparator(view);
    item(view, CmdViewLog, IDS_MI_LOG, L"Ctrl+L");
    item(view, CmdCopyLog, IDS_MI_COPY_LOG);
    item(view, CmdClearLog, IDS_MI_CLEAR_LOG);
    m.AddSeparator(view);
    HMENU theme = m.AddSubmenu(view, Text::Get(IDS_MI_THEME));
    item(theme, CmdThemeAuto, IDS_MI_THEME_AUTO, L"", true);
    item(theme, CmdThemeLight, IDS_MI_THEME_LIGHT, L"", true);
    item(theme, CmdThemeDark, IDS_MI_THEME_DARK, L"", true);
    // Language: follow Windows, or English (built in) / one of the language files, each named in itself
    // and with its coverage, so a half-done translation is visible. A long list is shared evenly
    // among columns (kRows at most each) laid out as a grid: every column starts with two rows -
    // "Windows language" and a line in the first, an empty row and a line in the others - so the
    // languages stand row by row.
    HMENU language = m.AddSubmenu(view, Text::Get(IDS_MI_LANGUAGE));
    m_languages = Text::Available();
    const std::size_t count = std::min<std::size_t>(m_languages.size(), CmdLanguageLast - CmdLanguageFirst + 1);
    constexpr std::size_t kRows = 12;
    const std::size_t columns = std::max<std::size_t>(1, (count + kRows - 1) / kRows);
    const std::size_t rows = std::max<std::size_t>(1, (count + columns - 1) / columns);
    m.AddItem(language, CmdLanguageAuto, Text::Format(IDS_LANGUAGE_AUTO, LanguageName(Text::Detect())), {}, true);
    m.AddSeparator(language);
    for (std::size_t i = 0; i < count; ++i) {
        if (i > 0 && i % rows == 0) {
            m.AddSeparator(language, true, true);
            m.AddSeparator(language);
        }
        const Text::Language& l = m_languages[i];
        m.AddItem(language, static_cast<UINT>(CmdLanguageFirst + i), l.name, l.code == L"en" ? std::wstring() : std::format(L"{}%", l.Coverage()),
                  true);
    }

    HMENU help = m.AddMenu(Text::Get(IDS_MENU_HELP), Icon::Info);
    item(help, CmdUpdateApp, IDS_MI_UPDATE_APP);
    item(help, CmdUpdateCheck, IDS_MI_UPDATE_CHECK);
    m.AddSeparator(help);
    item(help, CmdHelpCli, IDS_MI_HELP_CLI, L"F1");
    item(help, CmdAbout, IDS_MI_ABOUT);

    m.AddButtonRow(CmdSupport);
    m.AddButtonRow(CmdUpdateApp);  // shown only while a newer WSA-Next is out (Layout)

    m_logMenu = m.CreatePopup();
    item(m_logMenu, CmdCopyLog, IDS_MI_COPY_LOG, L"Ctrl+C");
    item(m_logMenu, CmdClearLog, IDS_MI_CLEAR_LOG);

    // An app in the apps panel: its "More" button, a right click, Shift+F10.
    m_appMenu = m.CreatePopup();
    item(m_appMenu, CmdAppLaunch, IDS_MI_APP_LAUNCH, L"Enter");
    item(m_appMenu, CmdAppSettings, IDS_MI_APP_SETTINGS);
    item(m_appMenu, CmdAppForLaunch, IDS_MI_APP_FOR_LAUNCH);
    item(m_appMenu, CmdAppStore, IDS_MI_APP_STORE);
    item(m_appMenu, CmdAppShortcut, IDS_MI_APP_SHORTCUT);
    item(m_appMenu, CmdAppCopy, IDS_MI_APP_COPY);
    m.AddSeparator(m_appMenu);
    item(m_appMenu, CmdAppClear, IDS_MI_APP_CLEAR);
    item(m_appMenu, CmdAppUninstall, IDS_MI_APP_UNINSTALL, L"Del");
    m.AddSeparator(m_appMenu);
    item(m_appMenu, CmdAppsRefresh, IDS_MI_APPS_REFRESH);

    RECT client{};
    GetClientRect(m_hwnd, &client);
    if (client.right > 0) Layout();  // the pane and cards follow the language
}

void MainWindow::BuildAccelerators() {
    ACCEL keys[] = {
        {FVIRTKEY | FCONTROL, 'I', CmdInstall}, {FVIRTKEY, VK_F5, CmdCheck},          {FVIRTKEY | FCONTROL, 'R', CmdLaunch},
        {FVIRTKEY | FCONTROL, 'O', CmdInstallApk}, {FVIRTKEY | FCONTROL, 'P', CmdApps},
        {FVIRTKEY | FCONTROL, 'Q', CmdExit},    {FVIRTKEY | FCONTROL, 'E', CmdSourceCustom}, {FVIRTKEY | FCONTROL, 'L', CmdViewLog},
        {FVIRTKEY | FCONTROL, 'U', CmdUsbDevices},
        {FVIRTKEY, VK_F1, CmdHelpCli},          {FVIRTKEY | FCONTROL, 'B', CmdBtStart},      {FVIRTKEY | FCONTROL | FSHIFT, 'R', CmdStopWsa},
    };
    m_accel.reset(CreateAcceleratorTableW(keys, static_cast<int>(std::size(keys))));
}

// Android > Windows folders in Android: the folders added, each with the place it has in Android, then
// "Add a folder". A click on a folder removes it.
void MainWindow::FillWindowsFolders() {
    m_menu.Clear(m_foldersMenu);
    m_folderItems = Host::WindowsFolders();
    if (m_folderItems.size() > CmdWindowsFolderLast - CmdWindowsFolderFirst + 1) m_folderItems.resize(CmdWindowsFolderLast - CmdWindowsFolderFirst + 1);
    const std::vector<Host::WindowsShare> shares = Host::WindowsShares();
    for (std::size_t i = 0; i < m_folderItems.size(); ++i) {
        std::wstring where;
        for (const Host::WindowsShare& share : shares)
            if (_wcsicmp(share.path.c_str(), m_folderItems[i].c_str()) == 0) where = L"PC/" + share.name;
        m_menu.AddItem(m_foldersMenu, static_cast<UINT>(CmdWindowsFolderFirst + i), m_folderItems[i], where);
    }
    if (!m_folderItems.empty()) m_menu.AddSeparator(m_foldersMenu);
    m_menu.AddItem(m_foldersMenu, CmdWindowsFolderAdd, Text::Get(IDS_MI_WINDOWS_FOLDER_ADD));
}

// Enabled / checked state of every item of `menu`, from the same rules as the buttons.
void MainWindow::ApplyMenuState(HMENU menu) const {
    const std::wstring source = SourceKey();
    const bool automatic = Text::Automatic();
    const std::wstring language = Text::Current();
    const std::uint32_t remember = Host::HelloRememberMinutes();
    const std::uint64_t memory = Install::VmMemory();
    const Install::SubsystemResources running = Install::WsaSubsystemResources();
    const ThemeMode theme = GetThemeMode();
    if (menu == m_dataSizeMenu) m_dataDisk = Core::DataSize::Current();  // a read of the disk's header, WSA running or not
    for (int i = 0; i < GetMenuItemCount(menu); ++i) {
        const UINT id = GetMenuItemID(menu, i);
        if (id == static_cast<UINT>(-1) || id == 0) continue;  // separator or submenu
        EnableMenuItem(menu, id, MF_BYCOMMAND | (Can(id) ? MF_ENABLED : MF_GRAYED));
        bool checked = false;
        if (id == CmdLanguageAuto) {
            checked = automatic;
        } else if (id >= CmdWindowsFolderFirst && id <= CmdWindowsFolderLast) {
            checked = true;  // shared: a click removes it
        } else if (id >= CmdDataSizeFirst && id <= CmdDataSizeLast) {
            checked = m_dataDisk && m_dataDisk->size == std::uint64_t{Core::DataSize::kSizesGb[id - CmdDataSizeFirst]} << 30;
        } else if (id >= CmdLanguageFirst && id <= CmdLanguageLast) {
            const std::size_t index = id - CmdLanguageFirst;
            checked = !automatic && index < m_languages.size() && m_languages[index].code == language;
        } else {
            switch (id) {
            case CmdUpdateCheck: checked = Core::Update::AutomaticCheck(); break;
            case CmdSourceGitHub: checked = source == L"github"; break;
            case CmdSourceMirror: checked = source == L"mirror"; break;
            case CmdSourceLocal: checked = source == L"local"; break;
            case CmdSourceCustom: checked = source == L"custom"; break;
            case CmdViewLog: checked = m_logVisible; break;
            case CmdApps: checked = m_apps.IsOpen(); break;
            case CmdAppForLaunch: checked = m_apps.SelectedIsLaunchButtonApp(); break;
            case CmdBtAutostart: checked = m_btAutostart; break;
            case CmdBtToggle: checked = m_btRunning; break;
            case CmdNfc: checked = Host::NfcEnabled(); break;
            case CmdElevation: checked = Host::ElevationEnabled(); break;
            case CmdElevationSu: checked = Host::ElevationSuEnabled() && !Host::MagiskEnabled() && !Host::KernelSuEnabled(); break;
            case CmdElevationMagisk: checked = Host::MagiskEnabled(); break;
            case CmdElevationKernelSu: checked = Host::KernelSuEnabled(); break;
            case CmdShareFolders: checked = Install::UserFolderSharing(); break;
            case CmdDeveloperMode: checked = Install::DeveloperMode(); break;
            case CmdGles31: checked = Install::Gles31(); break;
            case CmdVulkanApps: checked = Install::VulkanForApps(); break;
            case CmdThemeAuto: checked = theme == ThemeMode::Automatic; break;
            case CmdThemeLight: checked = theme == ThemeMode::Light; break;
            case CmdThemeDark: checked = theme == ThemeMode::Dark; break;
            case CmdMemoryDefault: checked = memory == 0; break;
            case CmdMemory4: case CmdMemory6: case CmdMemory8: case CmdMemory12: case CmdMemory16:
                checked = memory == std::uint64_t{kMemorySizesGb[id - CmdMemory4]} << 30;
                break;
            case CmdTray: checked = Host::TrayEnabled(); break;
            case CmdStopWithLastWindow: checked = Host::StopWithLastWindowEnabled(); break;
            case CmdReturnMemory: checked = Host::ReturnMemoryEnabled(); break;
            case CmdKeepRunning: checked = running == Install::SubsystemResources::Continuous; break;
            case CmdRunReady: checked = running == Install::SubsystemResources::PartiallyRunning; break;
            case CmdRunNeeded: checked = running == Install::SubsystemResources::AsNeeded; break;
            case CmdKeymapper: checked = Host::KeymapperEnabled(); break;
            case CmdNativeMouse: checked = Host::NativeMouseEnabled(); break;
            case CmdAppsInWindows: checked = Host::AppsInWindowsEnabled(); break;
            case CmdAppsFolder: checked = !Host::AppsFolder().empty(); break;
            case CmdAndroidDrive: checked = Host::AndroidDriveEnabled(); break;
            case CmdAndroidProxy: checked = Host::AndroidProxyEnabled(); break;
            case CmdWindowsDrives: checked = Host::WindowsDrivesEnabled(); break;
            case CmdHelloRememberOff: checked = remember == 0; break;
            case CmdHelloRemember5: checked = remember == 5; break;
            case CmdHelloRemember30: checked = remember == 30; break;
            case CmdHelloRememberLock: checked = remember == Host::kHelloUntilLocked; break;
            default: continue;
            }
        }
        CheckMenuItem(menu, id, MF_BYCOMMAND | (checked ? MF_CHECKED : MF_UNCHECKED));
    }
}

void MainWindow::ShowContextMenu(HWND target, POINT screen) {
    if (target == m_log.hwnd()) m_menu.TrackContext(m_hwnd, m_logMenu, screen);
}

// ---------------------------------------------------------------------------
// The Settings-style pages beside the navigation pane
// ---------------------------------------------------------------------------
namespace {

// A checked item that is not a radio choice stands on its page as a switch. The menu tree does
// not say which items can be checked, so they are named here: every item ApplyMenuState checks
// that is not a radio item (the Windows folders, checked while shared, among them).
bool IsToggleCommand(UINT id) {
    if (id >= CmdWindowsFolderFirst && id <= CmdWindowsFolderLast) return true;
    switch (id) {
    case CmdUpdateCheck: case CmdViewLog: case CmdApps: case CmdBtAutostart: case CmdBtToggle:
    case CmdNfc: case CmdElevation: case CmdElevationSu: case CmdElevationMagisk: case CmdElevationKernelSu:
    case CmdShareFolders: case CmdDeveloperMode: case CmdGles31: case CmdVulkanApps: case CmdTray:
    case CmdStopWithLastWindow: case CmdReturnMemory: case CmdKeymapper: case CmdNativeMouse:
    case CmdAppsInWindows: case CmdAppsFolder: case CmdAndroidDrive: case CmdAndroidProxy:
    case CmdWindowsDrives:
        return true;
    default:
        return false;
    }
}

// Page metrics, DIP: Settings' rows and the air between its groups.
constexpr float kPageRowH = 52, kGroupTitleH = 22, kGroupTitleGap = 6, kGroupGap = 20;

// A page switch, as in Settings: the content fades in rising kPageRise DIP over
// kPageAnimMs, the pane's indicator travels between the rows over kNavAnimMs, both easing out.
constexpr ULONGLONG kPageAnimMs = 280, kNavAnimMs = 200;
constexpr float kPageRise = 26;

float EaseOut(float t) {  // cubic
    const float u = 1.0f - std::clamp(t, 0.0f, 1.0f);
    return 1.0f - u * u * u;
}

// Windows' own animation setting (Settings > Accessibility > Visual effects > Animation
// effects): off there, pages switch at once here too.
bool AnimationsEnabled() {
    BOOL enabled = TRUE;
    return !SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &enabled, 0) || enabled;
}

}  // namespace

int MainWindow::PageMenu(Page page) const {
    switch (page) {
    case Page::File: return 0;
    case Page::Source: return 1;
    case Page::Android: return 2;
    case Page::Bluetooth: return 3;
    case Page::View: return 4;
    case Page::Help: return 5;
    default: return -1;  // Home, Apps
    }
}

MainWindow::Page MainWindow::MenuPage(int menu) const {
    static constexpr Page kPages[] = {Page::File, Page::Source, Page::Android, Page::Bluetooth, Page::View, Page::Help};
    return menu >= 0 && menu < static_cast<int>(std::size(kPages)) ? kPages[menu] : Page::Home;
}

std::wstring MainWindow::PageTitle() const {
    if (m_page == Page::Home) return Text::Get(IDS_NAV_HOME);
    if (m_page == Page::Apps) return Text::Get(IDS_BTN_APPS);
    return m_menu.MenuLabel(static_cast<std::size_t>(PageMenu(m_page)));
}

void MainWindow::ShowPage(Page page, bool focusPage) {
    if (page == m_page) {
        if (PageMenu(page) >= 0) RebuildPage();  // the same page again: its state, read anew
    } else {
        const bool appsHadFocus = m_page == Page::Apps && GetFocus() == m_apps.hwnd();
        // Where the pane's indicator stands now: the old row, or mid-flight when pages are
        // clicked in quick succession (the newest page wins, nothing queues).
        const D2D1_RECT_F indicatorFrom = m_pageAnim ? PageAnimIndicator() : NavRowRect(m_page);
        m_page = page;
        m_pageScroll.offset = 0;
        m_pageSelected = m_pageHot = -1;
        // The apps panel is the Apps page; every other page puts it away. The hook it calls
        // (AppsHooks) lays the window out and must not read this as the panel closing itself.
        m_pageSwitching = true;
        if (page == Page::Apps) m_apps.Open(true);
        else if (m_apps.IsOpen()) m_apps.Open(false);
        m_pageSwitching = false;
        if (PageMenu(page) >= 0) {
            RebuildPage();
            for (std::size_t i = 0; i < m_pageRows.size(); ++i)
                if (!m_pageRows[i].group && m_pageRows[i].enabled) {
                    m_pageSelected = static_cast<int>(i);
                    break;
                }
        } else {
            m_pageRows.clear();
        }
        Layout();
        BeginPageAnimation(indicatorFrom);
        m_access.ChildrenChanged();
        if (appsHadFocus && page != Page::Apps && !focusPage) {
            m_pageFocus = true;  // the panel had the keyboard; the page rows take it
            SetFocus(m_hwnd);
        }
    }
    if (focusPage) {
        m_pageFocus = true;
        SetFocus(m_hwnd);  // the page rows take the keyboard (WM_SETFOCUS lets them keep it)
    }
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

D2D1_RECT_F MainWindow::NavRowRect(Page page) const {
    if (page == Page::Home) return m_menu.HomeRect();
    if (page == Page::Apps) return m_menu.ButtonRect(CmdApps);
    return m_menu.MenuRect(PageMenu(page));
}

D2D1_RECT_F MainWindow::PageAnimIndicator() const {
    const float t = EaseOut(static_cast<float>(GetTickCount64() - m_pageAnimStart) / static_cast<float>(kNavAnimMs));
    const auto at = [t](float from, float to) { return from + (to - from) * t; };
    return {at(m_pageAnimFrom.left, m_pageAnimTo.left), at(m_pageAnimFrom.top, m_pageAnimTo.top),
            at(m_pageAnimFrom.right, m_pageAnimTo.right), at(m_pageAnimFrom.bottom, m_pageAnimTo.bottom)};
}

void MainWindow::SetContentOpacity(float opacity) {
    m_contentOpacity = opacity;
    for (UINT id : {CmdSourceMenu, CmdChangeFolder, CmdBtToggle, CmdCancel, CmdLaunch, CmdInstall, CmdRegister, CmdExpand})
        m_looks[id].opacity = opacity;
}

void MainWindow::BeginPageAnimation(D2D1_RECT_F from) {
    const D2D1_RECT_F to = NavRowRect(m_page);
    const bool usable = from.right > from.left && to.right > to.left;
    if (!AnimationsEnabled() || !usable) {
        EndPageAnimation();  // at once, and nothing left over from a switch cut short
        return;
    }
    m_pageAnim = true;
    m_pageAnimStart = GetTickCount64();
    m_pageAnimFrom = from;
    m_pageAnimTo = to;
    m_contentDy = m_fonts.F(kPageRise);
    SetContentOpacity(0);
    ButtonLook& apps = m_looks[CmdApps];
    apps.selected = false;  // the travelling indicator stands for the selection meanwhile
    apps.navIndicator = true;
    apps.navIndicatorDy = from.top - m_menu.ButtonRect(CmdApps).top;
    Layout();  // the child controls take their lowered places
    InvalidateRect(GetDlgItem(m_hwnd, CmdApps), nullptr, FALSE);
    StartAnimation();
}

bool MainWindow::TickPageAnimation() {
    if (!m_pageAnim) return false;
    const ULONGLONG elapsed = GetTickCount64() - m_pageAnimStart;
    if (elapsed >= kPageAnimMs) {
        EndPageAnimation();
        return false;
    }
    const float t = EaseOut(static_cast<float>(elapsed) / static_cast<float>(kPageAnimMs));
    m_contentDy = m_fonts.F(kPageRise) * (1.0f - t);
    SetContentOpacity(t);
    ButtonLook& apps = m_looks[CmdApps];
    apps.navIndicatorDy = PageAnimIndicator().top - m_menu.ButtonRect(CmdApps).top;
    Layout();  // the child controls rise with the page; the whole window repaints
    InvalidateRect(GetDlgItem(m_hwnd, CmdApps), nullptr, FALSE);
    return true;
}

void MainWindow::EndPageAnimation() {
    if (!m_pageAnim && m_contentDy == 0 && m_contentOpacity == 1) return;
    m_pageAnim = false;
    m_contentDy = 0;
    SetContentOpacity(1);
    ButtonLook& apps = m_looks[CmdApps];
    apps.navIndicator = false;
    apps.navIndicatorDy = 0;
    apps.selected = m_page == Page::Apps;
    Layout();  // everything back at its exact place
    InvalidateRect(GetDlgItem(m_hwnd, CmdApps), nullptr, FALSE);
}

// The current page's rows from its menu tree: a submenu is a group (its name above its card),
// a separator breaks the card, the blank separators of the language columns are dropped, and a
// nested submenu (memory, the Windows folders, the data disk's size...) is a group of its own,
// the rest of its parent's card following it. The state of every item is the menu's own:
// ApplyMenuState over the whole tree first, the Windows folders filled as their submenu opens.
void MainWindow::RebuildPage() {
    const int menu = PageMenu(m_page);
    if (menu < 0 || !m_hwnd) return;
    const UINT selectedId = m_pageSelected >= 0 && m_pageSelected < static_cast<int>(m_pageRows.size())
                                ? m_pageRows[static_cast<std::size_t>(m_pageSelected)].id
                                : 0;
    HMENU root = m_menu.MenuAt(static_cast<std::size_t>(menu));
    const std::function<void(HMENU)> prepare = [&](HMENU current) {
        if (current == m_foldersMenu) FillWindowsFolders();
        ApplyMenuState(current);
        for (int i = 0; i < GetMenuItemCount(current); ++i)
            if (HMENU child = GetSubMenu(current, i)) prepare(child);
    };
    prepare(root);

    std::vector<PageRow> rows;
    bool cardOpen = false;
    const std::function<void(const std::vector<MenuBar::Node>&, const std::wstring&)> walk =
        [&](const std::vector<MenuBar::Node>& nodes, const std::wstring& title) {
            bool titleShown = false;
            for (const MenuBar::Node& node : nodes) {
                if (node.blank) continue;  // a column spacer of the old menu, not a break
                if (node.separator) {
                    cardOpen = false;
                    continue;
                }
                if (node.submenu) {
                    cardOpen = false;
                    walk(node.children, Access::Plain(node.text));
                    cardOpen = false;  // what follows stands in a card of its own
                    continue;
                }
                const bool startsCard = !cardOpen;
                if (!cardOpen) {
                    if (!titleShown && !title.empty()) {
                        PageRow group;
                        group.group = true;
                        group.text = title;
                        rows.push_back(std::move(group));
                        titleShown = true;
                    }
                    cardOpen = true;
                }
                PageRow row;
                row.cardStart = startsCard;
                row.text = Access::Plain(node.text);
                row.shortcut = node.shortcut;
                row.id = node.id;
                row.radio = node.radio;
                row.toggle = !node.radio && IsToggleCommand(node.id);
                row.checked = node.checked;
                row.enabled = node.enabled;
                rows.push_back(std::move(row));
            }
        };
    walk(m_menu.Snapshot(root), {});
    m_pageRows = std::move(rows);
    m_pageSelected = -1;
    for (std::size_t i = 0; i < m_pageRows.size(); ++i)
        if (selectedId && m_pageRows[i].id == selectedId && !m_pageRows[i].group) m_pageSelected = static_cast<int>(i);
    if (m_pageHot >= static_cast<int>(m_pageRows.size())) m_pageHot = -1;
    LayoutPage();
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void MainWindow::LayoutPage() {
    const auto& f = m_fonts;
    float y = 0;
    for (std::size_t i = 0; i < m_pageRows.size(); ++i) {
        PageRow& row = m_pageRows[i];
        if (row.group) {
            if (y > 0) y += f.F(kGroupGap);
            row.height = f.F(kGroupTitleH + kGroupTitleGap);
        } else {
            // A card without a title still stands apart from the card before it.
            if (row.cardStart && i > 0 && !m_pageRows[i - 1].group) y += f.F(kGroupGap);
            row.height = f.F(kPageRowH);
        }
        row.top = y;
        y += row.height;
    }
    m_pageScroll.content = y;
    m_pageScroll.view = std::max(0.0f, m_pageRect.bottom - m_pageRect.top);
    m_pageScroll.Clamp();
}

void MainWindow::PaintPage(Canvas& c) {
    const auto& f = m_fonts;
    const D2D1_RECT_F& view = m_pageRect;
    c.PushClip(view);
    const float left = view.left, right = view.right - (m_pageScroll.Visible() ? f.F(12) : 0);
    std::size_t i = 0;
    while (i < m_pageRows.size()) {
        const PageRow& row = m_pageRows[i];
        const float top = view.top + row.top - m_pageScroll.offset;
        if (row.group) {
            if (top + row.height > view.top && top < view.bottom)
                c.Text(row.text, {left + f.F(2), top, right, top + f.F(kGroupTitleH)}, Font::Strong, Color::Text);
            ++i;
            continue;
        }
        // A card: the command rows that stand together, on one layer with dividers between.
        std::size_t j = i + 1;
        while (j < m_pageRows.size() && !m_pageRows[j].group && !m_pageRows[j].cardStart) ++j;
        const float cardTop = top;
        const float cardBottom = view.top + m_pageRows[j - 1].top + m_pageRows[j - 1].height - m_pageScroll.offset;
        if (cardBottom > view.top && cardTop < view.bottom) {
            const D2D1_RECT_F card{left, cardTop, right, cardBottom};
            c.Fill(card, Color::Card, f.F(kRadius));
            c.Stroke(card, Color::CardStroke, f.F(kRadius));
            for (std::size_t k = i; k < j; ++k) {
                const PageRow& r = m_pageRows[k];
                const float rowTop = view.top + r.top - m_pageScroll.offset;
                const D2D1_RECT_F rect{left, rowTop, right, rowTop + r.height};
                if (rect.bottom <= view.top || rect.top >= view.bottom) continue;
                if (k > i)  // the divider between two rows of the card
                    c.Line({left + f.F(16), rowTop + 0.5f}, {right - f.F(16), rowTop + 0.5f}, Color::CardStroke);
                if (static_cast<int>(k) == m_pageHot && r.enabled) c.Fill(Inset(rect, f.F(4), f.F(2)), Color::Hover, f.F(6));
                if (static_cast<int>(k) == m_pageSelected && m_pageFocus)
                    c.Stroke(Inset(rect, f.F(2), f.F(2)), Color::Text3, f.F(6), f.F(1.5f));
                const D2D1_COLOR_F fg = r.enabled ? Color::Text : Color::TextDisabled;
                // The control at the row's right: a switch, a radio circle or a chevron, with
                // the shortcut (or a note: a folder's place, a language's coverage) before it.
                const float controlW = r.toggle ? f.F(44) : f.F(24);
                const float controlRight = right - f.F(16);
                const float mid = (rect.top + rect.bottom) / 2;
                float textRight = controlRight - controlW - f.F(12);
                if (!r.shortcut.empty()) {
                    const float w = c.Width(r.shortcut, Font::Caption);
                    c.Text(r.shortcut, {textRight - w, rect.top, textRight, rect.bottom}, Font::Caption,
                           r.enabled ? Color::Text3 : Color::TextDisabled, Align::Right);
                    textRight -= w + f.F(12);
                }
                c.Text(r.text, {left + f.F(16), rect.top, textRight, rect.bottom}, Font::Body, fg);
                if (r.toggle) {
                    const D2D1_RECT_F track{controlRight - f.F(40), mid - f.F(10), controlRight, mid + f.F(10)};
                    if (r.checked && r.enabled) {
                        c.Fill(track, Color::Accent, f.F(10));
                        c.Circle({track.right - f.F(10), mid}, f.F(7), Color::OnAccent);
                    } else {
                        c.Fill(track, r.enabled ? Color::Control : Color::ControlDisabled, f.F(10));
                        c.Stroke(track, Color::ControlStroke, f.F(10));
                        // The knob at the end its state says, dimmed while the row is not usable.
                        c.Circle({r.checked ? track.right - f.F(10) : track.left + f.F(10), mid}, f.F(7),
                                 r.enabled ? Color::Text2 : Color::TextDisabled);
                    }
                } else if (r.radio) {
                    const D2D1_POINT_2F centre{controlRight - f.F(12), mid};
                    if (r.checked) {
                        c.Circle(centre, f.F(10), r.enabled ? Color::Accent : Color::TextDisabled);
                        c.Circle(centre, f.F(4), Color::OnAccent);
                    } else {
                        c.Circle(centre, f.F(10), Color::Control);
                        c.Stroke({centre.x - f.F(10), centre.y - f.F(10), centre.x + f.F(10), centre.y + f.F(10)},
                                 r.enabled ? Color::ControlStroke : Color::TextDisabled, f.F(10));
                    }
                } else {
                    c.Text(std::wstring(1, Icon::ChevronRight),
                           {controlRight - f.F(24), rect.top, controlRight, rect.bottom}, Font::IconSmall,
                           r.enabled ? Color::Text3 : Color::TextDisabled, Align::Center);
                }
            }
        }
        i = j;
    }
    c.PopClip();
    const RECT area{static_cast<LONG>(view.left), static_cast<LONG>(view.top), static_cast<LONG>(view.right),
                    static_cast<LONG>(view.bottom)};
    m_pageScroll.Draw(c, area);
}

int MainWindow::PageRowAt(POINT client) const {
    const float x = static_cast<float>(client.x), y = static_cast<float>(client.y);
    if (x < m_pageRect.left || x >= m_pageRect.right || y < m_pageRect.top || y >= m_pageRect.bottom) return -1;
    // While a switch animates the rows stand m_contentDy lower than their places.
    const float contentY = y - m_pageRect.top - m_contentDy + m_pageScroll.offset;
    for (std::size_t i = 0; i < m_pageRows.size(); ++i) {
        const PageRow& row = m_pageRows[i];
        if (!row.group && contentY >= row.top && contentY < row.top + row.height) return static_cast<int>(i);
    }
    return -1;
}

void MainWindow::SelectPageRow(int row, bool ensureVisible) {
    if (row < 0 || row >= static_cast<int>(m_pageRows.size()) || m_pageRows[static_cast<std::size_t>(row)].group) return;
    m_pageSelected = row;
    if (ensureVisible) {
        const PageRow& r = m_pageRows[static_cast<std::size_t>(row)];
        m_pageScroll.EnsureVisible(r.top, r.top + r.height);
    }
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void MainWindow::MovePageSelection(int delta, bool page) {
    std::vector<int> enabled;
    for (std::size_t i = 0; i < m_pageRows.size(); ++i)
        if (!m_pageRows[i].group && m_pageRows[i].enabled) enabled.push_back(static_cast<int>(i));
    if (enabled.empty()) return;
    const int step = page ? std::max(1, static_cast<int>(m_pageScroll.view / m_fonts.F(kPageRowH)) - 1) : 1;
    int at = 0;
    for (std::size_t i = 0; i < enabled.size(); ++i)
        if (enabled[i] == m_pageSelected) at = static_cast<int>(i);
    at = std::clamp(at + delta * step, 0, static_cast<int>(enabled.size()) - 1);
    SelectPageRow(enabled[static_cast<std::size_t>(at)], true);
}

void MainWindow::ActivatePageRow(int row) {
    if (row < 0 || row >= static_cast<int>(m_pageRows.size())) return;
    const PageRow& r = m_pageRows[static_cast<std::size_t>(row)];
    if (r.group || !r.enabled) return;
    SelectPageRow(row, false);
    OnCommand(r.id, 0, nullptr);  // the command itself, exactly as the menu sent it
}

}  // namespace WN::Ui
