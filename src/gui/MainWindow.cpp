// WSA-Next © 2026 Marek Wesołowski - wesmar
// Main window: creation, message loop and window procedure.
#include "gui/MainWindow.h"
#include "gui/MainWindowDetail.h"
#include "host/Host.h"
#include "gui/Dialogs.h"
#include "support/Config.h"
#include "support/HostEvents.h"
#include "support/Settings.h"
#include "support/Text.h"
#include <windowsx.h>
#include <shellapi.h>
#include <algorithm>
#include <cmath>

namespace WN::Ui {
using namespace MainWindowDetail;

MainWindow::MainWindow(HINSTANCE instance) : m_instance(instance) {}

MainWindow::~MainWindow() {
    m_worker.request_stop();
    // jthread joins here; the window is gone, so anything the worker still posts is freed by PostOwned.
}

Result<bool> MainWindow::Create(int showCommand) {
    // One window per session: a second start brings the open one forward (also when it was hidden
    // or minimized) and ends quietly. It used to report "could not be created", which looked like
    // a Direct2D failure. Starts at the same moment (a double click on the tray icon) take turns, so
    // the later one finds the first one's window instead of opening its own (discussion #240); the
    // turn ends when Create returns, and Windows ends it for a process that died in between.
    struct Turn {
        KernelHandle mutex{CreateMutexW(nullptr, FALSE, L"Local\\WSA-Next.MainWindow")};
        bool held = false;
        Turn() {
            const DWORD wait = mutex ? WaitForSingleObject(mutex.get(), INFINITE) : WAIT_FAILED;
            held = wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED;
        }
        ~Turn() {
            if (held) ReleaseMutex(mutex.get());
        }
        Turn(const Turn&) = delete;
        Turn& operator=(const Turn&) = delete;
    } const turn;
    if (HWND existing = FindWindowW(kClassName, nullptr)) {
        if (IsIconic(existing)) ShowWindow(existing, SW_RESTORE);
        else if (!IsWindowVisible(existing)) ShowWindow(existing, SW_SHOW);
        SetForegroundWindow(existing);
        return false;
    }
    WNDCLASSEXW wc{sizeof wc};
    wc.lpfnWndProc = Proc;
    wc.hInstance = m_instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));  // transparent on Mica
    wc.lpszClassName = kClassName;
    // Each size drawn from the best image in icon.ico, not a scaled 32 px one.
    LoadIconWithScaleDown(m_instance, MAKEINTRESOURCEW(IDI_APP), GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), m_icon.put());
    LoadIconWithScaleDown(m_instance, MAKEINTRESOURCEW(IDI_APP), GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
                          m_smallIcon.put());
    wc.hIcon = m_icon ? m_icon.get() : LoadIconW(nullptr, IDI_APPLICATION);
    wc.hIconSm = m_smallIcon.get();
    if (!RegisterClassExW(&wc)) return Fail(ErrorText(L"RegisterClassExW", GetLastError()));
    if (!Graphics::Get().Ready()) return Fail(Graphics::Get().Failure());

    m_taskbarCreated = RegisterWindowMessageW(L"TaskbarButtonCreated");
    m_hwnd = CreateWindowExW(0, kClassName, Config::kAppTitle, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, 960,
                             720, nullptr, nullptr, m_instance, this);  // RestorePlacement sets the real size
    if (!m_hwnd) return Fail(ErrorText(L"CreateWindowExW", GetLastError()));
    RestorePlacement(showCommand);
    Log(Level::Info, Text::Format(IDS_LOG_STARTED, Config::kAppTitle, Config::kAppVersion));
    if (!IsElevated()) Log(Level::Info, Text::Get(IDS_LOG_STANDARD_USER));  // a standard user's window (main.cpp)
    Refresh();  // Windows and the release are read after the window is visible
    return true;
}

