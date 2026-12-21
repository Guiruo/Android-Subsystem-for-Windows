// WSA-Next © 2026 Marek Wesołowski - wesmar
// Main window: compact, Per-Monitor-V2 aware, Mica backdrop. A Windows 11 Settings-style
// navigation pane down the left (gui/Menus.h) holds Home and the sections; a click on a row
// opens its page beside the pane, as in Settings:
//
//   Home             release card, This PC, components, the expandable log
//   File / Source / Android / Bluetooth / View / Help
//                    the row's menu tree as grouped cards of rows: a switch for a checked
//                    item, a radio circle for a choice, a chevron for an action
//   Apps             the Android apps (gui/AppsPanel.h) filling the page
//   Update app       a direct action, no page, shown while a newer WSA-Next is out
#pragma once
#include "core/DataSize.h"
#include "core/Install.h"
#include "core/Manifest.h"
#include "core/Release.h"
#include "core/System.h"
#include "gui/Accessibility.h"
#include "gui/AppsPanel.h"
#include "gui/Menus.h"
#include "gui/Theme.h"
#include "gui/Tooltip.h"
#include "gui/Widgets.h"
#include "support/Handle.h"
#include "support/HostEvents.h"
#include "support/Text.h"
#include <ShObjIdl.h>
#include <shellapi.h>
#include <filesystem>
#include <optional>
#include <stop_token>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace WN::Ui {

class MainWindow : private Access::Content {
public:
    explicit MainWindow(HINSTANCE instance);
    ~MainWindow();
    MainWindow(const MainWindow&) = delete;
    MainWindow& operator=(const MainWindow&) = delete;

    // true: the window is up; false: another WSA-Next window was brought forward instead;
    // error: why the window could not be created.
    Result<bool> Create(int showCommand);
    int Run();  // message loop

private:
    static LRESULT CALLBACK Proc(HWND, UINT, WPARAM, LPARAM);
    LRESULT Handle(UINT, WPARAM, LPARAM);

    // Construction / layout / painting (MainWindow.cpp, MainWindowLayout.cpp)
    void OnCreate();
    void Layout();
    void Paint();
    void PaintReleaseCard(Canvas& c);
    void PaintSystemCard(Canvas& c);
    void PaintComponentsCard(Canvas& c);
    // What the cards show, for painting and for screen readers.
    enum class RowMark { Ok, Todo, Bad, Alert, Wait };  // Alert: the user has to act outside Windows (red "!")
    struct SystemRow {
        UINT label;
        std::wstring value;
        RowMark mark;
        std::wstring note;  // what the installation will change, right of the label
    };
    [[nodiscard]] std::vector<SystemRow> SystemRows() const;
    [[nodiscard]] std::wstring InstalledText() const;
    [[nodiscard]] std::wstring MetaText() const;
    [[nodiscard]] std::wstring SummaryText() const;
    [[nodiscard]] UINT ComponentState(const Core::PlanItem& item) const;
    [[nodiscard]] float ContentHeight(bool withLog) const;  // DIP
    [[nodiscard]] float ButtonWidth() const;
    void SetLogVisible(bool visible, bool resizeWindow);
    void RestorePlacement(int showCommand);
    void KeepOnScreen();
    void SavePlacement();

    // The navigation pane, its pages and context menus (MainWindowMenus.cpp)
    void BuildMenus();
    void BuildAccelerators();
    void ApplyMenuState(HMENU menu) const;
    void ShowContextMenu(HWND target, POINT screen);

