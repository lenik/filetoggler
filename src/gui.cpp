#include "gui_internal.hpp"

#include "config.h"

#include <wx/msgdlg.h>
#include <wx/sizer.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace ft {

static std::vector<std::string> findInvalidFilesForGui(const std::vector<std::string>& files, const Config& cfg) {
    std::vector<std::string> invalid;
    std::error_code ec;
    for (const auto& f : files) {
        fs::path p = f;

        if (fs::exists(p, ec)) {
            continue;
        }

        fs::path dp = disabled_path_for(p, cfg);
        if (fs::exists(dp, ec)) {
            continue;
        }

        invalid.push_back(f);
    }
    return invalid;
}

// --- MainFrame ---

MainFrame::MainFrame(const Config& cfg, const std::optional<fs::path>& open_dir)
    : wxFrame(nullptr, wxID_ANY, "filetoggler", wxDefaultPosition, wxSize(1000, 700)),
      m_cfg(cfg) {
    m_splitter = new wxSplitterWindow(this, wxID_ANY);

    fs::path start_dir = open_dir.value_or(fs::current_path());
    std::error_code ec;
    if (!start_dir.is_absolute()) {
        start_dir = fs::absolute(start_dir, ec);
    }
    fs::path canon = fs::weakly_canonical(start_dir, ec);
    if (!ec && !canon.empty()) {
        start_dir = canon;
    }

    m_dirCtrl = new wxGenericDirCtrl(m_splitter, wxID_ANY,
                                     wxString::FromUTF8(start_dir.string().c_str()),
                                     wxDefaultPosition, wxDefaultSize, wxDIRCTRL_DIR_ONLY);

    m_rightPanel = new wxPanel(m_splitter, wxID_ANY);
    auto* vbox = new wxBoxSizer(wxVERTICAL);

    auto* top = new wxBoxSizer(wxHORIZONTAL);
    top->AddStretchSpacer(1);

    m_btnIcon = new wxToggleButton(m_rightPanel, wxID_ANY, "Icon");
    m_btnList = new wxToggleButton(m_rightPanel, wxID_ANY, "List");
    m_btnCompact = new wxToggleButton(m_rightPanel, wxID_ANY, "Compact");

    m_btnList->SetValue(true);

    top->Add(m_btnIcon, 0, wxALL, 4);
    top->Add(m_btnList, 0, wxALL, 4);
    top->Add(m_btnCompact, 0, wxALL, 4);

    m_list = new FileListCtrl(m_rightPanel, m_cfg, this);
    m_list->setDir(start_dir);

    m_dirHistory.push_back(start_dir);
    m_dirHistoryIndex = 0;

    vbox->Add(top, 0, wxEXPAND);
    vbox->Add(m_list, 1, wxEXPAND);
    m_rightPanel->SetSizer(vbox);

    m_splitter->SplitVertically(m_dirCtrl, m_rightPanel, 280);

    CreateStatusBar();
    m_list->updateStatusBar();

    createMenuBar();

    refreshProfilesForCurrentDir();

    Bind(wxEVT_DIRCTRL_SELECTIONCHANGED, &MainFrame::OnDirChanged, this);
    Bind(wxEVT_CHAR_HOOK, &MainFrame::OnCharHook, this);
    Bind(wxEVT_CLOSE_WINDOW, &MainFrame::OnClose, this);

    m_btnIcon->Bind(wxEVT_TOGGLEBUTTON, &MainFrame::OnViewModeToggle, this);
    m_btnList->Bind(wxEVT_TOGGLEBUTTON, &MainFrame::OnViewModeToggle, this);
    m_btnCompact->Bind(wxEVT_TOGGLEBUTTON, &MainFrame::OnViewModeToggle, this);

    m_list->SetFocus();
}

void MainFrame::updateStatusBar(const wxString& text) {
    if (GetStatusBar()) {
        SetStatusText(text);
    }
}

