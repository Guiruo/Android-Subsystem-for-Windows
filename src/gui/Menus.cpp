// WSA-Next © 2026 Marek Wesołowski - wesmar
#include "gui/Menus.h"
#include "gui/AndroidHeadIcon.h"
#include "gui/Widgets.h"
#include <CommCtrl.h>
#include <dwmapi.h>
#include <wincodec.h>
#include <algorithm>
#include <cstdint>
#include <cwctype>

#pragma comment(lib, "windowscodecs.lib")

namespace WN::Ui {
namespace {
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
    m_rows.push_back({RowKind::Home, std::move(label), Icon::Home});
}

void MenuBar::AddSection(std::wstring label) {
    m_rows.push_back({RowKind::Section, std::move(label)});
}

HMENU MenuBar::AddMenu(std::wstring label, wchar_t icon) {
    wchar_t mnemonic = 0;
    if (const std::size_t amp = label.find(L'&'); amp != std::wstring::npos && amp + 1 < label.size()) {
        mnemonic = static_cast<wchar_t>(std::towlower(label[amp + 1]));
        // Settings shows no Alt mark: "File(&F)" and "&File" both stand as "File".
        if (amp >= 1 && label[amp - 1] == L'(' && amp + 2 < label.size() && label[amp + 2] == L')')
            label.erase(amp - 1, 4);
        else
            label.erase(amp, 1);
    }
    MenuHandle menu(CreatePopupMenu());
    HMENU handle = menu.get();
    Prepare(handle);
    const int index = static_cast<int>(m_tops.size());
    m_rows.push_back({RowKind::Menu, label, icon, index});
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
    m_hot = -1;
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
constexpr float kIdentityTop = 14, kIdentityH = 46, kIdentityGap = 12;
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

D2D1_RECT_F MenuBar::HomeRect() const {
    for (const Row& row : m_rows)
        if (row.kind == RowKind::Home) return row.rect;
    return {};
}

D2D1_RECT_F MenuBar::MenuRect(int menu) const {
    for (const Row& row : m_rows)
        if (row.kind == RowKind::Menu && row.menu == menu) return row.rect;
    return {};
}

D2D1_RECT_F MenuBar::ButtonRect(UINT command) const {
    for (const auto& row : m_rows)
        if (row.kind == RowKind::Button && row.command == command) return row.rect;
    return {};
}

// The identity picture: base64 in the source (gui/AndroidHeadIcon.h), decoded by WIC from
// memory to premultiplied BGRA and scaled to 192 px there (high-quality cubic), so the roughly
// 46 DIP picture stays sharp up to 300% display scaling. The bitmap belongs to one render
// target; a recreated target gets a fresh one. A failed decode is remembered: no retry per paint.
ID2D1Bitmap* MenuBar::IdentityBitmap(Canvas& c) const {
    ID2D1RenderTarget& target = c.target();
    if (m_identityBitmap && m_identityTarget == &target) return m_identityBitmap.Get();
    if (m_identityTried && m_identityTarget == &target) return nullptr;
    m_identityBitmap.Reset();
    m_identityTarget = &target;
    m_identityTried = true;

    // Base64 to the PNG's bytes.
    std::vector<std::uint8_t> png;
    png.reserve(sizeof kAndroidHeadPngBase64 * 3 / 4);
    int bits = 0, value = 0;
    for (const char ch : kAndroidHeadPngBase64) {
        if (ch == '\0' || ch == '=') break;
        const int digit = ch >= 'A' && ch <= 'Z' ? ch - 'A' : ch >= 'a' && ch <= 'z' ? ch - 'a' + 26
                          : ch >= '0' && ch <= '9' ? ch - '0' + 52 : ch == '+' ? 62 : ch == '/' ? 63 : -1;
        if (digit < 0) return nullptr;
        value = ((value << 6) | digit) & 0x3FFFFF;  // only the bits not yet taken out
        if ((bits += 6) >= 8) png.push_back(static_cast<std::uint8_t>(value >> (bits -= 8)));
    }
    if (png.empty()) return nullptr;

    ComPtr<IWICImagingFactory> wic;
    ComPtr<IStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> converter;
    ComPtr<IWICBitmapScaler> scaler;
    constexpr UINT kPx = 192;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(wic.GetAddressOf()))) ||
        FAILED(CreateStreamOnHGlobal(nullptr, TRUE, stream.GetAddressOf())) ||
        FAILED(stream->Write(png.data(), static_cast<ULONG>(png.size()), nullptr)) ||
        FAILED(stream->Seek({}, STREAM_SEEK_SET, nullptr)) ||
        FAILED(wic->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, decoder.GetAddressOf())) ||
        FAILED(decoder->GetFrame(0, frame.GetAddressOf())) || FAILED(wic->CreateFormatConverter(converter.GetAddressOf())) ||
        FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0,
                                     WICBitmapPaletteTypeCustom)) ||
        FAILED(wic->CreateBitmapScaler(scaler.GetAddressOf())) ||
        FAILED(scaler->Initialize(converter.Get(), kPx, kPx, WICBitmapInterpolationModeHighQualityCubic)))
        return nullptr;
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(kPx) * kPx * 4);
    if (FAILED(scaler->CopyPixels(nullptr, kPx * 4, static_cast<UINT>(pixels.size()), pixels.data()))) return nullptr;
    const auto props = D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    if (FAILED(target.CreateBitmap(D2D1::SizeU(kPx, kPx), pixels.data(), kPx * 4, props, m_identityBitmap.GetAddressOf())))
        return nullptr;
    return m_identityBitmap.Get();
}

