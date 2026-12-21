// WSA-Next © 2026 Marek Wesołowski - wesmar
#include "gui/Menus.h"
#include "gui/Widgets.h"
#include <CommCtrl.h>
#include <dwmapi.h>
#include <algorithm>
#include <cwctype>

namespace WN::Ui {
namespace {
MenuBar* g_tracking = nullptr;  // the bar whose menu loop is running (one per thread at most)

// Windows draws a popup menu's frame (window class #32768) in the classic 3D style whatever the
// menu's background: dark on the dark theme it vanished, on the light one it is a heavy double
// line. The frame is painted from the palette instead, with Windows 11's rounded corners and its
// one-pixel border (DWM).
void PaintMenuFrame(HWND hwnd, HDC dc) {
    RECT window{}, client{};
    GetWindowRect(hwnd, &window);
    GetClientRect(hwnd, &client);
    MapWindowPoints(hwnd, nullptr, reinterpret_cast<POINT*>(&client), 2);
    OffsetRect(&client, -window.left, -window.top);
    OffsetRect(&window, -window.left, -window.top);
    const int saved = SaveDC(dc);
    ExcludeClipRect(dc, client.left, client.top, client.right, client.bottom);
    const Gdi<HBRUSH> fill(CreateSolidBrush(ToColorRef(Color::Flyout)));
    const Gdi<HBRUSH> stroke(CreateSolidBrush(ToColorRef(Color::FlyoutStroke)));
    FillRect(dc, &window, fill.get());
    FrameRect(dc, &window, stroke.get());
    RestoreDC(dc, saved);
}

// Between the columns of a long menu (MFT_MENUBREAK) and under a shorter column no item paints,
// and Windows leaves that space black: it is filled from the palette, around the items. `origin`:
// the client area's top left in `dc` (under WM_PRINT, the window's DC).
void PaintMenuGaps(HWND hwnd, HDC dc, POINT origin) {
    HMENU menu = reinterpret_cast<HMENU>(SendMessageW(hwnd, MN_GETHMENU, 0, 0));
    const int count = menu ? GetMenuItemCount(menu) : 0;
    if (count <= 0) return;
    const int saved = SaveDC(dc);
    bool known = true;
    for (int i = 0; i < count && known; ++i) {
        RECT item{};
        known = GetMenuItemRect(nullptr, menu, static_cast<UINT>(i), &item) != FALSE;
        MapWindowPoints(nullptr, hwnd, reinterpret_cast<POINT*>(&item), 2);
        ExcludeClipRect(dc, item.left + origin.x, item.top + origin.y, item.right + origin.x, item.bottom + origin.y);
    }
    if (known) {  // without every item's place, nothing: the fill would cover items
        RECT client{};
        GetClientRect(hwnd, &client);
        OffsetRect(&client, origin.x, origin.y);
        const Gdi<HBRUSH> fill(CreateSolidBrush(ToColorRef(Color::Flyout)));
        FillRect(dc, &client, fill.get());
    }
    RestoreDC(dc, saved);
}

LRESULT CALLBACK MenuFrameProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR) {
    switch (message) {
    case WM_PAINT: {
        const LRESULT result = DefSubclassProc(hwnd, message, wParam, lParam);
        if (HDC dc = GetDC(hwnd)) {
            PaintMenuGaps(hwnd, dc, {0, 0});
            ReleaseDC(hwnd, dc);
        }
        return result;
    }
    case WM_NCPAINT:
        if (HDC dc = GetWindowDC(hwnd)) {
            PaintMenuFrame(hwnd, dc);
            ReleaseDC(hwnd, dc);
        }
        return 0;
    case WM_PRINT: {  // the menu's fade-in animation paints through WM_PRINT
        const LRESULT result = DefSubclassProc(hwnd, message, wParam, lParam);
        if (lParam & PRF_NONCLIENT) PaintMenuFrame(hwnd, reinterpret_cast<HDC>(wParam));
        if (lParam & PRF_CLIENT) {
            RECT window{};
            GetWindowRect(hwnd, &window);
            POINT origin{0, 0};
            ClientToScreen(hwnd, &origin);
            PaintMenuGaps(hwnd, reinterpret_cast<HDC>(wParam), {origin.x - window.left, origin.y - window.top});
        }
        return result;
    }
    case WM_NCDESTROY:
        RemoveWindowSubclass(hwnd, MenuFrameProc, id);
        break;
    }
    return DefSubclassProc(hwnd, message, wParam, lParam);
}

// While a menu loop runs: each popup menu window this thread creates gets the frame above.
LRESULT CALLBACK WatchMenus(int code, WPARAM wParam, LPARAM lParam) {
    if (code == HC_ACTION) {
        const auto& call = *reinterpret_cast<const CWPSTRUCT*>(lParam);
        wchar_t cls[16]{};
        if (call.message == WM_CREATE && GetClassNameW(call.hwnd, cls, static_cast<int>(std::size(cls))) && wcscmp(cls, L"#32768") == 0) {
            SetWindowSubclass(call.hwnd, MenuFrameProc, 1, 0);
            const DWM_WINDOW_CORNER_PREFERENCE corner = DWMWCP_ROUND;  // Fluent flyout radius (8)
            DwmSetWindowAttribute(call.hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof corner);
            const COLORREF border = ToColorRef(Color::FlyoutStroke);
            DwmSetWindowAttribute(call.hwnd, DWMWA_BORDER_COLOR, &border, sizeof border);
        }
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}
}  // namespace

MenuBar::MenuBar(const Fonts& fonts) : m_fonts(fonts), m_background(CreateSolidBrush(ToColorRef(Color::Flyout))) {}

MenuBar::~MenuBar() = default;

void MenuBar::Prepare(HMENU menu) {
    MENUINFO info{sizeof info};
    info.fMask = MIM_BACKGROUND | MIM_STYLE;
    info.hbrBack = m_background.get();
    info.dwStyle = MNS_CHECKORBMP;
    SetMenuInfo(menu, &info);
}

void MenuBar::SetIdentity(std::wstring title, std::wstring subtitle) {
    m_identityTitle = std::move(title);
    m_identitySubtitle = std::move(subtitle);
}

void MenuBar::AddHome(std::wstring label) {
    m_rows.push_back({RowKind::Home, std::move(label), Icon::Home, NavColor::Home});
}

void MenuBar::AddSection(std::wstring label) {
    m_rows.push_back({RowKind::Section, std::move(label)});
}

HMENU MenuBar::AddMenu(std::wstring label, wchar_t icon, NavIconColor color) {
    wchar_t mnemonic = 0;
    if (const std::size_t amp = label.find(L'&'); amp != std::wstring::npos && amp + 1 < label.size()) {
        mnemonic = static_cast<wchar_t>(std::towlower(label[amp + 1]));
        label.erase(amp, 1);
    }
    MenuHandle menu(CreatePopupMenu());
    HMENU handle = menu.get();
    Prepare(handle);
    const int index = static_cast<int>(m_tops.size());
    m_rows.push_back({RowKind::Menu, label, icon, color, index});
    m_tops.push_back({std::move(label), mnemonic, std::move(menu)});
    return handle;
}

void MenuBar::AddButtonRow(UINT command) {
    Row row{RowKind::Button, {}};
    row.command = command;
    m_rows.push_back(std::move(row));
}

void MenuBar::Reset() {
    m_tops.clear();  // menus first: their items point into m_data
    m_rows.clear();
    m_popups.clear();
    m_data.clear();
    m_identityTitle.clear();
    m_identitySubtitle.clear();
    m_hot = m_open = -1;
    m_background.reset(CreateSolidBrush(ToColorRef(Color::Flyout)));  // the theme may have changed
}

HMENU MenuBar::CreatePopup() {
    MenuHandle menu(CreatePopupMenu());
    HMENU handle = menu.get();
    Prepare(handle);
    m_popups.push_back(std::move(menu));
    return handle;
}

void MenuBar::AddItem(HMENU menu, UINT id, std::wstring text, std::wstring shortcut, bool radio, bool column) {
    auto data = std::make_unique<Data>(Data{std::move(text), std::move(shortcut), false, radio});
    MENUITEMINFOW item{sizeof item};
    item.fMask = MIIM_FTYPE | MIIM_ID | MIIM_DATA | MIIM_STRING;
    item.fType = MFT_OWNERDRAW | (radio ? MFT_RADIOCHECK : 0) | (column ? MFT_MENUBREAK : 0);
    item.wID = id;
    item.dwItemData = reinterpret_cast<ULONG_PTR>(data.get());
    item.dwTypeData = data->text.data();  // kept for accessibility tools
    InsertMenuItemW(menu, GetMenuItemCount(menu), TRUE, &item);
    m_data.push_back(std::move(data));
}

HMENU MenuBar::AddSubmenu(HMENU menu, std::wstring text) {
    HMENU child = CreatePopup();
    auto data = std::make_unique<Data>(Data{std::move(text), {}, false, false, true});
    MENUITEMINFOW item{sizeof item};
    item.fMask = MIIM_FTYPE | MIIM_SUBMENU | MIIM_DATA | MIIM_STRING;
    item.fType = MFT_OWNERDRAW;
    item.hSubMenu = child;
    item.dwItemData = reinterpret_cast<ULONG_PTR>(data.get());
    item.dwTypeData = data->text.data();
    InsertMenuItemW(menu, GetMenuItemCount(menu), TRUE, &item);
    m_data.push_back(std::move(data));
    return child;
}

void MenuBar::OnMenuSelect(WPARAM wParam, LPARAM lParam) {
    m_activePopup = reinterpret_cast<HMENU>(lParam);
    m_selectionIsSubmenu = HIWORD(wParam) != 0xFFFF && (HIWORD(wParam) & MF_POPUP);
}

void MenuBar::Clear(HMENU menu) {
    for (int i = GetMenuItemCount(menu) - 1; i >= 0; --i) {
        MENUITEMINFOW item{sizeof item};
        item.fMask = MIIM_DATA;
        const Data* data = GetMenuItemInfoW(menu, i, TRUE, &item) ? reinterpret_cast<const Data*>(item.dwItemData) : nullptr;
        RemoveMenu(menu, i, MF_BYPOSITION);
        std::erase_if(m_data, [data](const std::unique_ptr<Data>& d) { return d.get() == data; });
    }
}

void MenuBar::AddSeparator(HMENU menu, bool blank, bool column) {
    auto data = std::make_unique<Data>(Data{{}, {}, true, false, false, blank});
    MENUITEMINFOW item{sizeof item};
    item.fMask = MIIM_FTYPE | MIIM_DATA;
    item.fType = MFT_OWNERDRAW | MFT_SEPARATOR | (column ? MFT_MENUBREAK : 0);
    item.dwItemData = reinterpret_cast<ULONG_PTR>(data.get());
    InsertMenuItemW(menu, GetMenuItemCount(menu), TRUE, &item);
    m_data.push_back(std::move(data));
}

void MenuBar::Remeasure() {
    auto touch = [](HMENU menu) {
        for (int i = 0; i < GetMenuItemCount(menu); ++i) {
            MENUITEMINFOW item{sizeof item};
            item.fMask = MIIM_FTYPE;
            if (GetMenuItemInfoW(menu, static_cast<UINT>(i), TRUE, &item)) SetMenuItemInfoW(menu, static_cast<UINT>(i), TRUE, &item);
        }
    };
    for (auto& t : m_tops) touch(t.menu.get());
    for (auto& p : m_popups) touch(p.get());
}

// The pane's metrics, in DIP: an identity block, 40-tall rows with 4 between them, section
// headings with clear air above them so the sections stand apart as in Windows 11 Settings.
namespace {
constexpr float kPanePad = 8;        // rows inset from the pane's edges
constexpr float kIdentityTop = 16, kIdentityH = 36, kIdentityGap = 12;
constexpr float kRowH = 40, kRowGap = 4;
constexpr float kSectionTop = 20, kSectionH = 18, kSectionGap = 6;
}  // namespace

void MenuBar::Layout(float width, float height) {
    m_bounds = {0, 0, width, height};
    const auto& f = m_fonts;
    float y = f.F(kIdentityTop + kIdentityH + kIdentityGap);
    bool first = true;  // the Home row follows the identity block directly
    for (auto& row : m_rows) {
        if (row.kind == RowKind::Section) {
            y += f.F(first ? 0 : kSectionTop);
            row.rect = {f.F(kPanePad), y, width - f.F(kPanePad), y + f.F(kSectionH)};
            y += f.F(kSectionH + kSectionGap);
        } else {
            row.rect = {f.F(kPanePad), y, width - f.F(kPanePad), y + f.F(kRowH)};
            y += f.F(kRowH + kRowGap);
        }
        first = false;
    }
}

D2D1_RECT_F MenuBar::ButtonRect(UINT command) const {
    for (const auto& row : m_rows)
        if (row.kind == RowKind::Button && row.command == command) return row.rect;
    return {};
}

const MenuBar::Row* MenuBar::MenuRow(int index) const {
    for (const auto& row : m_rows)
        if (row.kind == RowKind::Menu && row.menu == index) return &row;
    return nullptr;
}

void MenuBar::Paint(Canvas& c, bool homeSelected) const {
    const auto& f = m_fonts;
    // The pane itself: a card layer over the backdrop, parted from the content by one stroke.
    c.Fill(m_bounds, Color::Card);
    c.Line({m_bounds.right - f.F(0.5f), m_bounds.top}, {m_bounds.right - f.F(0.5f), m_bounds.bottom}, Color::CardStroke, f.F(1));

    // Identity: an accent tile with a phone, the name and what it is, as Settings shows the user.
    const float tile = f.F(kIdentityH);
    const D2D1_RECT_F tileRect{f.F(16), f.F(kIdentityTop), f.F(16) + tile, f.F(kIdentityTop) + tile};
    c.Fill(tileRect, Color::Accent, f.F(8));
    c.Text(std::wstring(1, Icon::Phone), tileRect, Font::Icon, Color::OnAccent, Align::Center);
    const float textLeft = tileRect.right + f.F(12), textRight = m_bounds.right - f.F(12);
    c.Text(m_identityTitle, {textLeft, tileRect.top, textRight, tileRect.top + f.F(20)}, Font::Strong, Color::Text);
    c.Text(m_identitySubtitle, {textLeft, tileRect.top + f.F(20), textRight, tileRect.bottom}, Font::Caption, Color::Text2);

    for (std::size_t i = 0; i < m_rows.size(); ++i) {
        const Row& row = m_rows[i];
        if (row.kind == RowKind::Button) continue;  // the owner's button draws itself there
        if (row.kind == RowKind::Section) {
            c.Text(row.label, {row.rect.left + f.F(8), row.rect.top, row.rect.right, row.rect.bottom}, Font::Label, Color::Text3);
            continue;
        }
        const bool open = row.kind == RowKind::Menu && row.menu == m_open;
        const bool selected = open || (row.kind == RowKind::Home && homeSelected);
        if (selected) c.Fill(row.rect, Color::Selected, f.F(6));
        else if (static_cast<int>(i) == m_hot) c.Fill(row.rect, Color::Hover, f.F(6));
        if (selected) {  // the accent bar at the row's left, as in Settings
            const float mid = (row.rect.top + row.rect.bottom) / 2;
            c.Fill({row.rect.left, mid - f.F(8), row.rect.left + f.F(3), mid + f.F(8)}, Color::Accent, f.F(1.5f));
        }
        c.Text(std::wstring(1, row.icon), {row.rect.left + f.F(10), row.rect.top, row.rect.left + f.F(30), row.rect.bottom},
               Font::Icon, row.color.Get(), Align::Center);
        c.Text(row.label, {row.rect.left + f.F(40), row.rect.top, row.rect.right - f.F(28), row.rect.bottom}, Font::Body,
               Color::Text);
        if (row.kind == RowKind::Menu)
            c.Text(std::wstring(1, Icon::ChevronRight),
                   {row.rect.right - f.F(28), row.rect.top, row.rect.right - f.F(8), row.rect.bottom}, Font::IconSmall,
                   Color::Text3, Align::Center);
    }
}

int MenuBar::HitTest(POINT p) const {
    const float x = static_cast<float>(p.x), y = static_cast<float>(p.y);
    for (std::size_t i = 0; i < m_rows.size(); ++i) {
        const auto& r = m_rows[i].rect;
        if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) return static_cast<int>(i);
    }
    return -1;
}