void MainFrame::createMenuBar() {
    wxMenuBar* menuBar = new wxMenuBar();

    wxMenu* fileMenu = new wxMenu();
    fileMenu->Append(wxID_OPEN, "Select &Folder...\tCtrl+O");
    fileMenu->AppendSeparator();
    fileMenu->Append(wxID_EXIT, "E&xit\tCtrl+Q");

    // Do not register Enter/Delete/Space as frame-wide accelerators so they
    // never hijack inline label editing (wxTextCtrl) or wxGenericDirCtrl.
    wxMenu* editMenu = new wxMenu();
    editMenu->Append(ID_EditEnable, "&Enable");
    editMenu->Append(ID_EditDisable, "&Disable");
    editMenu->Append(ID_EditToggle, "&Toggle");

    wxMenu* viewMenu = new wxMenu();
    viewMenu->Append(ID_ViewStop, "&Stop");
    viewMenu->Append(wxID_REFRESH, "&Reload\tF5");
    viewMenu->AppendSeparator();
    viewMenu->Append(ID_ViewReset, "&Reset view to defaults");
    viewMenu->Append(ID_ViewShowHidden, "Show &hidden files\tCtrl+H", "", wxITEM_CHECK);
    viewMenu->Append(ID_ViewShowBackup, "Show &backup files\tCtrl+K", "", wxITEM_CHECK);
    viewMenu->AppendSeparator();
    wxMenu* arrangeMenu = new wxMenu();
    arrangeMenu->AppendRadioItem(ID_ArrangeManually, "&Manually");
    arrangeMenu->AppendRadioItem(ID_ArrangeName, "&Name");
    arrangeMenu->AppendRadioItem(ID_ArrangeSize, "&Size");
    arrangeMenu->AppendRadioItem(ID_ArrangeSizeOnDisk, "Size on &disk");
    arrangeMenu->AppendRadioItem(ID_ArrangeType, "&Type");
    arrangeMenu->AppendRadioItem(ID_ArrangeModDate, "&Modification Date");
    arrangeMenu->AppendRadioItem(ID_ArrangeEmblems, "&Emblems");
    arrangeMenu->AppendRadioItem(ID_ArrangeExtension, "E&xtension");
    arrangeMenu->AppendSeparator();
    arrangeMenu->AppendCheckItem(ID_ArrangeCompactLayout, "&Compact Layout");
    arrangeMenu->AppendCheckItem(ID_ArrangeReversedOrder, "&Reversed Order");
    viewMenu->AppendSubMenu(arrangeMenu, "&Arrange Items");
    viewMenu->AppendSeparator();
    viewMenu->Append(wxID_ZOOM_IN, "Zoom &In\tCtrl++");
    viewMenu->Append(wxID_ZOOM_OUT, "Zoom &Out\tCtrl+-");
    viewMenu->Append(wxID_ZOOM_100, "&Normal size\tCtrl+0");
    viewMenu->AppendSeparator();
    viewMenu->AppendRadioItem(ID_ViewIcons, "&Icons\tCtrl+1");
    viewMenu->AppendRadioItem(ID_ViewList, "&List\tCtrl+2");
    viewMenu->AppendRadioItem(ID_ViewCompact, "&Compact\tCtrl+3");

    wxMenu* helpMenu = new wxMenu();
    helpMenu->Append(ID_HelpShortcuts, "&Keyboard Shortcuts");
    helpMenu->AppendSeparator();
    helpMenu->Append(wxID_ABOUT, "&About");

    menuBar->Append(fileMenu, "&File");
    menuBar->Append(editMenu, "&Edit");
    menuBar->Append(viewMenu, "&View");

    m_profileMenu = new wxMenu();
    menuBar->Append(m_profileMenu, "&Profile");

    menuBar->Append(helpMenu, "&Help");

    SetMenuBar(menuBar);

    viewMenu->Check(ID_ViewShowHidden, m_list->getShowHidden());
    viewMenu->Check(ID_ViewShowBackup, m_list->getShowBackup());
    arrangeMenu->Check(ID_ArrangeCompactLayout, m_list->getCompactLayout());
    arrangeMenu->Check(ID_ArrangeReversedOrder, m_list->getReversedOrder());
    arrangeMenu->Check(getArrangeIdForSortColumn(m_list->getSortColumn()), true);
    viewMenu->Check(ID_ViewList, true);

    Bind(wxEVT_MENU, &MainFrame::OnSelectFolder, this, wxID_OPEN);
    Bind(wxEVT_MENU, &MainFrame::OnExit, this, wxID_EXIT);
    Bind(wxEVT_MENU, &MainFrame::OnEnable, this, ID_EditEnable);
    Bind(wxEVT_MENU, &MainFrame::OnDisable, this, ID_EditDisable);
    Bind(wxEVT_MENU, &MainFrame::OnToggle, this, ID_EditToggle);
    Bind(wxEVT_MENU, &MainFrame::OnViewStop, this, ID_ViewStop);
    Bind(wxEVT_MENU, &MainFrame::OnViewReload, this, wxID_REFRESH);
    Bind(wxEVT_MENU, &MainFrame::OnViewReset, this, ID_ViewReset);
    Bind(wxEVT_MENU, &MainFrame::OnViewShowHidden, this, ID_ViewShowHidden);
    Bind(wxEVT_MENU, &MainFrame::OnViewShowBackup, this, ID_ViewShowBackup);
    Bind(wxEVT_MENU, &MainFrame::OnArrange, this, ID_ArrangeManually, ID_ArrangeReversedOrder);
    Bind(wxEVT_MENU, &MainFrame::OnZoomIn, this, wxID_ZOOM_IN);
    Bind(wxEVT_MENU, &MainFrame::OnZoomOut, this, wxID_ZOOM_OUT);
    Bind(wxEVT_MENU, &MainFrame::OnZoomNormal, this, wxID_ZOOM_100);
    Bind(wxEVT_MENU, &MainFrame::OnViewMode, this, ID_ViewIcons);
    Bind(wxEVT_MENU, &MainFrame::OnViewMode, this, ID_ViewList);
    Bind(wxEVT_MENU, &MainFrame::OnViewMode, this, ID_ViewCompact);
    Bind(wxEVT_MENU, &MainFrame::OnAddProfile, this, ID_ProfileAdd);
    Bind(wxEVT_MENU, &MainFrame::OnDeleteProfile, this, ID_ProfileDelete);
    Bind(wxEVT_MENU, &MainFrame::OnSelectProfile, this, ID_ProfileFirst, ID_ProfileFirst + 1000);
    Bind(wxEVT_MENU, &MainFrame::OnKeyboardShortcuts, this, ID_HelpShortcuts);
    Bind(wxEVT_MENU, &MainFrame::OnAbout, this, wxID_ABOUT);

    rebuildProfileMenu();
}