    // The page beside the pane. The menu pages stand in the pane's menu order (File, Source,
    // Android, Bluetooth, View, Help); the identifier is the enum, never the localized label,
    // so a language or theme switch stays on the same page.
    enum class Page { Home, File, Source, Android, Bluetooth, Apps, View, Help };
    void ShowPage(Page page, bool focusPage = false);
    // The switch as in Settings: the new page fades in rising from below, and the pane's
    // selected fill and accent bar travel from the old row to the new one. `from` is where
    // that indicator stands as the switch begins (mid-flight, when pages are clicked in
    // quick succession). No animation when Windows' own are off.
    void BeginPageAnimation(D2D1_RECT_F from);
    bool TickPageAnimation();   // the animation timer: true while the switch is still running
    void EndPageAnimation();    // land at once (a resize, a DPI / theme / language change)
    [[nodiscard]] D2D1_RECT_F NavRowRect(Page page) const;  // a page's row in the pane
    [[nodiscard]] D2D1_RECT_F PageAnimIndicator() const;    // the indicator's place right now
    void SetContentOpacity(float opacity);  // the Home controls fade with the page
    [[nodiscard]] std::wstring PageTitle() const;
    [[nodiscard]] int PageMenu(Page page) const;  // the pane menu behind a page, -1: Home / Apps
    [[nodiscard]] Page MenuPage(int menu) const;  // the page of a pane menu, in pane order
    // One row of a menu page, built from the menu tree (MenuBar::Snapshot): a group heading
    // (a submenu's name, above its card) or a command with its switch / radio / chevron.
    struct PageRow {
        bool group = false;
        bool cardStart = false;  // the first row of a card (a separator or a submenu broke it)
        std::wstring text, shortcut;
        UINT id = 0;
        bool radio = false, toggle = false, checked = false, enabled = true;
        float top = 0, height = 0;  // in the page's scrolled content (LayoutPage)
    };
    void RebuildPage();   // the current menu page's rows, from the menu tree and its state
    void LayoutPage();    // row places, the scroll range (the viewport is m_pageRect)
    void PaintPage(Canvas& c);
    [[nodiscard]] int PageRowAt(POINT client) const;  // the command row under it, -1: none
    void ActivatePageRow(int row);
    void MovePageSelection(int delta, bool page);  // keyboard: rows, or a pageful of them
    void SelectPageRow(int row, bool ensureVisible);

    // State (MainWindowState.cpp)
    void Refresh(bool keepResult = false);  // reads Windows and the manifest on a worker thread
    void OnRefreshed(Core::SystemInfo system, std::optional<Core::Manifest> manifest, std::wstring error);
    void UpdatePlan();
    void UpdateControls();
    [[nodiscard]] bool Can(UINT command) const;
    void SetStatus(Level level, std::wstring text, bool announce = true);  // announce: read out to screen readers
    void StatusFromPlan();
    void Log(Level level, std::wstring text);
    void SetTaskbar(TBPFLAG state, int permille = 0);
    void StartAnimation();
    [[nodiscard]] std::wstring SourceKey() const;
    [[nodiscard]] std::wstring SourceUrl() const;
    [[nodiscard]] std::wstring SourceSummary() const;
    [[nodiscard]] std::wstring ComponentName(const Core::Component& c) const;