void MenuBar::Paint(Canvas& c, bool homeSelected, int selectedMenu, const D2D1_RECT_F* indicator) const {
    const auto& f = m_fonts;
    // The pane itself: a card layer over the backdrop, parted from the content by one stroke.
    c.Fill(m_bounds, Color::Card);
    c.Line({m_bounds.right - f.F(0.5f), m_bounds.top}, {m_bounds.right - f.F(0.5f), m_bounds.bottom}, Color::CardStroke, f.F(1));

    // Identity: the Android robot head in its white circle (gui/AndroidHeadIcon.h), then the
    // name and what it is, as Settings shows the user. The picture carries its own white disc,
    // so it stands on the light and the dark layer alike; should it ever fail to decode, the
    // accent tile with a phone stands in rather than a blank.
    const float tile = f.F(kIdentityH);
    const D2D1_RECT_F tileRect{f.F(12), f.F(kIdentityTop), f.F(12) + tile, f.F(kIdentityTop) + tile};
    if (ID2D1Bitmap* bitmap = IdentityBitmap(c)) {
        c.Bitmap(bitmap, tileRect);
    } else {
        c.Fill(tileRect, Color::Accent, tile / 2);
        c.Text(std::wstring(1, Icon::Phone), tileRect, Font::IconLarge, Color::OnAccent, Align::Center);
    }
    const float textLeft = tileRect.right + f.F(10), textRight = m_bounds.right - f.F(12);
    c.Text(m_identityTitle, {textLeft, tileRect.top + f.F(4), textRight, tileRect.top + f.F(24)}, Font::Strong, Color::Text);
    c.Text(m_identitySubtitle, {textLeft, tileRect.top + f.F(24), textRight, tileRect.bottom - f.F(2)}, Font::Caption, Color::Text2);

    if (indicator) {  // the selected fill and accent bar, on their way to the new row
        c.Fill(*indicator, Color::Selected, f.F(6));
        const float mid = (indicator->top + indicator->bottom) / 2;
        c.Fill({indicator->left, mid - f.F(8), indicator->left + f.F(3), mid + f.F(8)}, Color::Accent, f.F(1.5f));
    }
    for (std::size_t i = 0; i < m_rows.size(); ++i) {
        const Row& row = m_rows[i];
        if (row.kind == RowKind::Button) continue;  // the owner's button draws itself there
        if (row.kind == RowKind::Section) {
            c.Text(row.label, {row.rect.left + f.F(8), row.rect.top, row.rect.right, row.rect.bottom}, Font::Label, Color::Text3);
            continue;
        }
        const bool selected = (row.kind == RowKind::Menu && row.menu == selectedMenu) ||
                              (row.kind == RowKind::Home && homeSelected);
        if (selected && !indicator) c.Fill(row.rect, Color::Selected, f.F(6));
        else if (!selected && static_cast<int>(i) == m_hot) c.Fill(row.rect, Color::Hover, f.F(6));
        if (selected && !indicator) {  // the accent bar at the row's left, as in Settings
            const float mid = (row.rect.top + row.rect.bottom) / 2;
            c.Fill({row.rect.left, mid - f.F(8), row.rect.left + f.F(3), mid + f.F(8)}, Color::Accent, f.F(1.5f));
        }
        // The row's Segoe Fluent Icons glyph, monochrome in the text colour (black on the
        // light theme, white on the dark one); no chevron: the row opens its page beside the
        // pane, it does not fly a menu out.
        c.Text(std::wstring(1, row.icon), {row.rect.left + f.F(8), row.rect.top, row.rect.left + f.F(34), row.rect.bottom},
               Font::IconLarge, Color::Text, Align::Center);
        c.Text(row.label, {row.rect.left + f.F(42), row.rect.top, row.rect.right - f.F(12), row.rect.bottom}, Font::Body,
               Color::Text);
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

int MenuBar::MenuByMnemonic(wchar_t key) const {
    key = static_cast<wchar_t>(std::towlower(key));
    for (std::size_t i = 0; i < m_tops.size(); ++i)
        if (m_tops[i].mnemonic && m_tops[i].mnemonic == key) return static_cast<int>(i);
    return -1;
}

std::vector<MenuBar::Node> MenuBar::Snapshot(HMENU menu) const {
    std::vector<Node> nodes;
    for (int i = 0; i < GetMenuItemCount(menu); ++i) {
        MENUITEMINFOW item{sizeof item};
        item.fMask = MIIM_DATA | MIIM_ID | MIIM_STATE | MIIM_SUBMENU | MIIM_FTYPE;
        if (!GetMenuItemInfoW(menu, static_cast<UINT>(i), TRUE, &item)) continue;
        const Data* data = reinterpret_cast<const Data*>(item.dwItemData);
        Node node;
        if (data) {
            node.text = data->text;
            node.shortcut = data->shortcut;
            node.separator = data->separator;
            node.blank = data->blank;
            node.radio = data->radio;
            node.submenu = data->submenu;
        }
        node.id = item.wID;
        node.checked = (item.fState & MF_CHECKED) != 0;
        node.enabled = (item.fState & (MF_GRAYED | MF_DISABLED)) == 0;
        if (item.hSubMenu) {
            node.submenu = true;
            node.children = Snapshot(item.hSubMenu);
        }
        nodes.push_back(std::move(node));
    }
    return nodes;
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