int MainFrame::getArrangeIdForSortColumn(int col) const {
    const int ids[] = {
        ID_ArrangeManually, ID_ArrangeName, ID_ArrangeSize, ID_ArrangeType,
        ID_ArrangeModDate, ID_ArrangeSizeOnDisk, ID_ArrangeExtension, ID_ArrangeEmblems
    };
    return col < 0 ? ids[0] : (col <= 6 ? ids[col + 1] : ID_ArrangeName);
}

int MainFrame::getSortColumnForArrangeId(int id) const {
    if (id == ID_ArrangeManually) return -1;
    if (id == ID_ArrangeName) return 0;
    if (id == ID_ArrangeSize) return 1;
    if (id == ID_ArrangeSizeOnDisk) return 4;
    if (id == ID_ArrangeType) return 2;
    if (id == ID_ArrangeModDate) return 3;
    if (id == ID_ArrangeEmblems) return 6;
    if (id == ID_ArrangeExtension) return 5;
    return 0;
}

void MainFrame::syncArrangeMenuFromSortColumn() {
    if (GetMenuBar()) {
        GetMenuBar()->Check(getArrangeIdForSortColumn(m_list->getSortColumn()), true);
    }
}

void MainFrame::OnSelectFolder(wxCommandEvent&) {
    wxDirDialog dlg(this, "Select Folder", wxString::FromUTF8(m_list->getDir().string().c_str()));
    if (dlg.ShowModal() == wxID_OK) {
        wxScopedCharBuffer utf8 = dlg.GetPath().ToUTF8();
        if (utf8.data()) {
            navigateToDir(fs::path(utf8.data()), true);
        }
    }
}

void MainFrame::OnExit(wxCommandEvent&) {
    Close(true);
}

void MainFrame::OnClose(wxCloseEvent& evt) {
    if (m_list) {
        m_list->StopTimers();
    }
    evt.Skip();
}

void MainFrame::OnEnable(wxCommandEvent&) {
    m_list->EnableSelected(false);
}

void MainFrame::OnDisable(wxCommandEvent&) {
    m_list->DisableSelected(false);
}

void MainFrame::OnToggle(wxCommandEvent&) {
    m_list->ToggleSelected(false);
}

void MainFrame::OnViewStop(wxCommandEvent&) {
    // Stop could cancel an in-progress refresh; no async refresh yet
}

void MainFrame::OnViewReload(wxCommandEvent&) {
    m_list->refreshEntries();
    refreshProfilesForCurrentDir();
}