    // Commands (MainWindowCommands.cpp)
    void OnCommand(UINT id, UINT code, HWND control);
    void AfterCommand(UINT id, bool wasEnabled);  // back Home for a long job, else the page anew
    void StartInstall();
    void OnInstallDone(bool ok, bool canceled, bool restart, const std::wstring& error);
    void Uninstall();
    void OnUninstallDone(bool ok, bool everything, bool restart, std::size_t leftovers, const std::wstring& error);
    void StopWsa();
    void OnStopDone(Guest::VmStop result);
    void BeginWork();  // busy state, progress animation, taskbar
    void BluetoothStart();
    void BluetoothStop();
    void BluetoothAutostart();
    void ToggleElevation();
    void ToggleElevationSu();
    void SetHelloRemember(std::uint32_t minutes, UINT choice);
    void BluetoothLog();
    void UpdateBluetoothRunning();  // on the host's change notification (and on activation)
    void LogBlockedDevices();       // Windows blocks WSA's microphone or camera: once in the log
    void RegisterWithGoogle();      // Google Play registration through the background host
    void UpdateApp();               // WSA-Next Setup of the newer version (core/Update.h)
    void ToggleMagisk();            // Magisk mode (core/Magisk.h)
    void ToggleKernelSu();          // KernelSU-Next mode (core/KernelSu.h)
    void OnRootModeDone(bool kernelSu, bool ok, bool canceled, const std::wstring& error, const std::wstring& version);
    void ToggleShareFolders();      // WSA's "Share user folders" (install/Package.h)
    void ToggleDeveloperMode();     // WSA's "Developer mode" (adb)
    void SetVmMemory(std::uint64_t bytes);  // WSA's VM memory, 0: its default
    void SetRunningMode(Install::SubsystemResources mode, UINT said);  // WSA's "Subsystem resources"
    void ShareClipboard();  // the clipboard's text to an Android app (gui/ShareMenu.h)
    void ToggleGraphics(bool vulkanForApps);  // OpenGL ES 3.1 / Vulkan for Android apps (experimental)
    void SetGraphics(bool vulkanForApps, bool enable);
    void WarnVulkanDriver();  // WSA's Vulkan driver set to one WSA-Next did not set (#239)
    void PickApk();                 // File > Install Android app
    void ImportKeymap();            // Android > Keys and mouse in games > Import a key map
    void EditAppsFolder();          // Android > Start menu folder for Android apps (#53)
    void AddWindowsFolder();        // Android > Windows folders in Android > Add a folder
    void EditShortcutKey(bool screenshot);  // ... > Keys and mouse in games > Screenshot key, Mute key (D#216)
    void PickScreenshotFolder();            // ... > Screenshot folder
    void FillWindowsFolders();      // that submenu, filled as it opens: one item per folder
    void OpenApk(const std::wstring& file);  // "WSA-Next.exe open-apk <file>" as a process of its own
    void DroppedFiles(HDROP drop);  // files dropped on the window
    void BackupData();              // File > Back up Android data
    void RestoreData();             // File > Restore Android data
    void DiscardPreviousData();     // File > Delete the data replaced by the last restore
    void OnBackupDone(bool ok, bool canceled, bool restore, const std::filesystem::path& folder, const std::wstring& error);
    void MoveData(bool back);       // File > Move Android data to another drive / back to its usual place
    void OnDataMoved(bool ok, bool canceled, bool back, const std::filesystem::path& folder, const std::wstring& error, const std::wstring& leftover);
    void GrowDataDisk(std::uint64_t bytes);  // File > Size of the Android data disk
    void OnDataDiskGrown(bool ok, std::uint64_t bytes, const std::wstring& error);
    void CompactData();  // File > Android data > Free unused space
    void OnCompacted(bool ok, bool canceled, std::uint64_t before, std::uint64_t after, const std::wstring& error);
    void OnSetupDone(bool ok, bool canceled, const std::wstring& error);
    [[nodiscard]] bool ShowsGooglePlay() const;  // the "This PC" card has the Google Play row
    void SetSource(const std::wstring& key);
    void EditCustomSource();
    void ChangeFolder();
    void Launch();
    void RestoreRegistration();  // Windows refuses to start WSA (#246): registers it again, then Launch
    void OnRegistrationRestored(bool ok, const std::wstring& error);
    void WatchLaunch();       // WSA ran without a window: wait for Android to show one
    void EndLaunchWatch();
    void OnLaunchSilent();    // no window came: offer to restart Android
    void FollowAndroidWindows();  // from the start: the Launch button says Stop while Android shows a window
    void OnAndroidWindows();      // the first one appeared or the last one went
    void ShowLaunchButton();      // its text, icon and color for m_androidShown
    void ShowCommandLineHelp();
    void ShowAbout();
    void SetLanguage(UINT command);
    void ApplyLanguage();
    void SetTheme(ThemeMode mode);  // View > Theme
    void ApplyTheme();              // after the palette changed
    void ToggleApps();              // the apps panel in or out
    [[nodiscard]] AppsPanel::Hooks AppsHooks();
    [[nodiscard]] std::wstring LanguageName(const std::wstring& code) const;

    // Screen readers (MainWindowAccess.cpp)
    void AccessElements(std::vector<Access::Element>& out) override;
    int AccessFocus() override;
    void AccessAction(int id, Access::Action action, const std::wstring& value) override;
    void DescribeButtons();  // what the buttons say besides their text: a state, a note
    void ButtonStateChanged(UINT id) const;  // a toggle or expander changed (Bluetooth, Apps, Log)
    void Announce(Level level, const std::wstring& text) const;
    void AnnounceProgress(const Core::Progress& p);
    [[nodiscard]] double ProgressPercent() const;  // -1: no value

    HINSTANCE m_instance;
    HWND m_hwnd = nullptr;
    HWND m_focusBefore = nullptr;  // the child that had the keyboard when the window was left
    Fonts m_fonts;
    Tooltip m_tips{m_fonts};  // the whole text of what the cards show cut short
    MenuBar m_menu{m_fonts};
    HMENU m_sourceMenu = nullptr, m_logMenu = nullptr, m_appMenu = nullptr, m_foldersMenu = nullptr;
    std::vector<std::wstring> m_folderItems;  // the folders of m_foldersMenu, by CmdWindowsFolderFirst + index
    HMENU m_dataSizeMenu = nullptr;           // File > Size of the Android data disk
    mutable std::optional<Core::DataSize::Disk> m_dataDisk;  // read each time that submenu opens
    std::vector<Text::Language> m_languages;
    AccelHandle m_accel;
    IconHandle m_icon, m_smallIcon;
    LogView m_log{m_fonts};
    AppsPanel m_apps{m_fonts, AppsHooks()};
    // The page beside the pane and, on a menu page, its rows and where they stand.
    Page m_page = Page::Home;
    // A page switch in flight: when it began, the indicator's way between the rows, and the
    // content's rise and fade as they now stand (Layout places the child controls with them).
    bool m_pageAnim = false;
    ULONGLONG m_pageAnimStart = 0;
    D2D1_RECT_F m_pageAnimFrom{}, m_pageAnimTo{};
    float m_contentDy = 0, m_contentOpacity = 1;
    bool m_pageSwitching = false;  // ShowPage is opening / closing the apps panel itself
    bool m_pageFocus = false;      // the keyboard is on the page rows (the window itself has it)
    std::vector<PageRow> m_pageRows;
    Scroller m_pageScroll;
    int m_pageSelected = -1, m_pageHot = -1;  // rows: the keyboard's, the mouse's
    D2D1_RECT_F m_pageRect{};                 // the page's viewport, below its title
    std::unordered_map<UINT, ButtonLook> m_looks;
    ComPtr<ITaskbarList3> m_taskbar;
    UINT m_taskbarCreated = 0;
    Access::Window m_access;
    std::wstring m_spokenPhase;  // what screen readers were last told about the running job
    int m_spokenTenth = -1, m_spokenPercent = -1;

