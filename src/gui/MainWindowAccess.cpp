// WSA-Next © 2026 Marek Wesołowski - wesmar
// Main window: what screen readers find in it (gui/Accessibility.h) and what they are told - the
// status line as it changes, a job's phase and every tenth of its progress.
#include "gui/MainWindow.h"
#include "gui/MainWindowDetail.h"
#include "support/Config.h"
#include "support/Text.h"
#include <cmath>
#include <cwctype>
#include <format>

namespace WN::Ui {
using namespace MainWindowDetail;
namespace {

// Element ids. The window's child windows (the buttons, the log, the apps panel): kChild + control id.
enum : int {
    kNav = 1, kHome, kPageTitle, kRelease, kTitle, kInstalled, kMeta, kFolder, kDownload, kProgress, kStatus,
    kSystem, kSystemHeading, kComponents, kComponentsHeading, kComponentList, kComponentsEmpty,
    kSectionFirst = 50, kMenuFirst = 100, kSystemRowFirst = 200, kComponentFirst = 300,
    kPageGroupFirst = 400, kPageRowFirst = 500, kChild = 10000,
};

RECT Round(const D2D1_RECT_F& r) { return {std::lround(r.left), std::lround(r.top), std::lround(r.right), std::lround(r.bottom)}; }

std::wstring Labeled(UINT label, const std::wstring& value) { return Text::Get(label) + L": " + value; }

}  // namespace

void MainWindow::AccessElements(std::vector<Access::Element>& out) {
    const auto& f = m_fonts;
    auto add = [&](int id, int parent, Access::Role role, std::wstring name, const D2D1_RECT_F& r) -> Access::Element& {
        Access::Element e;
        e.id = id;
        e.parent = parent;
        e.role = role;
        e.name = std::move(name);
        e.bounds = Round(r);
        out.push_back(std::move(e));
        return out.back();
    };
    // A child window at its place in the reading order, while it is shown.
    auto child = [&](int parent, int control) {
        HWND hwnd = control == kIdLog ? m_log.hwnd() : control == kIdApps ? m_apps.hwnd() : GetDlgItem(m_hwnd, control);
        if (!hwnd || !IsWindowVisible(hwnd)) return;
        Access::Element e;
        e.id = kChild + control;
        e.parent = parent;
        e.role = Access::Role::Window;
        e.hwnd = hwnd;
        GetWindowRect(hwnd, &e.bounds);
        MapWindowPoints(nullptr, m_hwnd, reinterpret_cast<POINT*>(&e.bounds), 2);
        out.push_back(std::move(e));
    };

    // The navigation pane, in visual order: Home, each section heading, its page rows and
    // button rows; the apps panel right after "Apps", whose page it is.
    add(kNav, 0, Access::Role::Group, Config::kAppTitle, m_menu.Bounds());
    int section = 0;
    for (std::size_t i = 0; i < m_menu.RowCount(); ++i) {
        switch (m_menu.RowKindOf(i)) {
        case MenuBar::RowKind::Home: {
            auto& item = add(kHome, kNav, Access::Role::Button, m_menu.RowLabel(i), m_menu.RowRect(i));
            item.invoke = true;
            item.selectable = true;
            item.selected = m_page == Page::Home;
            break;
        }
        case MenuBar::RowKind::Section:
            add(kSectionFirst + section++, kNav, Access::Role::Heading, m_menu.RowLabel(i), m_menu.RowRect(i)).level = 2;
            break;
        case MenuBar::RowKind::Menu: {
            const int menu = m_menu.RowMenu(i);
            auto& item = add(kMenuFirst + menu, kNav, Access::Role::Button, m_menu.RowLabel(i), m_menu.RowRect(i));
            if (const wchar_t key = m_menu.MenuMnemonic(static_cast<std::size_t>(menu)))
                item.accessKey = std::format(L"Alt+{}", static_cast<wchar_t>(std::towupper(key)));
            item.invoke = true;
            item.selectable = true;
            item.selected = PageMenu(m_page) == menu;
            break;
        }
        case MenuBar::RowKind::Button: {
            const UINT command = m_menu.RowCommand(i);
            child(kNav, static_cast<int>(command));
            if (command == CmdApps) child(0, kIdApps);
            break;
        }
        }
    }

    // The page's title, then what stands on it.
    add(kPageTitle, 0, Access::Role::Heading, PageTitle(), m_pageTitleRect).level = 1;
    if (PageMenu(m_page) >= 0) {
        // A menu page: its groups and rows in reading order, a switch read as toggled, a
        // radio choice as selected, every row invokable while it is enabled.
        int group = 0;
        for (std::size_t i = 0; i < m_pageRows.size(); ++i) {
            const PageRow& row = m_pageRows[i];
            const D2D1_RECT_F rect{m_pageRect.left, m_pageRect.top + row.top - m_pageScroll.offset, m_pageRect.right,
                                   m_pageRect.top + row.top + row.height - m_pageScroll.offset};
            if (row.group) {
                auto& e = add(kPageGroupFirst + group++, 0, Access::Role::Heading, row.text, rect);
                e.level = 2;
                e.offscreen = rect.bottom <= m_pageRect.top || rect.top >= m_pageRect.bottom;
                continue;
            }
            auto& e = add(kPageRowFirst + static_cast<int>(i), 0, Access::Role::Button,
                          row.shortcut.empty() ? row.text : row.text + L", " + row.shortcut, rect);
            e.enabled = row.enabled;
            e.invoke = row.enabled;
            e.focusable = row.enabled;
            if (row.toggle) e.toggled = row.checked;
            if (row.radio) {
                e.selectable = true;
                e.selected = row.checked;
            }
            e.offscreen = rect.bottom <= m_pageRect.top || rect.top >= m_pageRect.bottom;
        }
        return;
    }
    if (m_page == Page::Apps) return;  // the panel describes itself, after "Apps" above

    // The release card
    add(kRelease, 0, Access::Role::Group, Text::Get(IDS_CARD_RELEASE), m_releaseCard);
    add(kTitle, kRelease, Access::Role::Heading, Text::Get(IDS_CARD_RELEASE), m_titleRect).level = 2;
    add(kInstalled, kRelease, Access::Role::Text, InstalledText(), m_titleRect);
    add(kMeta, kRelease, Access::Role::Text, MetaText(), m_metaRect);
    child(kRelease, CmdSourceMenu);
    add(kFolder, kRelease, Access::Role::Text, Labeled(IDS_LABEL_FOLDER, m_folder.wstring()), m_rowFolder);
    child(kRelease, CmdChangeFolder);
    add(kDownload, kRelease, Access::Role::Text, Labeled(IDS_LABEL_DOWNLOAD, SummaryText()), m_rowDownload);
    child(kRelease, CmdBtToggle);
    add(kProgress, kRelease, Access::Role::ProgressBar, Text::Get(IDS_ACC_PROGRESS), m_progressRect).percent = ProgressPercent();
    if (!m_status.empty()) add(kStatus, kRelease, Access::Role::Text, m_status, m_statusRect);
    child(kRelease, CmdCancel);
    child(kRelease, CmdLaunch);
    child(kRelease, CmdInstall);

    // This PC: "label: value", what the installation changes as the description.
    const float left = m_systemCard.left + f.F(kPad), right = m_systemCard.right - f.F(kPad);
    float y = m_systemCard.top + f.F(kPad);
    add(kSystem, 0, Access::Role::Group, Text::Get(IDS_CARD_SYSTEM), m_systemCard);
    add(kSystemHeading, kSystem, Access::Role::Heading, Text::Get(IDS_CARD_SYSTEM), {left, y, right, y + f.F(kHeaderH)}).level = 2;
    y += f.F(kHeaderH + 8);
    int index = 0;
    for (const SystemRow& row : SystemRows()) {
        auto& e = add(kSystemRowFirst + index++, kSystem, Access::Role::Text, Labeled(row.label, row.value), {left, y, right, y + f.F(kSystemRowH)});
        e.help = row.note;
        e.offscreen = y + f.F(kSystemRowH) > m_systemCard.bottom;
        y += f.F(kSystemRowH);
    }
    child(kSystem, CmdRegister);

    // Components
    const float cleft = m_componentsCard.left + f.F(kPad), cright = m_componentsCard.right - f.F(kPad);
    y = m_componentsCard.top + f.F(kPad);
    add(kComponents, 0, Access::Role::Group, Text::Get(IDS_CARD_COMPONENTS), m_componentsCard);
    add(kComponentsHeading, kComponents, Access::Role::Heading, Text::Get(IDS_CARD_COMPONENTS), {cleft, y, cright, y + f.F(kHeaderH)}).level = 2;
    y += f.F(kHeaderH + 8);
    if (!m_manifest) {
        add(kComponentsEmpty, kComponents, Access::Role::Text, Text::Get(IDS_COMPONENTS_EMPTY), {cleft, y, cright, m_componentsCard.bottom - f.F(kPad)});
    } else {
        add(kComponentList, kComponents, Access::Role::List, Text::Get(IDS_CARD_COMPONENTS), {cleft, y, cright, m_componentsCard.bottom - f.F(6)});
        index = 0;
        for (const Core::PlanItem& item : m_plan.items) {
            const Core::Component& comp = *item.component;
            auto& e = add(kComponentFirst + index, kComponentList, Access::Role::ListItem,
                          std::format(L"{}, {}, {}", ComponentName(comp), FormatBytes(comp.packedSize), Text::Get(ComponentState(item))),
                          {cleft, y, cright, y + f.F(kComponentRowH)});
            e.position = ++index;
            e.count = static_cast<int>(m_plan.items.size());
            e.offscreen = y + f.F(kComponentRowH) > m_componentsCard.bottom - f.F(6);
            y += f.F(kComponentRowH);
        }
    }

    // The log
    child(0, CmdExpand);
    child(0, kIdLog);
}

void MainWindow::AccessAction(int id, Access::Action action, const std::wstring&) {
    if (id == kHome && action == Access::Action::Invoke) ShowPage(Page::Home, true);
    // A row in the pane opens its page, as a click or Alt and its letter does.
    const int menu = id - kMenuFirst;
    if (menu >= 0 && menu < static_cast<int>(m_menu.MenuCount()) && action == Access::Action::Invoke)
        ShowPage(MenuPage(menu), true);
    // A row of the page, as clicked.
    const int row = id - kPageRowFirst;
    if (row >= 0 && row < static_cast<int>(m_pageRows.size()) &&
        (action == Access::Action::Invoke || action == Access::Action::Toggle || action == Access::Action::Select)) {
        m_pageFocus = true;
        SetFocus(m_hwnd);
        ActivatePageRow(row);
    }
}

int MainWindow::AccessFocus() {
    // The page row the keyboard stands on, while the window itself has the focus.
    if (m_pageFocus && PageMenu(m_page) >= 0 && m_pageSelected >= 0) return kPageRowFirst + m_pageSelected;
    return 0;
}

void MainWindow::DescribeButtons() {
    auto button = [this](UINT id) { return GetDlgItem(m_hwnd, static_cast<int>(id)); };
    // "Source: GitHub releases · wesmar/wsa-next", a button that opens a menu.
    DescribeButton(button(CmdSourceMenu), [](Access::Element& e) {
        e.name = Labeled(IDS_LABEL_SOURCE, e.name);
        e.expanded = false;
    });
    DescribeButton(button(CmdChangeFolder), [this](Access::Element& e) { e.help = Labeled(IDS_LABEL_FOLDER, m_folder.wstring()); });
    DescribeButton(button(CmdBtToggle), [this](Access::Element& e) { e.toggled = m_btRunning; });
    DescribeButton(button(CmdApps), [this](Access::Element& e) {
        e.toggled = m_page == Page::Apps;
        e.selectable = true;
        e.selected = m_page == Page::Apps;
    });
    DescribeButton(button(CmdExpand), [this](Access::Element& e) { e.expanded = m_logVisible; });
}

void MainWindow::ButtonStateChanged(UINT id) const {
    const Access::Window* access = ButtonAccessibility(GetDlgItem(m_hwnd, static_cast<int>(id)));
    if (!access) return;
    if (id == CmdExpand) access->ExpandChanged(0, m_logVisible);
    else access->ToggleChanged(0, id == CmdApps ? m_page == Page::Apps : m_btRunning);
    if (id == CmdExpand || id == CmdApps) m_access.ChildrenChanged();  // the log or the apps panel came or went
}

void MainWindow::Announce(Level level, const std::wstring& text) const {
    m_access.Announce(text, level == Level::Error || level == Level::Warning ? Access::Speech::Important : Access::Speech::Polite);
}

double MainWindow::ProgressPercent() const {
    if (m_busy) return m_progress.permille >= 0 ? m_progress.permille / 10.0 : -1;
    return m_finished && !m_failed ? 100 : -1;
}

// A job's phase as it begins, then every tenth of the way; the bar's value for those who follow it.
void MainWindow::AnnounceProgress(const Core::Progress& p) {
    const int percent = p.permille >= 0 ? p.permille / 10 : -1;
    if (percent >= 0 && percent != m_spokenPercent) m_access.PercentChanged(kProgress, std::max(m_spokenPercent, 0), percent);
    const int tenth = percent >= 0 ? percent / 10 : -1;
    if (p.phase != m_spokenPhase && !p.phase.empty()) {
        m_spokenPhase = p.phase;
        m_spokenTenth = tenth;
        m_access.Announce(percent >= 0 ? std::format(L"{}, {}%", p.phase, percent) : p.phase + L"\x2026", Access::Speech::Progress);
    } else if (tenth > m_spokenTenth) {
        m_spokenTenth = tenth;
        m_access.Announce(std::format(L"{}%", tenth * 10), Access::Speech::Progress);
    }
    m_spokenPercent = percent;
}

}  // namespace WN::Ui