bool MenuBar::SetHot(int row) {
    if (row == m_hot) return false;
    m_hot = row;
    return true;
}

void MenuBar::Invalidate() const {
    if (!m_owner) return;
    const RECT r{static_cast<LONG>(m_bounds.left), static_cast<LONG>(m_bounds.top), static_cast<LONG>(m_bounds.right) + 1,
                 static_cast<LONG>(m_bounds.bottom)};
    InvalidateRect(m_owner, &r, FALSE);
    UpdateWindow(m_owner);
}

LRESULT CALLBACK MenuBar::Filter(int code, WPARAM wParam, LPARAM lParam) {
    MenuBar* self = g_tracking;
    if (code == MSGF_MENU && self && self->m_open >= 0) {
        const MSG& msg = *reinterpret_cast<const MSG*>(lParam);
        const int count = static_cast<int>(self->m_tops.size());
        const bool inSubmenu = self->m_activePopup && self->m_activePopup != self->m_tops[static_cast<std::size_t>(self->m_open)].menu.get();
        if (msg.message == WM_KEYDOWN) {
            // Left leaves a submenu (Windows does it); at the top level it closes the menu.
            // Right and Up/Down are the menu's own: into a submenu, and between its items.
            if (msg.wParam == VK_LEFT && !inSubmenu) {
                self->m_switchTo = -1;
                EndMenu();
                return TRUE;
            }
            // Tab / Shift+Tab walk the pane's menus, as on a menu bar.
            if (msg.wParam == VK_TAB && !inSubmenu) {
                const bool back = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
                self->m_switchTo = (self->m_open + (back ? count - 1 : 1)) % count;
                self->m_switchByKeyboard = true;
                EndMenu();
                return TRUE;
            }
        }
        // Alt+mnemonic switches to that menu (or closes it, pressed on the open one).
        if (msg.message == WM_SYSKEYDOWN && msg.wParam != VK_MENU) {
            const wchar_t key = static_cast<wchar_t>(std::towlower(static_cast<wchar_t>(msg.wParam)));
            for (int i = 0; i < count; ++i) {
                if (self->m_tops[static_cast<std::size_t>(i)].mnemonic != key || !key) continue;
                self->m_switchTo = i == self->m_open ? -1 : i;
                self->m_switchByKeyboard = true;
                EndMenu();
                return TRUE;
            }
        }
        if (msg.message == WM_MOUSEMOVE || msg.message == WM_LBUTTONDOWN) {
            if (WindowFromPoint(msg.pt) == self->m_owner) {
                POINT p = msg.pt;
                ScreenToClient(self->m_owner, &p);
                const int row = self->HitTest(p);
                const bool menuRow = row >= 0 && self->m_rows[static_cast<std::size_t>(row)].kind == RowKind::Menu;
                if (msg.message == WM_MOUSEMOVE && menuRow && self->m_rows[static_cast<std::size_t>(row)].menu != self->m_open) {
                    self->m_switchTo = self->m_rows[static_cast<std::size_t>(row)].menu;
                    self->m_switchByKeyboard = false;
                    EndMenu();
                    return TRUE;
                }
                if (msg.message == WM_LBUTTONDOWN && row >= 0) {
                    // Clicking the open menu's row closes it; another menu row was already
                    // switched to by the move, and Home or a heading just closes the menu.
                    self->m_switchTo = menuRow && self->m_rows[static_cast<std::size_t>(row)].menu != self->m_open
                                           ? self->m_rows[static_cast<std::size_t>(row)].menu
                                           : -1;
                    self->m_switchByKeyboard = false;
                    EndMenu();
                    return TRUE;
                }
            }
        }
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}

void MenuBar::Open(HWND owner, int index, bool keyboard) {
    if (index < 0 || index >= static_cast<int>(m_tops.size()) || g_tracking) return;
    m_owner = owner;
    UINT command = 0;
    while (index >= 0) {
        m_open = index;
        m_switchTo = -1;
        m_activePopup = nullptr;
        m_selectionIsSubmenu = false;
        Invalidate();
        const auto& t = m_tops[static_cast<std::size_t>(index)];
        const Row* row = MenuRow(index);
        const D2D1_RECT_F rect = row ? row->rect : m_bounds;
        // Beside the pane, level with the row; the row is excluded, so a menu that does not fit
        // below (Help, near the pane's foot) opens upward instead of covering its row.
        POINT topLeft{static_cast<LONG>(rect.left), static_cast<LONG>(rect.top)};
        POINT bottomRight{static_cast<LONG>(rect.right), static_cast<LONG>(rect.bottom)};
        POINT paneEdge{static_cast<LONG>(m_bounds.right), static_cast<LONG>(rect.top)};
        ClientToScreen(owner, &topLeft);
        ClientToScreen(owner, &bottomRight);
        ClientToScreen(owner, &paneEdge);
        TPMPARAMS params{sizeof params, {topLeft.x, topLeft.y, bottomRight.x, bottomRight.y}};
        if (keyboard) PostMessageW(owner, WM_KEYDOWN, VK_DOWN, 0);  // highlight the first item
        g_tracking = this;
        {
            const HookHandle hook(SetWindowsHookExW(WH_MSGFILTER, Filter, nullptr, GetCurrentThreadId()));
            const HookHandle frames(SetWindowsHookExW(WH_CALLWNDPROC, WatchMenus, nullptr, GetCurrentThreadId()));
            command = static_cast<UINT>(TrackPopupMenuEx(t.menu.get(), TPM_LEFTALIGN | TPM_TOPALIGN | TPM_VERTICAL | TPM_RETURNCMD,
                                                         paneEdge.x, paneEdge.y, owner, &params));
        }
        g_tracking = nullptr;
        if (command) break;
        index = m_switchTo;
        keyboard = m_switchByKeyboard;
    }
    m_open = -1;
    POINT cursor{};
    GetCursorPos(&cursor);
    ScreenToClient(owner, &cursor);
    m_hot = HitTest(cursor);
    Invalidate();
    if (command) PostMessageW(owner, WM_COMMAND, MAKEWPARAM(command, 0), 0);
}

bool MenuBar::OpenByMnemonic(HWND owner, wchar_t key) {
    key = static_cast<wchar_t>(std::towlower(key));
    for (std::size_t i = 0; i < m_tops.size(); ++i) {
        if (m_tops[i].mnemonic && m_tops[i].mnemonic == key) {
            Open(owner, static_cast<int>(i), true);
            return true;
        }
    }
    return false;
}

void MenuBar::TrackContext(HWND owner, HMENU menu, POINT screen) {
    const HookHandle frames(SetWindowsHookExW(WH_CALLWNDPROC, WatchMenus, nullptr, GetCurrentThreadId()));
    const UINT command = static_cast<UINT>(TrackPopupMenuEx(menu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RIGHTBUTTON | TPM_RETURNCMD,
                                                            screen.x, screen.y, owner, nullptr));
    if (command) PostMessageW(owner, WM_COMMAND, MAKEWPARAM(command, 0), 0);
}

void MenuBar::Measure(MEASUREITEMSTRUCT& mis) const {
    const auto* data = reinterpret_cast<const Data*>(mis.itemData);
    if (!data) return;
    if (data->separator) {
        mis.itemWidth = static_cast<UINT>(m_fonts.S(40));
        mis.itemHeight = static_cast<UINT>(m_fonts.S(data->blank ? 30 : 9));  // blank: an item's height
        return;
    }
    const float text = TextWidth(m_fonts, Font::Body, data->text);
    const float shortcut = data->submenu ? m_fonts.F(28)
                           : data->shortcut.empty() ? 0 : TextWidth(m_fonts, Font::Caption, data->shortcut) + m_fonts.F(32);
    mis.itemWidth = static_cast<UINT>(m_fonts.F(36) + text + shortcut + m_fonts.F(16));
    mis.itemHeight = static_cast<UINT>(m_fonts.S(30));
}

void MenuBar::Draw(const DRAWITEMSTRUCT& dis) const {
    const auto* data = reinterpret_cast<const Data*>(dis.itemData);
    if (!data) return;
    const bool disabled = dis.itemState & (ODS_DISABLED | ODS_GRAYED);
    const bool selected = (dis.itemState & ODS_SELECTED) && !disabled;
    const bool checked = dis.itemState & ODS_CHECKED;
    const auto& f = m_fonts;
    Ui::Paint(dis.hDC, dis.rcItem, f, [&](Canvas& c) {
        const D2D1_RECT_F r = ToF(dis.rcItem);
        c.Clear(Color::Flyout);
        if (data->blank) return;
        if (data->separator) {
            const float y = std::floor((r.top + r.bottom) / 2) + 0.5f;
            c.Line({r.left + f.F(4), y}, {r.right - f.F(4), y}, Color::FlyoutStroke);
            return;
        }
        if (selected) c.Fill(Inset(r, f.F(4), f.F(2)), Color::FlyoutHot, f.F(4));
        const D2D1_COLOR_F fg = disabled ? Color::TextDisabled : Color::Text;
        if (checked) {
            if (data->radio) {
                c.Circle({r.left + f.F(20), (r.top + r.bottom) / 2}, f.F(3.5f), disabled ? Color::TextDisabled : Color::AccentText);
            } else {
                c.Text(std::wstring(1, Icon::Check), {r.left + f.F(10), r.top, r.left + f.F(30), r.bottom}, Font::IconSmall, fg,
                       Align::Center);
            }
        }
        c.Text(data->text, {r.left + f.F(36), r.top, r.right - f.F(12), r.bottom}, Font::Body, fg);
        if (data->submenu)
            c.Text(std::wstring(1, Icon::ChevronRight), {r.right - f.F(28), r.top, r.right - f.F(10), r.bottom}, Font::IconSmall,
                   disabled ? Color::TextDisabled : Color::Text2, Align::Center);
        else if (!data->shortcut.empty())
            c.Text(data->shortcut, {r.left, r.top, r.right - f.F(16), r.bottom}, Font::Caption,
                   disabled ? Color::TextDisabled : Color::Text3, Align::Right);
    });
    // Windows paints its own (light) submenu arrow after WM_DRAWITEM; keep it out of the item.
    if (data->submenu) ExcludeClipRect(dis.hDC, dis.rcItem.left, dis.rcItem.top, dis.rcItem.right, dis.rcItem.bottom);
}

}  // namespace WN::Ui