    // Layout (client pixels)
    D2D1_RECT_F m_pageTitleRect{}, m_releaseCard{}, m_systemCard{}, m_componentsCard{}, m_logCard{};
    D2D1_RECT_F m_titleRect{}, m_metaRect{}, m_rowSource{}, m_rowFolder{}, m_rowDownload{}, m_progressRect{}, m_statusRect{};
    float m_registerWidth = 0;  // the Google Play row's button, so its value text stops before it
    float m_labelWidth = 0;
    bool m_trackingMouse = false;

    // What is known
    std::optional<Core::SystemInfo> m_system;
    std::optional<Core::Manifest> m_manifest;
    std::wstring m_manifestError;
    std::filesystem::path m_folder;
    Core::InstalledState m_state;
    Core::Plan m_plan;
    bool m_refreshing = false;
    bool m_virtualizationTold = false;  // the BIOS/UEFI message was shown in this window
    bool m_vulkanDriverTold = false;    // the same for a Vulkan driver WSA-Next did not set

    // View state
    bool m_logVisible = false, m_closing = false;
    bool m_pageMouseDown = false;  // a press on a page row or its scroll bar (capture held)
    std::size_t m_unread = 0;
    Level m_statusLevel = Level::Info;
    std::wstring m_status;

    // Installation
    bool m_busy = false;
    Core::Progress m_progress;
    float m_shown = 0;  // animated bar position 0..1
    bool m_failed = false, m_finished = false;
    // Bluetooth for Android (src/bluetooth): adapter, background bridge, start with Windows
    std::uint64_t m_btAdapter = 0;
    bool m_btKnown = false, m_btRunning = false, m_btConnected = false, m_btAutostart = false;
    Core::Release::State m_release = Core::Release::State::Unknown;  // the host's check of the installed release
    GooglePlayStatus m_google;        // the Google Play row (support/HostEvents.h)
    bool m_googleWaiting = false;     // asked to register while Android had not handed over the ID yet
    bool m_deviceBlocked[2]{};        // microphone, camera: said in the log as blocked by Windows
    std::wstring m_appUpdate;         // a newer WSA-Next the source offers, "" = none
    // Magisk or KernelSU-Next mode changed: restart Android once Android confirms it (which one: the log line).
    enum class RootModeRestart { None, Magisk, KernelSu } m_rootModeRestart = RootModeRestart::None;
    bool m_relaunchAfterStop = false; // a setting Android reads at its start changed: open it again after the stop
    bool m_launchAfterStop = false;   // Android did not answer a Launch: Launch again after the stop
    HWINEVENTHOOK m_launchWatch = nullptr;  // EVENT_OBJECT_SHOW while a Launch is watched
    HWINEVENTHOOK m_androidWindowsHook = nullptr;  // Android's windows shown and gone (FollowAndroidWindows)
    bool m_androidShown = false;  // Android shows a window: the Launch button stops WSA (D#241)
    bool m_launchAccent = false;  // the release is up to date: Launch is the button to press
    KernelHandle m_hostChanged;  // kHostChangedEvent
    HANDLE m_hostWait = nullptr;  // its thread-pool wait
    KernelHandle m_setupClose;    // CloseEventName(this process): WSA-Next Setup asks the window to close
    HANDLE m_setupWait = nullptr; // its thread-pool wait

    bool m_removing = false;        // the running job is an uninstallation
    bool m_forgetSettings = false;  // "Remove everything" deleted the settings: do not write them again
    ULONGLONG m_animStart = 0;
    std::jthread m_worker;
};

}  // namespace WN::Ui