int MainWindow::Run() {
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        // Alt+letter goes to that navigation row's page (no native menu to do it).
        if (msg.message == WM_SYSCHAR && GetAncestor(msg.hwnd, GA_ROOT) == m_hwnd) {
            if (const int menu = m_menu.MenuByMnemonic(static_cast<wchar_t>(msg.wParam)); menu >= 0) {
                ShowPage(MenuPage(menu), true);
                continue;
            }
        }
        // The page rows' keyboard, before the dialog manager turns arrows and Enter into
        // control navigation: it is the window itself that has the focus there.
        if (msg.message == WM_KEYDOWN && GetFocus() == m_hwnd && PageMenu(m_page) >= 0) {
            switch (msg.wParam) {
            case VK_UP: case VK_DOWN: case VK_HOME: case VK_END: case VK_PRIOR: case VK_NEXT:
            case VK_RETURN: case VK_SPACE:
                SendMessageW(m_hwnd, WM_KEYDOWN, msg.wParam, msg.lParam);
                continue;
            default: break;
            }
        }
        if (m_accel && TranslateAcceleratorW(m_hwnd, m_accel.get(), &msg)) continue;
        if (IsDialogMessageW(m_hwnd, &msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return static_cast<int>(msg.wParam);
}

LRESULT CALLBACK MainWindow::Proc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    MainWindow* self = nullptr;
    if (message == WM_NCCREATE) {
        self = static_cast<MainWindow*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        self->m_hwnd = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (message == WM_NCDESTROY) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
    return self ? self->Handle(message, wParam, lParam) : DefWindowProcW(hwnd, message, wParam, lParam);
}

void MainWindow::OnCreate() {
    ApplyBackdrop(m_hwnd);
    m_fonts.Create(GetDpiForWindow(m_hwnd));
    BuildMenus();
    BuildAccelerators();

    // Creation order is the Tab order (kButtons): the pane's button rows, then the cards'.
    for (const ButtonSpec& b : kButtons) {
        CreateButton(m_hwnd, static_cast<int>(b.id), b.text ? Text::Get(b.text).c_str() : L"");
        m_looks[b.id] = b.look;
    }
    DescribeButtons();
    m_access.Attach(m_hwnd, *this);  // screen readers (MainWindowAccess.cpp)
    m_log.Create(m_hwnd, kIdLog);
    m_apps.Create(m_hwnd, kIdApps);
    m_logVisible = Settings::ReadDword(L"LogVisible", 0) != 0;
    m_looks[CmdExpand].expanded = m_logVisible;
    ShowWindow(m_log.hwnd(), m_logVisible ? SW_SHOW : SW_HIDE);

    const std::wstring folder = Settings::Read(L"InstallFolder");
    m_folder = folder.empty() ? Core::DefaultFolder() : std::filesystem::path(folder);
    m_state = Core::ReadState(m_folder);
    SetWindowTextW(GetDlgItem(m_hwnd, CmdSourceMenu), SourceSummary().c_str());
    SetStatus(Level::Info, Text::Get(IDS_STATUS_READING));
    UpdateControls();
    // The background host runs in its own process: it signals its changes (support/HostEvents.h).
    m_hostChanged.reset(CreateEventW(nullptr, FALSE, FALSE, kHostChangedEvent));
    if (m_hostChanged)
        RegisterWaitForSingleObject(
            &m_hostWait, m_hostChanged.get(),
            [](void* hwnd, BOOLEAN) { PostMessageW(static_cast<HWND>(hwnd), WM_APP_HOST_CHANGED, 0, 0); }, m_hwnd, INFINITE,
            WT_EXECUTEDEFAULT);
    // WSA-Next Setup is about to replace or remove WSA-Next.exe: the window closes, so that Windows
    // Installer finds the file free (otherwise it renames it and asks for a restart).
    m_setupClose.reset(CreateEventW(nullptr, TRUE, FALSE, (L"Local\\" + CloseEventName(GetCurrentProcessId())).c_str()));
    if (m_setupClose)
        RegisterWaitForSingleObject(
            &m_setupWait, m_setupClose.get(),
            [](void* hwnd, BOOLEAN) { PostMessageW(static_cast<HWND>(hwnd), WM_APP_SETUP_CLOSE, 0, 0); }, m_hwnd, INFINITE,
            WT_EXECUTEONLYONCE);
    UpdateBluetoothRunning();
    FollowAndroidWindows();
    // Windows Hello (and Bluetooth when it is on) for Android: the background host keeps serving
    // them after this window closes.
    if (auto r = Host::Start(); !r) Log(Level::Warning, r.error());

    // Android apps dropped on the window install as on a double click. This window runs elevated
    // and Explorer does not: Windows drops nothing across that line unless the window lets the
    // drop's messages through.
    DragAcceptFiles(m_hwnd, TRUE);
    for (const UINT message : {static_cast<UINT>(WM_DROPFILES), static_cast<UINT>(WM_COPYDATA), 0x0049u /* WM_COPYGLOBALDATA */})
        ChangeWindowMessageFilterEx(m_hwnd, message, MSGFLT_ALLOW, nullptr);
}

LRESULT MainWindow::Handle(UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == m_taskbarCreated && m_taskbarCreated) {
        if (!m_taskbar) CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(m_taskbar.GetAddressOf()));
        if (m_taskbar && FAILED(m_taskbar->HrInit())) m_taskbar.Reset();
        return 0;
    }
    // The keyboard goes back where it was when the window was left (a dialog, another program),
    // before screen readers are told that the window itself has it.
    if (message == WM_SETFOCUS && !m_pageFocus && m_focusBefore && IsChild(m_hwnd, m_focusBefore) &&
        IsWindowVisible(m_focusBefore) && IsWindowEnabled(m_focusBefore)) {
        SetFocus(m_focusBefore);
        return 0;
    }
    m_tips.Handle(m_hwnd, message, wParam, lParam);  // only watches
    if (LRESULT result = 0; m_access.Handle(message, wParam, lParam, result)) return result;
    switch (message) {
    case WM_CREATE:
        OnCreate();
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_DROPFILES:
        DroppedFiles(reinterpret_cast<HDROP>(wParam));
        return 0;
    case WM_PAINT:
        Paint();
        return 0;
    case WM_SIZE:
        if (wParam != SIZE_MINIMIZED) {
            EndPageAnimation();  // a resize lands the switch at once, at the new size
            Layout();
        }
        return 0;
    case WM_GETMINMAXINFO: {
        auto* info = reinterpret_cast<MINMAXINFO*>(lParam);
        // Wide enough for the navigation pane and the page beside it (the Apps page included:
        // the panel fills the page, the window does not grow for it).
        const float line = m_fonts.F(kNavW + kContentMinW);
        // Tall enough for every card's rows, and for the log too while it is open.
        const float height = ContentHeight(false) + (m_logVisible ? kLogMinH + 4 : 0);
        RECT r{0, 0, static_cast<LONG>(std::ceil(line)), static_cast<LONG>(std::ceil(m_fonts.F(height)))};
        AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, m_fonts.dpi());
        info->ptMinTrackSize = {r.right - r.left, r.bottom - r.top};
        return 0;
    }
    case WM_DPICHANGED: {
        EndPageAnimation();
        m_fonts.Create(HIWORD(wParam));
        m_menu.Remeasure();
        m_log.Relayout();
        m_apps.Relayout();
        const RECT* r = reinterpret_cast<const RECT*>(lParam);
        SetWindowPos(m_hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        Layout();
        RedrawWindow(m_hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
        return 0;
    }
    case WM_DISPLAYCHANGE:
        // Posted: Windows moves the windows off an unplugged screen around this message.
        PostMessageW(m_hwnd, WM_APP_SCREENS_CHANGED, 0, 0);
        return DefWindowProcW(m_hwnd, message, wParam, lParam);
    case WM_APP_SCREENS_CHANGED:
        KeepOnScreen();
        return 0;
    case WM_SETTINGCHANGE:
    case WM_THEMECHANGED:
    case WM_DWMCOMPOSITIONCHANGED:
        if (message == WM_SETTINGCHANGE && wParam == SPI_SETWORKAREA) PostMessageW(m_hwnd, WM_APP_SCREENS_CHANGED, 0, 0);  // the taskbar
        // Windows' light / dark app mode ("ImmersiveColorSet") or high contrast: with "Follow
        // Windows" the palette changes with it, everything else repaints on the same one.
        if (RefreshTheme()) {
            ApplyTheme();
        } else {
            ApplyBackdrop(m_hwnd);
            RedrawWindow(m_hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
        }
        return 0;
    case WM_MOUSEMOVE: {
        if (!m_trackingMouse) {
            TRACKMOUSEEVENT tme{sizeof tme, TME_LEAVE, m_hwnd, 0};
            m_trackingMouse = TrackMouseEvent(&tme) != FALSE;
        }
        const POINT at{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        bool repaint = m_menu.SetHot(m_menu.HitTest(at));
        if (PageMenu(m_page) >= 0) {
            const RECT area{static_cast<LONG>(m_pageRect.left), static_cast<LONG>(m_pageRect.top),
                            static_cast<LONG>(m_pageRect.right), static_cast<LONG>(m_pageRect.bottom)};
            if (m_pageScroll.dragging) repaint = m_pageScroll.MouseMove(at, area, m_fonts) || repaint;
            else repaint = m_pageScroll.MouseMove(at, area, m_fonts) || repaint;  // the thumb's hover
            const int hot = PageRowAt(at);
            if (hot != m_pageHot) {
                m_pageHot = hot;
                repaint = true;
            }
        }
        if (repaint) InvalidateRect(m_hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_MOUSELEAVE:
        m_trackingMouse = false;
        if (m_menu.SetHot(-1) || m_pageHot != -1) {
            m_pageHot = -1;
            InvalidateRect(m_hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_LBUTTONDOWN: {
        const POINT at{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        const int row = m_menu.HitTest(at);
        if (row >= 0 && m_menu.RowKindOf(static_cast<std::size_t>(row)) == MenuBar::RowKind::Menu)
            ShowPage(MenuPage(m_menu.RowMenu(static_cast<std::size_t>(row))), true);
        else if (row >= 0 && m_menu.RowKindOf(static_cast<std::size_t>(row)) == MenuBar::RowKind::Home)
            ShowPage(Page::Home, true);
        else if (PageMenu(m_page) >= 0) {
            const RECT area{static_cast<LONG>(m_pageRect.left), static_cast<LONG>(m_pageRect.top),
                            static_cast<LONG>(m_pageRect.right), static_cast<LONG>(m_pageRect.bottom)};
            if (m_pageScroll.MouseDown(at, area, m_fonts)) {
                m_pageMouseDown = true;
                SetCapture(m_hwnd);
                InvalidateRect(m_hwnd, nullptr, FALSE);
            } else if (const int pageRow = PageRowAt(at); pageRow >= 0) {
                m_pageFocus = true;
                SetFocus(m_hwnd);
                ActivatePageRow(pageRow);
            }
        }
        return 0;
    }
    case WM_LBUTTONUP:
        if (m_pageMouseDown) {
            m_pageMouseDown = false;
            m_pageScroll.dragging = false;
            ReleaseCapture();
            InvalidateRect(m_hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_MOUSEWHEEL: {
        if (PageMenu(m_page) < 0) break;
        POINT at{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};  // screen coordinates here
        ScreenToClient(m_hwnd, &at);
        const float x = static_cast<float>(at.x), y = static_cast<float>(at.y);
        if (x >= m_pageRect.left && x < m_pageRect.right && y >= m_pageRect.top && y < m_pageRect.bottom &&
            m_pageScroll.Wheel(GET_WHEEL_DELTA_WPARAM(wParam), WheelStep(m_fonts, m_fonts.F(52))))
            InvalidateRect(m_hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_KILLFOCUS:
        // The keyboard went to a control of the window (Tab): the page rows no longer have it.
        if (wParam && IsChild(m_hwnd, reinterpret_cast<HWND>(wParam))) m_pageFocus = false;
        break;
    case WM_KEYDOWN:
        if (PageMenu(m_page) >= 0 && m_pageFocus) {
            switch (wParam) {
            case VK_UP: MovePageSelection(-1, false); return 0;
            case VK_DOWN: MovePageSelection(1, false); return 0;
            case VK_PRIOR: MovePageSelection(-1, true); return 0;
            case VK_NEXT: MovePageSelection(1, true); return 0;
            case VK_HOME: MovePageSelection(-100000, false); return 0;
            case VK_END: MovePageSelection(100000, false); return 0;
            case VK_RETURN: case VK_SPACE: ActivatePageRow(m_pageSelected); return 0;
            default: break;
            }
        }
        break;
    case WM_SYSCOMMAND:
        if ((wParam & 0xFFF0) == SC_KEYMENU && lParam == 0) {  // Alt alone or F10: the File page
            ShowPage(Page::File, true);
            return 0;
        }
        if ((wParam & 0xFFF0) == SC_KEYMENU && lParam != L' ') {
            if (const int menu = m_menu.MenuByMnemonic(static_cast<wchar_t>(lParam)); menu >= 0) {
                ShowPage(MenuPage(menu), true);
                return 0;
            }
        }
        break;
    case WM_INITMENUPOPUP:  // every popup (pane menus, source combo, context menus) is updated as it opens
        if (reinterpret_cast<HMENU>(wParam) == m_foldersMenu) FillWindowsFolders();
        ApplyMenuState(reinterpret_cast<HMENU>(wParam));
        return 0;
    case WM_MEASUREITEM: {
        auto& mis = *reinterpret_cast<MEASUREITEMSTRUCT*>(lParam);
        if (mis.CtlType == ODT_MENU) m_menu.Measure(mis);
        return TRUE;
    }
    case WM_DRAWITEM: {
        const auto& dis = *reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
        if (dis.CtlType == ODT_MENU) {
            m_menu.Draw(dis);
        } else if (auto it = m_looks.find(dis.CtlID); it != m_looks.end()) {
            // "Apps" is the pane's selected row while its page is showing (while a switch
            // animates, the travelling indicator stands for the selection instead).
            if (dis.CtlID == CmdApps && !m_pageAnim) it->second.selected = m_page == Page::Apps;
            DrawButton(dis, m_fonts, it->second);
        }
        return TRUE;
    }
    case WM_CONTEXTMENU: {
        HWND target = reinterpret_cast<HWND>(wParam);
        POINT p{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        if (p.x == -1 && p.y == -1) {  // keyboard: below the focused control
            RECT r{};
            GetWindowRect(target, &r);
            p = {r.left + m_fonts.S(24), r.top + m_fonts.S(24)};
        }
        ShowContextMenu(target, p);
        return 0;
    }
    case WM_COMMAND:
        OnCommand(LOWORD(wParam), HIWORD(wParam), reinterpret_cast<HWND>(lParam));
        return 0;
    case WM_APP_HOST_CHANGED:
        UpdateBluetoothRunning();
        return 0;
    case WM_ACTIVATE:
        // Besides the host's notifications: a host that ended without telling (killed) is seen here.
        // The apps panel reads the apps again: one may have been installed meanwhile (the install
        // dialog is a process of its own) or Android started.
        if (LOWORD(wParam) != WA_INACTIVE) {
            UpdateBluetoothRunning();
            if (m_page == Page::Apps) m_apps.Reload();
            else if (PageMenu(m_page) >= 0) RebuildPage();  // a setting may have changed outside
        } else if (HWND focus = GetFocus(); focus && IsChild(m_hwnd, focus)) {
            m_pageFocus = false;  // the keyboard was on a control, not on the page rows
            m_focusBefore = focus;  // WM_SETFOCUS returns it there
        }
        return DefWindowProcW(m_hwnd, message, wParam, lParam);
    case WM_APP_ANDROID_SHOWN:
        EndLaunchWatch();  // Android answered the Launch
        return 0;
    case WM_APP_ANDROID_WINDOWS:
        OnAndroidWindows();
        return 0;
    case WM_TIMER:
        if (wParam == kLaunchTimer) {
            OnLaunchSilent();
            return 0;
        }
        if (wParam == kAnimationTimer) {
            const float target = m_progress.permille >= 0 ? static_cast<float>(m_progress.permille) / 1000.0f : m_shown;
            m_shown += (target - m_shown) * 0.18f;
            if (std::abs(target - m_shown) < 0.001f) m_shown = target;
            const bool indeterminate = (m_busy || m_refreshing) && m_progress.permille < 0;
            const bool pageAnim = TickPageAnimation();  // a page switch rides the same timer
            if (!indeterminate && m_shown == target && !pageAnim) KillTimer(m_hwnd, kAnimationTimer);
            const RECT r{static_cast<LONG>(m_progressRect.left) - 1, static_cast<LONG>(m_progressRect.top) - 1,
                         static_cast<LONG>(m_progressRect.right) + 1, static_cast<LONG>(m_progressRect.bottom) + 1};
            InvalidateRect(m_hwnd, &r, FALSE);
        }
        return 0;
    case WM_APP_REFRESHED: {
        auto msg = TakeOwned<RefreshMessage>(lParam);
        if (m_worker.joinable() && !m_busy) m_worker.join();
        m_btAdapter = msg->btAdapter;
        m_btAutostart = msg->btAutostart;
        m_btKnown = true;
        OnRefreshed(std::move(msg->system), std::move(msg->manifest), std::move(msg->manifestError));
        return 0;
    }
    case WM_APP_LOG: {
        auto msg = TakeOwned<LogMessage>(lParam);
        if (msg->level == Level::Warning || msg->level == Level::Error) SetStatus(msg->level, msg->text);
        Log(msg->level, std::move(msg->text));
        return 0;
    }
    case WM_APP_PROGRESS: {
        auto p = TakeOwned<Core::Progress>(lParam);
        m_progress = *p;
        if (p->permille < 0) SetTaskbar(TBPF_INDETERMINATE);
        else SetTaskbar(TBPF_NORMAL, p->permille);
        SetStatus(Level::Info, ProgressText(*p), false);  // too often to read out: AnnounceProgress
        AnnounceProgress(*p);
        StartAnimation();
        return 0;
    }
    case WM_APP_DONE: {
        auto done = TakeOwned<DoneMessage>(lParam);
        if (m_worker.joinable()) m_worker.join();  // the worker has finished its job by now
        if (done->stop) OnStopDone(*done->stop);
        else if (done->registration) OnRegistrationRestored(done->ok, done->error);
        else if (done->setup) OnSetupDone(done->ok, done->canceled, done->error);
        else if (done->backup || done->restore) OnBackupDone(done->ok, done->canceled, done->restore, done->backupFolder, done->error);
        else if (done->dataMove) OnDataMoved(done->ok, done->canceled, done->dataBack, done->backupFolder, done->error, done->leftover);
        else if (done->dataSize) OnDataDiskGrown(done->ok, done->dataSize, done->error);
        else if (done->compact) OnCompacted(done->ok, done->canceled, done->compactBefore, done->compactAfter, done->error);
        else if (done->magisk || done->kernelSu) OnRootModeDone(done->kernelSu, done->ok, done->canceled, done->error, done->magiskVersion);
        else if (done->refreshGooglePlay) {
            // Google's answer at the check-in: let in until a time (a short one without a registration),
            // not let in (#148), or none from an older release.
            const bool refused = done->ok && done->googleAllowed.has_value() && !*done->googleAllowed;
            const bool allowed = done->ok && done->googleAllowed.value_or(false) && done->googleUntil != 0;
            const bool soon = allowed && GooglePlayEndsSoon({GooglePlayState::Allowed, done->googleUntil});
            m_busy = false;
            m_failed = !done->ok && !done->canceled;
            m_finished = done->ok && !refused && !soon;
            StartAnimation();
            SetTaskbar(m_failed ? TBPF_ERROR : TBPF_NOPROGRESS, 1000);
            const Level level = refused || soon ? Level::Warning : done->ok ? Level::Success : done->canceled ? Level::Warning : Level::Error;
            const std::wstring text = refused    ? Text::Get(IDS_STATUS_GOOGLE_REFUSED)
                                    : allowed    ? Text::Format(soon ? IDS_STATUS_GOOGLE_SHORT : IDS_STATUS_GOOGLE_ALLOWED, LocalTimeText(done->googleUntil, true))
                                    : done->ok   ? Text::Get(IDS_STATUS_GOOGLE_PLAY_REFRESHED)
                                    : done->canceled ? Text::Get(IDS_CANCELED)
                                                 : done->error;
            Log(level, text);
            SetStatus(level, text);
            UpdateControls();
            UpdateBluetoothRunning();  // the Google Play row shows Google's answer
            if (refused && Confirm(m_hwnd, Text::Get(IDS_SYS_GOOGLE), Text::Get(IDS_GOOGLE_REFUSED_TEXT), Text::Get(IDS_BTN_REGISTER)))
                RegisterWithGoogle();
        }
        else if (done->removal) OnUninstallDone(done->ok, done->everything, done->restart, done->leftovers, done->error);
        else OnInstallDone(done->ok, done->canceled, done->restart, done->error);
        return 0;
    }
    case WM_APP_CONFIRM: {
        if (m_closing) return 0;
        const auto& question = *reinterpret_cast<const std::wstring*>(lParam);
        const bool yes = Confirm(m_hwnd, Text::Get(IDS_CONFIRM_HEADING), question, Text::Get(IDS_CONTINUE));
        return yes ? 1 : 0;
    }
    case WM_CLOSE:
        if (m_removing) return 0;  // a removal takes seconds and cannot stop half-way
        if (m_busy && !Confirm(m_hwnd, Text::Get(IDS_CLOSE_HEADING), Text::Get(IDS_CLOSE_MESSAGE), Text::Get(IDS_CLOSE_OK))) return 0;
        m_closing = true;
        m_worker.request_stop();
        if (!m_forgetSettings) SavePlacement();  // after "Remove everything" nothing is written again
        DestroyWindow(m_hwnd);
        return 0;
    case WM_APP_SETUP_CLOSE:
        // As WM_CLOSE, without the question about a running job: Setup replaces the program under
        // it either way. The job is asked to stop; Setup ends the process if it does not in time.
        if (m_closing) return 0;
        m_closing = true;
        m_worker.request_stop();
        if (!m_forgetSettings) SavePlacement();
        DestroyWindow(m_hwnd);
        return 0;
    case WM_DESTROY:
        KillTimer(m_hwnd, kAnimationTimer);
        EndLaunchWatch();
        if (m_androidWindowsHook) UnhookWinEvent(std::exchange(m_androidWindowsHook, nullptr));
        m_access.Detach();
        for (HANDLE* wait : {&m_hostWait, &m_setupWait}) {
            if (!*wait) continue;
            UnregisterWaitEx(*wait, INVALID_HANDLE_VALUE);  // waits for a callback in flight
            *wait = nullptr;
        }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(m_hwnd, message, wParam, lParam);
}

}  // namespace WN::Ui
