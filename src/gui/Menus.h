// WSA-Next © 2026 Marek Wesołowski - wesmar
// Menus in the palette: a Windows 11 Settings-style navigation pane down the left of the client
// area (it sits on the Mica backdrop, where a native menu cannot draw correctly) and owner-drawn
// popup menus. The pane holds an identity block, a Home row, then named sections of rows: menu
// rows open their popup beside the pane, button rows are real child buttons placed over their row
// by the owner. Every command that used to be on the top menu bar is on one of these rows.
//
// Keyboard: Alt+mnemonic or F10 opens a menu, Up/Down move inside it, Right opens a submenu,
// Left leaves a submenu (at the top level it closes the menu), Tab / Shift+Tab and Alt+mnemonic
// switch to another section's menu, Esc closes.
// Mouse: click opens, moving down the pane while a menu is open switches to the menu under it.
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
    // `homeSelected`: the Home row carries the selected fill and accent bar (the apps panel is
    // closed; while it is open the "Apps" button row is the selected one instead).
    void Paint(Canvas& c, bool homeSelected) const;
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

    // The menus in the pane (labels without '&'), and the one open now (-1: none).
    [[nodiscard]] std::size_t MenuCount() const noexcept { return m_tops.size(); }
    [[nodiscard]] const std::wstring& MenuLabel(std::size_t index) const { return m_tops[index].label; }
    [[nodiscard]] wchar_t MenuMnemonic(std::size_t index) const { return m_tops[index].mnemonic; }
    [[nodiscard]] int OpenMenu() const noexcept { return m_open; }

    // Modal menu loop; the chosen command is posted to `owner` as WM_COMMAND afterwards.
    void Open(HWND owner, int index, bool keyboard);
    bool OpenByMnemonic(HWND owner, wchar_t key);
    void TrackContext(HWND owner, HMENU menu, POINT screen);

    // Owner-draw (forward from the owner's WM_MEASUREITEM / WM_DRAWITEM with CtlType == ODT_MENU).
    void Measure(MEASUREITEMSTRUCT& mis) const;
    void Draw(const DRAWITEMSTRUCT& dis) const;
    // Forward WM_MENUSELECT: Left then leaves a submenu instead of closing the menu.
    void OnMenuSelect(WPARAM wParam, LPARAM lParam);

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
    static LRESULT CALLBACK Filter(int code, WPARAM wParam, LPARAM lParam);
    void Prepare(HMENU menu);
    void Invalidate() const;
    [[nodiscard]] const Row* MenuRow(int index) const;  // the row that opens menu `index`

    const Fonts& m_fonts;
    Gdi<HBRUSH> m_background;
    std::wstring m_identityTitle, m_identitySubtitle;
    std::vector<Top> m_tops;
    std::vector<Row> m_rows;
    std::vector<MenuHandle> m_popups;
    std::vector<std::unique_ptr<Data>> m_data;
    D2D1_RECT_F m_bounds{};
    int m_hot = -1, m_open = -1, m_switchTo = -1;  // m_hot: a row; m_open / m_switchTo: a menu
    bool m_switchByKeyboard = false;
    bool m_selectionIsSubmenu = false;  // highlighted item opens a submenu
    HMENU m_activePopup = nullptr;      // popup that has the highlight
    HWND m_owner = nullptr;
};

}  // namespace WN::Ui