void MainFrame::OnViewReset(wxCommandEvent&) {
    m_list->setShowHidden(false);
    m_list->setShowBackup(false);
    m_list->setSortColumn(0);
    m_list->setSortAscending(true);
    m_list->setCompactLayout(false);
    m_list->setReversedOrder(false);
    m_list->setIconZoom(0);
    if (m_viewMode != ViewMode::List) {
        setViewMode(ViewMode::List);
    }
    m_list->applyIconSize(true);
    if (GetMenuBar()) {
        GetMenuBar()->Check(ID_ViewShowHidden, false);
        GetMenuBar()->Check(ID_ViewShowBackup, false);
        GetMenuBar()->Check(ID_ArrangeCompactLayout, false);
        GetMenuBar()->Check(ID_ArrangeReversedOrder, false);
        GetMenuBar()->Check(getArrangeIdForSortColumn(0), true);
        GetMenuBar()->Check(ID_ViewList, true);
    }
    updateCurrentProfileFromDisabled();
}

void MainFrame::OnViewShowHidden(wxCommandEvent&) {
    m_list->setShowHidden(!m_list->getShowHidden());
    if (GetMenuBar()) {
        GetMenuBar()->Check(ID_ViewShowHidden, m_list->getShowHidden());
    }
    m_list->refreshEntries();
    updateCurrentProfileFromDisabled();
}

void MainFrame::OnViewShowBackup(wxCommandEvent&) {
    m_list->setShowBackup(!m_list->getShowBackup());
    if (GetMenuBar()) {
        GetMenuBar()->Check(ID_ViewShowBackup, m_list->getShowBackup());
    }
    m_list->refreshEntries();
    updateCurrentProfileFromDisabled();
}

void MainFrame::OnArrange(wxCommandEvent& evt) {
    int id = evt.GetId();
    if (id == ID_ArrangeCompactLayout) {
        m_list->setCompactLayoutAndRefresh(!m_list->getCompactLayout());
        if (GetMenuBar()) {
            GetMenuBar()->Check(ID_ArrangeCompactLayout, m_list->getCompactLayout());
        }
        return;
    }
    if (id == ID_ArrangeReversedOrder) {
        m_list->setReversedOrderAndRefresh(!m_list->getReversedOrder());
        if (GetMenuBar()) {
            GetMenuBar()->Check(ID_ArrangeReversedOrder, m_list->getReversedOrder());
        }
        return;
    }
    int col = getSortColumnForArrangeId(id);
    m_list->setSortColumn(col);
    m_list->setSortAscending(true);
    m_list->refreshEntries();
    if (GetMenuBar()) {
        GetMenuBar()->Check(id, true);
    }
}

void MainFrame::OnZoomIn(wxCommandEvent&) { m_list->zoomIn(); }
void MainFrame::OnZoomOut(wxCommandEvent&) { m_list->zoomOut(); }
void MainFrame::OnZoomNormal(wxCommandEvent&) { m_list->zoomReset(); }

void MainFrame::OnViewMode(wxCommandEvent& evt) {
    if (m_viewModeUpdating) return;
    switch (evt.GetId()) {
        case ID_ViewIcons:
            setViewMode(ViewMode::Icons);
            break;
        case ID_ViewList:
            setViewMode(ViewMode::List);
            break;
        case ID_ViewCompact:
            setViewMode(ViewMode::Compact);
            break;
        default:
            break;
    }
}

void MainFrame::OnSelectProfile(wxCommandEvent& evt) {
    int id = evt.GetId();
    if (id < ID_ProfileFirst) return;
    int index = id - ID_ProfileFirst;
    switchToProfile(index);
}

void MainFrame::OnAddProfile(wxCommandEvent&) {
    addProfileFromCurrentDisabled();
}

void MainFrame::OnDeleteProfile(wxCommandEvent&) {
    deleteCurrentProfile();
}

void MainFrame::setViewMode(ViewMode mode) {
    if (m_viewModeUpdating) return;
    if (m_viewMode == mode) return;
    m_viewModeUpdating = true;
    m_viewMode = mode;
    m_btnList->SetValue(mode == ViewMode::List);
    m_btnIcon->SetValue(mode == ViewMode::Icons);
    m_btnCompact->SetValue(mode == ViewMode::Compact);
    m_list->applyViewMode(mode);
    if (GetMenuBar()) {
        GetMenuBar()->Check(ID_ViewIcons, mode == ViewMode::Icons);
        GetMenuBar()->Check(ID_ViewList, mode == ViewMode::List);
        GetMenuBar()->Check(ID_ViewCompact, mode == ViewMode::Compact);
    }
    m_viewModeUpdating = false;
}

