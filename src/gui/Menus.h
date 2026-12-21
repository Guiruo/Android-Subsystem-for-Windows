// WSA-Next © 2026 Marek Wesołowski - wesmar
// Menus in the palette: a Windows 11 Settings-style navigation pane down the left of the client
// area (it sits on the Mica backdrop, where a native menu cannot draw correctly) and owner-drawn
// popup menus for the context menus. The pane holds an identity block, a Home row, then named
// sections of rows. A menu row stands for a Settings-style page beside the pane: the owner builds
// the page from the row's menu tree (Snapshot), so every command that used to be on the top menu
// bar is a row of its page, with the state ApplyMenuState gave it. Button rows are real child
// buttons placed over their row by the owner (Apps, Donate, Update app).
//
// Keyboard: Alt+mnemonic or F10 goes to that row's page. Mouse: a click goes to the page.
#pragma once
#include "gui/Theme.h"
#include "gui/Widgets.h"
#include "support/Handle.h"
#include <Windows.h>
#include <memory>
#include <string>
#include <vector>

namespace WN::Ui {

// The navigation icons' colours, one per row as in Windows 11 Settings: a shade that reads on
// the light layers and one for the dark layers (picked at paint time, DarkTheme()).
struct NavIconColor {
    D2D1_COLOR_F light, dark;
    [[nodiscard]] D2D1_COLOR_F Get() const noexcept { return DarkTheme() ? dark : light; }
};
namespace NavColor {
inline constexpr NavIconColor Home{Rgb(0xCA5010), Rgb(0xF7630C)};      // orange
inline constexpr NavIconColor File{Rgb(0x9A7B0A), Rgb(0xE8B93E)};      // amber
inline constexpr NavIconColor Source{Rgb(0x038387), Rgb(0x4FD1C5)};    // teal
inline constexpr NavIconColor Android{Rgb(0x14783F), Rgb(0x3DDC84)};   // Android green
inline constexpr NavIconColor Bluetooth{Rgb(0x0067C0), Rgb(0x3BA4FF)};  // Bluetooth blue
inline constexpr NavIconColor Apps{Rgb(0x744DA9), Rgb(0xB49FDB)};      // purple
inline constexpr NavIconColor View{Rgb(0xD13438), Rgb(0xF1707B)};      // coral
inline constexpr NavIconColor Help{Rgb(0x005FB8), Rgb(0x6CB8F5)};      // blue
inline constexpr NavIconColor Support{Rgb(0xBF3989), Rgb(0xDB61A2)};   // sponsor pink
}  // namespace NavColor

class MenuBar {
public:
    explicit MenuBar(const Fonts& fonts);
    ~MenuBar();
    MenuBar(const MenuBar&) = delete;
    MenuBar& operator=(const MenuBar&) = delete;

    // Builders, called in the order the rows stand in the pane. In a menu label '&' marks the
    // Alt key ("&File", "Pomo&c").
    void SetIdentity(std::wstring title, std::wstring subtitle);  // the block at the pane's top
    void AddHome(std::wstring label);                              // the Home row (no menu)
    void AddSection(std::wstring label);                           // a section heading
    HMENU AddMenu(std::wstring label, wchar_t icon, NavIconColor color);
    void AddButtonRow(UINT command);  // a row the owner covers with its button of this command
    HMENU CreatePopup();              // context menus, owned by the pane as well
    // `column` starts a new column (long lists such as the languages).
    void AddItem(HMENU menu, UINT id, std::wstring text, std::wstring shortcut = {}, bool radio = false, bool column = false);
    HMENU AddSubmenu(HMENU menu, std::wstring text);
    // blank: an empty row as high as an item (evens up the columns of a long menu);
    // column: it starts a new column.
    void AddSeparator(HMENU menu, bool blank = false, bool column = false);
    void Clear(HMENU menu);  // removes every item of `menu` (no submenus in it), to fill it again
    void Remeasure();        // after a DPI change (Windows caches owner-draw item sizes)
    void Reset();            // drops every menu and row (language or theme switch); build them again afterwards

    // The pane in client coordinates: `width` wide, the window's full height. Rows are laid out
    // from the top; the owner places its buttons over the button rows (ButtonRect).
    void Layout(float width, float height);
    // The selected row carries the fill and accent bar, as in Settings: the Home row while
    // `homeSelected`, else the menu row `selectedMenu` (-1: neither, the Apps page is showing
    // and its button row is the selected one instead).
    void Paint(Canvas& c, bool homeSelected, int selectedMenu) const;
    [[nodiscard]] D2D1_RECT_F Bounds() const { return m_bounds; }
    [[nodiscard]] D2D1_RECT_F ButtonRect(UINT command) const;  // empty when there is no such row