// --- Profile helpers ---

fs::path MainFrame::currentProfileDir() const {
    fs::path dir = m_list->getDir();
    return dir / m_cfg.disabled_dir / "profile";
}

std::vector<std::string> MainFrame::readProfileFile(const fs::path& path) {
    std::vector<std::string> lines;
    std::ifstream in(path);
    if (!in.is_open()) {
        return lines;
    }
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty()) {
            lines.push_back(line);
        }
    }
    std::sort(lines.begin(), lines.end());
    return lines;
}

std::vector<std::string> MainFrame::currentDisabledFilesSorted() const {
    std::vector<std::string> out;
    auto entries = list_dir_entries_with_disabled(m_list->getDir(), m_cfg);
    for (const auto& e : entries) {
        if (!e.is_dir && e.state == FileState::Disabled) {
            out.push_back(e.display_name);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

void MainFrame::rebuildProfileMenu() {
    if (!m_profileMenu) return;
    int count = static_cast<int>(m_profileMenu->GetMenuItemCount());
    for (int i = count - 1; i >= 0; --i) {
        wxMenuItem* item = m_profileMenu->FindItemByPosition(i);
        if (item) {
            m_profileMenu->Delete(item);
        }
    }
    for (size_t i = 0; i < m_profiles.size(); ++i) {
        int id = ID_ProfileFirst + static_cast<int>(i);
        auto* item = m_profileMenu->AppendRadioItem(id, wxString::FromUTF8(m_profiles[i].name.c_str()));
        item->Check(static_cast<int>(i) == m_currentProfileIndex);
    }
    if (!m_profiles.empty()) {
        m_profileMenu->AppendSeparator();
    }
    m_profileMenu->Append(ID_ProfileAdd, "Add Profile");
    m_profileMenu->Append(ID_ProfileDelete, "Delete Profile");
}

void MainFrame::updateWindowTitleForProfile() {
    fs::path dir = m_list->getDir();
    wxString title = "filetoggler - " + wxString::FromUTF8(dir.string().c_str());
    if (m_currentProfileIndex >= 0 && m_currentProfileIndex < static_cast<int>(m_profiles.size())) {
        title += " [" + wxString::FromUTF8(m_profiles[m_currentProfileIndex].name.c_str()) + "]";
    }
    SetTitle(title);
}

void MainFrame::updateCurrentProfileFromDisabled() {
    std::vector<std::string> disabled = currentDisabledFilesSorted();
    m_currentProfileIndex = -1;
    for (size_t i = 0; i < m_profiles.size(); ++i) {
        if (m_profiles[i].files == disabled) {
            m_currentProfileIndex = static_cast<int>(i);
            break;
        }
    }
    rebuildProfileMenu();
    updateWindowTitleForProfile();
}

void MainFrame::refreshProfilesForCurrentDir() {
    m_profiles.clear();
    m_currentProfileIndex = -1;
    fs::path root = currentProfileDir();
    std::error_code ec;
    if (fs::exists(root, ec) && fs::is_directory(root, ec)) {
        for (const auto& de : fs::directory_iterator(root, fs::directory_options::skip_permission_denied, ec)) {
            if (ec) break;
            fs::path p = de.path();
            if (!fs::is_regular_file(p, ec)) continue;
            ProfileEntry pe;
            pe.name = p.filename().string();
            pe.files = readProfileFile(p);
            m_profiles.push_back(std::move(pe));
        }
        std::sort(m_profiles.begin(), m_profiles.end(), [](const ProfileEntry& a, const ProfileEntry& b) {
            return a.name < b.name;
        });
    }
    rebuildProfileMenu();
    updateCurrentProfileFromDisabled();
}

void MainFrame::addProfileFromCurrentDisabled() {
    std::vector<std::string> disabled = currentDisabledFilesSorted();
    fs::path root = currentProfileDir();
    std::error_code ec;
    fs::create_directories(root, ec);

    std::set<std::string> existing;
    for (const auto& p : m_profiles) existing.insert(p.name);
    int n = 1;
    std::string name;
    do {
        name = "Profile " + std::to_string(n++);
    } while (existing.count(name) > 0);

    fs::path file = root / name;
    std::ofstream out(file);
    if (!out.is_open()) return;
    for (const auto& s : disabled) {
        out << s << "\n";
    }
    out.close();

    refreshProfilesForCurrentDir();
}

void MainFrame::deleteCurrentProfile() {
    if (m_currentProfileIndex < 0 || m_currentProfileIndex >= static_cast<int>(m_profiles.size())) return;
    fs::path root = currentProfileDir();
    fs::path file = root / m_profiles[m_currentProfileIndex].name;
    std::error_code ec;
    fs::remove(file, ec);
    refreshProfilesForCurrentDir();
}

void MainFrame::switchToProfile(int index) {
    if (index < 0 || index >= static_cast<int>(m_profiles.size())) return;
    const auto& prof = m_profiles[index];
    std::set<std::string> target(prof.files.begin(), prof.files.end());

    auto entries = list_dir_entries_with_disabled(m_list->getDir(), m_cfg);
    std::string err;

    // Enable files not in target
    for (const auto& e : entries) {
        if (e.is_dir) continue;
        bool shouldBeDisabled = target.count(e.display_name) > 0;
        if (!shouldBeDisabled && e.state == FileState::Disabled) {
            enable_one(e.enabled_path, m_cfg, &err);
        }
    }

    // Disable files that should be disabled
    for (const auto& e : entries) {
        if (e.is_dir) continue;
        bool shouldBeDisabled = target.count(e.display_name) > 0;
        if (shouldBeDisabled && e.state == FileState::Enabled) {
            disable_one(e.enabled_path, m_cfg, &err);
        }
    }

    m_list->refreshEntries();
    updateCurrentProfileFromDisabled();
}

void MainFrame::OnKeyboardShortcuts(wxCommandEvent&) {
    wxString msg =
        "File Operations:\n"
        "  Enter - Enable selected files\n"
        "  Delete - Disable selected files\n"
        "  Space - Toggle selected files\n"
        "  Shift+Enter/Delete/Space - Same but select previous\n"
        "  F2 - Rename selected item\n\n"
        "View:\n"
        "  Ctrl+1 / Ctrl+2 / Ctrl+3 - Icons / List / Compact view\n"
        "  Ctrl++ / Ctrl+- / Ctrl+0 - Zoom in / out / normal\n"
        "  Ctrl+H / Ctrl+K - Show hidden / backup files\n"
        "  F5 - Reload\n\n"
        "Navigation:\n"
        "  Alt+Left - Go back\n"
        "  Alt+Right - Go forward\n"
        "  Alt+Up/Down - Switch profile\n\n"
        "Search:\n"
        "  Type alphanumeric - Find by prefix\n\n"
        "Selection:\n"
        "  Ctrl+Click - Multi-select\n"
        "  Shift+Click - Range select";
    wxMessageBox(msg, "Keyboard Shortcuts", wxOK | wxICON_INFORMATION, this);
}

void MainFrame::OnAbout(wxCommandEvent&) {
    wxMessageBox(wxString::Format("filetoggler v%s\n\nA dual-mode file toggler for quickly enabling/disabling files.", FILETOGGLER_VERSION),
                 "About filetoggler", wxOK | wxICON_INFORMATION, this);
}

void MainFrame::navigateToDir(const fs::path& dir, bool addToHistory) {
    std::error_code ec;
    fs::path target = dir;
    if (!target.is_absolute()) {
        target = fs::absolute(target, ec);
    }
    fs::path canon = fs::weakly_canonical(target, ec);
    if (!ec && !canon.empty()) {
        target = canon;
    }
    if (!fs::exists(target, ec) || !fs::is_directory(target, ec)) {
        return;
    }

    if (addToHistory) {
        if (m_dirHistory.empty() || m_dirHistory[m_dirHistoryIndex] != target) {
            if (m_dirHistoryIndex < static_cast<int>(m_dirHistory.size()) - 1) {
                m_dirHistory.erase(m_dirHistory.begin() + m_dirHistoryIndex + 1, m_dirHistory.end());
            }
            m_dirHistory.push_back(target);
            m_dirHistoryIndex = static_cast<int>(m_dirHistory.size()) - 1;
        }
    }

    m_navigating = true;
    m_dirCtrl->SetPath(wxString::FromUTF8(target.string().c_str()));
    m_navigating = false;

    m_list->setDir(target);
    refreshProfilesForCurrentDir();
}

bool MainFrame::goBack() {
    if (m_dirHistoryIndex > 0) {
        m_dirHistoryIndex--;
        navigateToDir(m_dirHistory[m_dirHistoryIndex], false);
        return true;
    }
    return false;
}

bool MainFrame::goForward() {
    if (m_dirHistoryIndex < static_cast<int>(m_dirHistory.size()) - 1) {
        m_dirHistoryIndex++;
        navigateToDir(m_dirHistory[m_dirHistoryIndex], false);
        return true;
    }
    return false;
}

void MainFrame::OnCharHook(wxKeyEvent& evt) {
    const int code = evt.GetKeyCode();
    const bool alt = evt.AltDown();
    const bool ctrl = evt.ControlDown();

    if (ctrl && !alt) {
        if (code == '=' || code == WXK_NUMPAD_ADD) {
            m_list->zoomIn();
            return;
        }
        if (code == WXK_NUMPAD_SUBTRACT) {
            m_list->zoomOut();
            return;
        }
        if (code == WXK_NUMPAD0) {
            m_list->zoomReset();
            return;
        }
    }

    if (alt && !ctrl && (code == WXK_UP || code == WXK_DOWN)) {
        if (!m_profiles.empty()) {
            int count = static_cast<int>(m_profiles.size());
            int idx = m_currentProfileIndex;
            if (idx < 0 || idx >= count) {
                idx = (code == WXK_DOWN) ? 0 : (count - 1);
            } else {
                int delta = (code == WXK_UP) ? -1 : 1;
                idx = (idx + delta + count) % count;
            }
            switchToProfile(idx);
        }
        return;
    }

    if (alt && !ctrl && code == WXK_LEFT) {
        goBack();
        return;
    }

    if (alt && !ctrl && code == WXK_RIGHT) {
        goForward();
        return;
    }

    evt.Skip();
}

void MainFrame::OnDirChanged(wxTreeEvent&) {
    if (m_navigating) {
        return;
    }
    wxScopedCharBuffer utf8 = m_dirCtrl->GetPath().ToUTF8();
    if (!utf8.data() || utf8.data()[0] == '\0') {
        return;
    }
    fs::path newDir(utf8.data());
    if (newDir == m_list->getDir()) {
        return;
    }
    navigateToDir(newDir, true);
}

void MainFrame::OnViewModeToggle(wxCommandEvent& evt) {
    if (m_viewModeUpdating) return;

    auto* btn = wxDynamicCast(evt.GetEventObject(), wxToggleButton);
    if (!btn) {
        return;
    }

    // Keep the currently active toggle button pressed (radio-group behavior).
    if (!btn->GetValue()) {
        btn->SetValue(true);
        return;
    }

    if (btn == m_btnList) {
        setViewMode(ViewMode::List);
    } else if (btn == m_btnIcon) {
        setViewMode(ViewMode::Icons);
    } else if (btn == m_btnCompact) {
        setViewMode(ViewMode::Compact);
    }
}

class App : public wxApp {
 public:
    explicit App(const Config& cfg, const std::vector<std::string>& files, const std::optional<fs::path>& open_dir = std::nullopt)
        : m_cfg(cfg), m_files(files), m_open_dir(open_dir) {}

    bool OnInit() override {
        SetExitOnFrameDelete(true);

        auto* f = new MainFrame(m_cfg, m_open_dir);
        f->Show(true);

        const auto invalid = findInvalidFilesForGui(m_files, m_cfg);
        if (!invalid.empty()) {
            wxString msg = "Invalid filenames:\n";
            for (const auto& s : invalid) {
                msg += "    " + wxString::FromUTF8(s.c_str()) + "\n";
            }
            wxMessageBox(msg, "filetoggler", wxOK | wxICON_WARNING, f);
        }

        return true;
    }

    int OnExit() override {
        return 0;
    }

 private:
    Config m_cfg;
    std::vector<std::string> m_files;
    std::optional<fs::path> m_open_dir;
};

int run_gui(const Config& cfg, const std::vector<std::string>& files, const std::optional<fs::path>& open_dir) {
    wxApp::SetInstance(new App(cfg, files, open_dir));
    int argc = 0;
    char** argv = nullptr;
    wxEntryStart(argc, argv);
    wxTheApp->CallOnInit();
    wxTheApp->OnRun();
    wxEntryCleanup();
    return 0;
}

}