    // Rows, for clicks and screen readers, in visual order.
    enum class RowKind { Home, Section, Menu, Button };
    [[nodiscard]] std::size_t RowCount() const noexcept { return m_rows.size(); }
    [[nodiscard]] RowKind RowKindOf(std::size_t row) const { return m_rows[row].kind; }
    [[nodiscard]] const std::wstring& RowLabel(std::size_t row) const { return m_rows[row].label; }
    [[nodiscard]] D2D1_RECT_F RowRect(std::size_t row) const { return m_rows[row].rect; }
    [[nodiscard]] int RowMenu(std::size_t row) const { return m_rows[row].menu; }        // Menu rows: the menu index
    [[nodiscard]] UINT RowCommand(std::size_t row) const { return m_rows[row].command; }  // Button rows: the command
    [[nodiscard]] int HitTest(POINT client) const;                                        // the row under it, -1: none
    bool SetHot(int row);                                                                  // true = repaint needed

    // The menus in the pane (labels without the Alt mark: "File", not "File(F)").
    [[nodiscard]] std::size_t MenuCount() const noexcept { return m_tops.size(); }
    [[nodiscard]] const std::wstring& MenuLabel(std::size_t index) const { return m_tops[index].label; }
    [[nodiscard]] wchar_t MenuMnemonic(std::size_t index) const { return m_tops[index].mnemonic; }
    [[nodiscard]] int MenuByMnemonic(wchar_t key) const;  // the menu Alt+key goes to, -1: none
    [[nodiscard]] HMENU MenuAt(std::size_t index) const { return m_tops[index].menu.get(); }

    // A menu tree as plain data, for the owner to build a Settings-style page from: every item
    // with its command, shortcut text and the checked / enabled state the menu now carries
    // (the owner applies that state first), submenus as children.
    struct Node {
        std::wstring text, shortcut;
        UINT id = 0;
        bool separator = false, blank = false, radio = false, submenu = false;
        bool checked = false, enabled = true;
        std::vector<Node> children;
    };
    [[nodiscard]] std::vector<Node> Snapshot(HMENU menu) const;

    // A context menu (the source combo, the log, an app): modal loop, the chosen command is
    // posted to `owner` as WM_COMMAND afterwards.
    void TrackContext(HWND owner, HMENU menu, POINT screen);

    // Owner-draw (forward from the owner's WM_MEASUREITEM / WM_DRAWITEM with CtlType == ODT_MENU).
    void Measure(MEASUREITEMSTRUCT& mis) const;
    void Draw(const DRAWITEMSTRUCT& dis) const;

private:
    struct Data {
        std::wstring text, shortcut;
        bool separator = false, radio = false, submenu = false, blank = false;
    };
    struct Top {
        std::wstring label;
        wchar_t mnemonic;
        MenuHandle menu;
    };
    struct Row {
        RowKind kind;
        std::wstring label;              // Home, Section and Menu rows
        wchar_t icon = 0;                // Home and Menu rows
        NavIconColor color{NavColor::Help};
        int menu = -1;                   // Menu rows: index into m_tops
        UINT command = 0;                // Button rows
        D2D1_RECT_F rect{};
    };
    void Prepare(HMENU menu);

    const Fonts& m_fonts;
    Gdi<HBRUSH> m_background;
    std::wstring m_identityTitle, m_identitySubtitle;
    std::vector<Top> m_tops;
    std::vector<Row> m_rows;
    std::vector<MenuHandle> m_popups;
    std::vector<std::unique_ptr<Data>> m_data;
    D2D1_RECT_F m_bounds{};
    int m_hot = -1;  // the row under the mouse
    // The identity picture, decoded once and kept for the render target it was made on
    // (rebuilt when that target is recreated); empty after a failed decode: the fallback tile.
    mutable ComPtr<ID2D1Bitmap> m_identityBitmap;
    mutable ID2D1RenderTarget* m_identityTarget = nullptr;
    mutable bool m_identityTried = false;
    [[nodiscard]] ID2D1Bitmap* IdentityBitmap(Canvas& c) const;
};

}  // namespace WN::Ui
