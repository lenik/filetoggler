#include "gui_internal.hpp"

#include "config.h"

#include <wx/artprov.h>
#include <wx/imaglist.h>
#include <wx/image.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace ft {

static std::string format_size(std::uintmax_t bytes) {
    const char* units[] = {"B", "KB", "MB", "GB", "TB"};
    int unit_idx = 0;
    double size = static_cast<double>(bytes);

    while (size >= 1024.0 && unit_idx < 4) {
        size /= 1024.0;
        unit_idx++;
    }

    char buf[64];
    if (unit_idx == 0) {
        snprintf(buf, sizeof(buf), "%'.0f %s", size, units[unit_idx]);
    } else {
        snprintf(buf, sizeof(buf), "%'.2f %s", size, units[unit_idx]);
    }
    return std::string(buf);
}

static wxString format_mtime(const fs::file_time_type& mtime) {
    if (mtime == fs::file_time_type{}) {
        return "";
    }
    auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
        mtime - fs::file_time_type::clock::now() + std::chrono::system_clock::now());
    std::time_t tt = std::chrono::system_clock::to_time_t(sctp);
    const char* cstr = std::ctime(&tt);
    if (!cstr) {
        return "";
    }
    wxString mtime_str = wxString::FromUTF8(cstr);
    mtime_str.Trim(true);
    mtime_str.Trim(false);
    return mtime_str;
}

static wxBitmap get_scaled_art_bitmap(const wxArtID& id, int size) {
    wxBitmap bmp = wxArtProvider::GetBitmap(id, wxART_LIST, wxSize(size, size));
    if (!bmp.IsOk()) {
        wxImage img(size, size);
        img.InitAlpha();
        return wxBitmap(img);
    }
    if (bmp.GetWidth() != size || bmp.GetHeight() != size) {
        wxImage img = bmp.ConvertToImage();
        if (img.IsOk()) {
            img.Rescale(size, size, wxIMAGE_QUALITY_HIGH);
            return wxBitmap(img);
        }
    }
    return bmp;
}

static bool relaunch_elevated(const Config&) {
    std::string exe = "filetoggler-gui";
    const std::string cwd = fs::current_path().string();

    const std::vector<std::vector<std::string>> candidates = {
        {"pkexec", exe, "--chdir", cwd},
        {"kdesu", "-c", exe + " --chdir \"" + cwd + "\""},
    };

    for (const auto& cmd : candidates) {
        wxString command;
        for (size_t i = 0; i < cmd.size(); i++) {
            if (i != 0) {
                command += " ";
            }

            wxString part = wxString::FromUTF8(cmd[i].c_str());
            if (part.Find(' ') != wxNOT_FOUND || part.Find('"') != wxNOT_FOUND) {
                part.Replace("\"", "\\\"");
                command += "\"" + part + "\"";
            } else {
                command += part;
            }
        }

        long pid = wxExecute(command, wxEXEC_ASYNC);
        if (pid != 0) {
            return true;
        }
    }

    return false;
}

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

// --- FileListCtrl ---

FileListCtrl::FileListCtrl(wxWindow* parent, const Config& cfg, MainFrame* frame)
    : wxListCtrl(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                 wxLC_REPORT | wxLC_HRULES | wxLC_VRULES | wxLC_EDIT_LABELS),
      m_cfg(cfg), m_frame(frame) {
    m_baseFont = GetFont();
    setupImageList();
    setupColumns();

    Bind(wxEVT_LIST_ITEM_ACTIVATED, &FileListCtrl::OnActivate, this);
    Bind(wxEVT_LIST_ITEM_SELECTED, &FileListCtrl::OnSelectionChanged, this);
    Bind(wxEVT_LIST_ITEM_DESELECTED, &FileListCtrl::OnSelectionChanged, this);
    // Use wxEVT_CHAR so menu accelerators (F5, Ctrl+H/K, Ctrl+1/2/3, etc.) still work.
    Bind(wxEVT_CHAR, &FileListCtrl::OnCharHook, this);
    Bind(wxEVT_LEFT_DOWN, &FileListCtrl::OnLeftDown, this);
    Bind(wxEVT_LEFT_DCLICK, &FileListCtrl::OnLeftDClick, this);
    Bind(wxEVT_LIST_COL_CLICK, &FileListCtrl::OnColumnClick, this);
    Bind(wxEVT_LIST_BEGIN_LABEL_EDIT, &FileListCtrl::OnBeginLabelEdit, this);
    Bind(wxEVT_LIST_END_LABEL_EDIT, &FileListCtrl::OnEndLabelEdit, this);

    m_typeTimer.Bind(wxEVT_TIMER, &FileListCtrl::OnTypeTimer, this);
    m_renameTimer.Bind(wxEVT_TIMER, &FileListCtrl::OnRenameTimer, this);
}

FileListCtrl::~FileListCtrl() {
    StopTimers();
}

void FileListCtrl::StopTimers() {
    m_typeTimer.Stop();
    m_renameTimer.Stop();
}

void FileListCtrl::setupImageList() {
    const long style = GetWindowStyleFlag();
    if (style & wxLC_ICON) {
        const int size = getIconSize();
        auto* normalList = new wxImageList(size, size, true, 2);
        normalList->Add(get_scaled_art_bitmap(wxART_FOLDER, size));
        normalList->Add(get_scaled_art_bitmap(wxART_NORMAL_FILE, size));
        AssignImageList(normalList, wxIMAGE_LIST_NORMAL);
    } else if (style & wxLC_LIST) {
        const int smallSize = getSmallIconSize();
        auto* smallList = new wxImageList(smallSize, smallSize, true, 2);
        smallList->Add(get_scaled_art_bitmap(wxART_FOLDER, smallSize));
        smallList->Add(get_scaled_art_bitmap(wxART_NORMAL_FILE, smallSize));
        AssignImageList(smallList, wxIMAGE_LIST_SMALL);
    } else {
        AssignImageList(nullptr, wxIMAGE_LIST_SMALL);
    }
}

int FileListCtrl::getIconSize() const {
    return std::clamp(32 + (m_iconZoom * 8), 16, 96);
}

int FileListCtrl::getSmallIconSize() const {
    return std::clamp(16 + (m_iconZoom * 4), 12, 48);
}

void FileListCtrl::setArrangeBy(int col) {
    m_sortColumn = col;
    refreshEntries();
}

void FileListCtrl::setReversedOrderAndRefresh(bool v) {
    m_reversedOrder = v;
    refreshEntries();
}

void FileListCtrl::setCompactLayoutAndRefresh(bool v) {
    m_compactLayout = v;
    refreshEntries();
}

void FileListCtrl::zoomIn() {
    if (m_iconZoom < 4) {
        m_iconZoom++;
        applyIconSize();
    }
}

void FileListCtrl::zoomOut() {
    if (m_iconZoom > -4) {
        m_iconZoom--;
        applyIconSize();
    }
}

void FileListCtrl::zoomReset() {
    m_iconZoom = 0;
    applyIconSize();
}

void FileListCtrl::applyIconSize(bool refresh) {
    m_iconZoom = std::clamp(m_iconZoom, -4, 4);

    // Adjust font size for all view modes
    int basePt = m_baseFont.GetPointSize();
    if (basePt <= 0) basePt = 10;
    double factor = 1.0 + 0.25 * static_cast<double>(m_iconZoom);
    if (factor < 0.25) factor = 0.25;
    int newPt = static_cast<int>(basePt * factor);
    if (newPt < 4) newPt = 4;
    wxFont f = m_baseFont;
    f.SetPointSize(newPt);
    SetFont(f);

    // Recreate icons for icon/compact modes
    const long style = GetWindowStyleFlag();
    if ((style & wxLC_ICON) || (style & wxLC_LIST)) {
        setupImageList();
    }
    if (refresh) {
        refreshEntries();
    }
}

void FileListCtrl::applyViewMode(ViewMode mode) {
    m_typeTimer.Stop();
    m_typeBuffer.clear();
    m_renameTimer.Stop();
    m_renameItemIndex = -1;
    if (GetEditControl()) {
        EndEditLabel(true);
    }

    auto selectedNames = getSelectedNames();
    std::string focusedName = getFocusedName();

    Freeze();

    // Clear items and columns while still in the previous view mode.
    DeleteAllItems();
    if (InReportView()) {
        DeleteAllColumns();
    }

    long baseStyle = GetWindowStyleFlag() & ~(wxLC_MASK_TYPE | wxLC_HRULES | wxLC_VRULES);
    baseStyle |= wxLC_EDIT_LABELS;

    if (mode == ViewMode::List) {
        SetWindowStyleFlag(baseStyle | wxLC_REPORT | wxLC_HRULES | wxLC_VRULES);
        setupImageList();
        setupColumns();
    } else if (mode == ViewMode::Icons) {
        SetWindowStyleFlag(baseStyle | wxLC_ICON);
        setupImageList();
    } else {
        SetWindowStyleFlag(baseStyle | wxLC_LIST);
        setupImageList();
    }

    refreshEntriesInternal(selectedNames, focusedName, false);
    Thaw();
    SetFocus();
}

bool FileListCtrl::isBackupName(const std::string& name) {
    if (name.empty()) return false;
    if (name.back() == '~') return true;
    size_t dot = name.rfind('.');
    if (dot != std::string::npos) {
        std::string ext = name.substr(dot + 1);
        if (ext == "bak" || ext == "swp" || ext == "orig" || ext == "backup") return true;
    }
    return false;
}

void FileListCtrl::setupColumns() {
    if (!InReportView()) {
        return;
    }
    DeleteAllColumns();

    InsertColumn(0, "Name", wxLIST_FORMAT_LEFT, 350);
    InsertColumn(1, "Size", wxLIST_FORMAT_RIGHT, 100);
    InsertColumn(2, "Type", wxLIST_FORMAT_LEFT, 80);
    InsertColumn(3, "Last Modified", wxLIST_FORMAT_LEFT, 180);

    updateColumnHeaders();
}

void FileListCtrl::updateColumnHeaders() {
    if (!InReportView() || GetColumnCount() < 4) {
        return;
    }
    const char* arrows[] = {"▲", "▼"};
    const char* labels[] = {"Name", "Size", "Type", "Last Modified"};
    for (int i = 0; i < 4; i++) {
        wxString header = wxString::FromUTF8(labels[i]);
        if (i == m_sortColumn) {
            header += " ";
            header += wxString::FromUTF8(arrows[m_sortAscending ? 0 : 1]);
        }
        wxListItem item;
        item.SetMask(wxLIST_MASK_TEXT);
        item.SetText(header);
        SetColumn(i, item);
    }
}

void FileListCtrl::setDir(const fs::path& dir) {
    m_typeTimer.Stop();
    m_typeBuffer.clear();
    m_renameTimer.Stop();
    m_renameItemIndex = -1;
    if (GetEditControl()) {
        EndEditLabel(true);
    }
    m_dir = dir;
    refreshEntriesInternal({}, "", false);
    updateStatusBar();
}

void FileListCtrl::refreshEntries() {
    auto selectedNames = getSelectedNames();
    std::string focusedName = getFocusedName();
    refreshEntriesInternal(selectedNames, focusedName, true);
}

void FileListCtrl::refreshEntriesInternal(const std::vector<std::string>& selectedNames,
                                          const std::string& focusedName,
                                          bool preserveScroll) {
    const long style = GetWindowStyleFlag();
    const bool isReportMode = InReportView();
    const bool isIconMode = (style & wxLC_ICON) != 0;
    const bool isListMode = (style & wxLC_LIST) != 0;

    // 1. Save scroll position (only supported in report mode)
    long topItem = -1;
    int rowHeight = 0;
    if (preserveScroll && isReportMode && GetItemCount() > 0) {
        topItem = GetTopItem();
        if (topItem >= 0 && topItem < GetItemCount()) {
            wxRect rect;
            if (GetItemRect(topItem, rect)) {
                rowHeight = rect.GetHeight();
            }
        }
    }

    m_entries = list_dir_entries_with_disabled(m_dir, m_cfg);
    if (!m_showHidden) {
        m_entries.erase(std::remove_if(m_entries.begin(), m_entries.end(),
            [](const FileEntry& e) { return !e.display_name.empty() && e.display_name[0] == '.'; }),
            m_entries.end());
    }
    if (!m_showBackup) {
        m_entries.erase(std::remove_if(m_entries.begin(), m_entries.end(),
            [](const FileEntry& e) { return isBackupName(e.display_name); }),
            m_entries.end());
    }
    sortEntries();
    if (m_reversedOrder) {
        std::reverse(m_entries.begin(), m_entries.end());
    }

    DeleteAllItems();

    if (isReportMode) {
        if (GetColumnCount() < 4) {
            setupColumns();
        } else {
            updateColumnHeaders();
        }
    }

    for (size_t i = 0; i < m_entries.size(); i++) {
        const auto& e = m_entries[i];

        wxString label;
        int imageIdx = e.is_dir ? 0 : 1;
        if (isIconMode || isListMode) {
            label = wxString::FromUTF8(e.display_name.c_str());
            InsertItem(static_cast<long>(i), label, imageIdx);
        } else {
            const char* stateIcon = (e.state == FileState::Disabled) ? "\xe2\x9c\x97 " : "\xe2\x9c\x93 ";
            const char* typeIcon = e.is_dir ? "\xf0\x9f\x93\x81 " : "\xf0\x9f\x93\x84 ";
            label = wxString::FromUTF8(stateIcon) + wxString::FromUTF8(typeIcon) + wxString::FromUTF8(e.display_name.c_str());
            long idx = InsertItem(static_cast<long>(i), label);

            // Column 1: Size
            if (e.is_dir) {
                SetItem(idx, 1, "");
            } else {
                SetItem(idx, 1, format_size(e.size));
            }
            SetItem(idx, 2, e.is_dir ? "Directory" : "File");
            SetItem(idx, 3, format_mtime(e.mtime));
        }

        long idx = static_cast<long>(i);
        if (e.state == FileState::Disabled) {
            SetItemTextColour(idx, wxColour(160, 160, 160));
        }
    }

    // 2. Restore multi-selection and focus by name
    std::set<std::string> selSet(selectedNames.begin(), selectedNames.end());
    long newFocused = -1;
    for (size_t i = 0; i < m_entries.size(); i++) {
        const std::string& name = m_entries[i].display_name;
        if (selSet.count(name) > 0) {
            SetItemState(static_cast<long>(i), wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
        }
        if (!focusedName.empty() && name == focusedName) {
            newFocused = static_cast<long>(i);
        }
    }

    if (newFocused >= 0 && newFocused < GetItemCount()) {
        SetItemState(newFocused, wxLIST_STATE_FOCUSED, wxLIST_STATE_FOCUSED);
    }

    // 3. Restore scroll position (report mode only)
    if (preserveScroll && isReportMode && GetItemCount() > 0 && topItem > 0 && rowHeight > 0) {
        EnsureVisible(0);
        ScrollList(0, static_cast<int>(topItem) * rowHeight);
    }

    updateStatusBar();
}

void FileListCtrl::EnableSelected(bool backward) {
    DoActionOnSelected(Action::Enable, backward);
}

void FileListCtrl::DisableSelected(bool backward) {
    DoActionOnSelected(Action::Disable, backward);
}

void FileListCtrl::ToggleSelected(bool backward) {
    DoActionOnSelected(Action::Toggle, backward);
}

void FileListCtrl::startEditSelected() {
    m_renameTimer.Stop();
    m_renameItemIndex = -1;
    long focus = GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_FOCUSED);
    if (focus < 0) {
        focus = GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
    }
    if (focus >= 0 && static_cast<size_t>(focus) < m_entries.size()) {
        EditLabel(focus);
    }
}

std::vector<FileEntry> FileListCtrl::getSelectedEntries() {
    std::vector<FileEntry> result;
    auto indices = GetSelectedIndices();
    for (long idx : indices) {
        if (idx >= 0 && static_cast<size_t>(idx) < m_entries.size()) {
            result.push_back(m_entries[idx]);
        }
    }
    return result;
}

std::vector<std::string> FileListCtrl::getSelectedNames() {
    std::vector<std::string> result;
    auto indices = GetSelectedIndices();
    for (long idx : indices) {
        if (idx >= 0 && static_cast<size_t>(idx) < m_entries.size()) {
            result.push_back(m_entries[idx].display_name);
        }
    }
    return result;
}

std::string FileListCtrl::getFocusedName() const {
    long focused = GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_FOCUSED);
    if (focused >= 0 && static_cast<size_t>(focused) < m_entries.size()) {
        return m_entries[focused].display_name;
    }
    return {};
}

void FileListCtrl::selectByName(const std::string& name, bool ensureVisible) {
    for (long i = 0; i < GetItemCount(); i++) {
        if (i >= 0 && static_cast<size_t>(i) < m_entries.size()) {
            const auto& e = m_entries[i];
            if (e.display_name == name) {
                selectSingle(i, ensureVisible);
                break;
            }
        }
    }
}

void FileListCtrl::OnActivate(wxListEvent& evt) {
    m_renameTimer.Stop();
    m_renameItemIndex = -1;
    long idx = evt.GetIndex();
    if (idx >= 0 && static_cast<size_t>(idx) < m_entries.size()) {
        const auto& e = m_entries[idx];
        if (e.is_dir && e.state == FileState::Enabled) {
            fs::path subdir = m_dir / e.display_name;
            handleDirActivation(subdir);
            return;
        }
    }
    ToggleSelected(false);
}

void FileListCtrl::handleDirActivation(const fs::path& dir) {
    std::error_code ec;
    if (!fs::exists(dir, ec) || !fs::is_directory(dir, ec)) {
        return;
    }
    if (m_frame) {
        m_frame->navigateToDir(dir, true);
    }
}

void FileListCtrl::OnCharHook(wxKeyEvent& evt) {
    if (GetEditControl() != nullptr) {
        evt.Skip();
        return;
    }

    const int code = evt.GetKeyCode();
    const bool shift = evt.ShiftDown();
    const bool ctrl = evt.ControlDown();
    const bool alt = evt.AltDown();

    m_renameTimer.Stop();
    m_renameItemIndex = -1;

    if (code == WXK_RETURN && !ctrl && !alt) {
        m_typeTimer.Stop();
        m_typeBuffer.clear();
        EnableSelected(shift);
        return;
    }

    if (code == WXK_DELETE && !ctrl && !alt) {
        m_typeTimer.Stop();
        m_typeBuffer.clear();
        DisableSelected(shift);
        return;
    }

    if (code == WXK_SPACE && !ctrl && !alt) {
        m_typeTimer.Stop();
        m_typeBuffer.clear();
        ToggleSelected(shift);
        return;
    }

    if (code == WXK_F2 && !ctrl && !alt) {
        m_typeTimer.Stop();
        m_typeBuffer.clear();
        startEditSelected();
        return;
    }

    // Type-to-find only for plain alphanumerics without modifiers
    if (!ctrl && !alt &&
        ((code >= '0' && code <= '9') || (code >= 'A' && code <= 'Z') || (code >= 'a' && code <= 'z'))) {
        m_typeBuffer += static_cast<char>(code);
        m_typeTimer.StartOnce(700);
        JumpToPrefix(m_typeBuffer);
        return;
    }

    // Let unhandled keys propagate so accelerators work when list has focus
    evt.Skip();
}

void FileListCtrl::OnLeftDown(wxMouseEvent& evt) {
    m_renameTimer.Stop();
    m_renameItemIndex = -1;

    if (!evt.ControlDown() && !evt.ShiftDown() && GetSelectedItemCount() == 1) {
        int flags = 0;
        long hit = HitTest(evt.GetPosition(), flags);
        if (hit >= 0 && (GetItemState(hit, wxLIST_STATE_SELECTED) & wxLIST_STATE_SELECTED) != 0) {
            m_renameItemIndex = static_cast<int>(hit);
            m_renameTimer.StartOnce(700);
        }
    }
    evt.Skip();
}

void FileListCtrl::OnLeftDClick(wxMouseEvent& evt) {
    m_renameTimer.Stop();
    m_renameItemIndex = -1;
    evt.Skip();
}

void FileListCtrl::OnSelectionChanged(wxListEvent&) {
    updateStatusBar();
}

void FileListCtrl::OnTypeTimer(wxTimerEvent&) {
    if (!IsBeingDeleted()) {
        m_typeBuffer.clear();
    }
}

void FileListCtrl::OnColumnClick(wxListEvent& evt) {
    m_renameTimer.Stop();
    m_renameItemIndex = -1;
    const int col = evt.GetColumn();
    if (col < 0) return;
    if (m_sortColumn == col) {
        m_sortAscending = !m_sortAscending;
    } else {
        m_sortColumn = col;
        m_sortAscending = true;
    }
    refreshEntries();
    if (m_frame) {
        m_frame->syncArrangeMenuFromSortColumn();
    }
}

void FileListCtrl::OnRenameTimer(wxTimerEvent&) {
    if (!IsBeingDeleted() && m_renameItemIndex >= 0 && static_cast<size_t>(m_renameItemIndex) < m_entries.size()) {
        long idx = static_cast<long>(m_renameItemIndex);
        m_renameItemIndex = -1;
        if ((GetItemState(idx, wxLIST_STATE_SELECTED) & wxLIST_STATE_SELECTED) != 0) {
            EditLabel(idx);
        }
    } else {
        m_renameItemIndex = -1;
    }
}

void FileListCtrl::OnBeginLabelEdit(wxListEvent& evt) {
    m_renameTimer.Stop();
    m_renameItemIndex = -1;
    long idx = evt.GetIndex();
    if (idx < 0 || static_cast<size_t>(idx) >= m_entries.size()) {
        evt.Veto();
        return;
    }
    wxString cleanName = wxString::FromUTF8(m_entries[idx].display_name.c_str());
    // In wxGenericListCtrl, GetEditControl() is created right after
    // wxEVT_LIST_BEGIN_LABEL_EDIT returns; set clean display name via CallAfter.
    CallAfter([this, cleanName]() {
        if (IsBeingDeleted()) return;
        wxTextCtrl* edit = GetEditControl();
        if (edit) {
            edit->SetValue(cleanName);
            edit->SelectAll();
        }
    });
}

void FileListCtrl::OnEndLabelEdit(wxListEvent& evt) {
    if (evt.IsEditCancelled()) {
        return;
    }
    long idx = evt.GetIndex();
    if (idx < 0 || static_cast<size_t>(idx) >= m_entries.size()) {
        evt.Veto();
        return;
    }
    wxScopedCharBuffer utf8 = evt.GetLabel().ToUTF8();
    std::string newName = utf8.data() ? std::string(utf8.data()) : std::string();
    if (newName.empty() || newName == m_entries[idx].display_name) {
        evt.Veto();
        return;
    }
    std::string err;
    if (!rename_one(m_entries[idx].enabled_path, newName, m_cfg, &err)) {
        evt.Veto();
        wxMessageBox(wxString::FromUTF8(err.c_str()), "Rename failed", wxOK | wxICON_WARNING, this);
        return;
    }
    // Veto raw label overwrite so formatted report labels stay consistent,
    // and refresh after wxListTextCtrlWrapper finishes unwinding.
    evt.Veto();
    CallAfter([this, newName]() {
        if (IsBeingDeleted()) return;
        refreshEntries();
        selectByName(newName, true);
        if (m_frame) {
            m_frame->updateCurrentProfileFromDisabled();
        }
    });
}

std::string FileListCtrl::getExtension(const std::string& name) {
    size_t dot = name.rfind('.');
    if (dot == std::string::npos) return "";
    return name.substr(dot + 1);
}

void FileListCtrl::sortEntries() {
    auto cmpStr = [this](const std::string& a, const std::string& b) {
        if (m_sortAscending) return a < b;
        return a > b;
    };
    auto cmpU64 = [this](std::uintmax_t a, std::uintmax_t b) {
        if (m_sortAscending) return a < b;
        return a > b;
    };
    auto cmpTime = [this](const fs::file_time_type& a, const fs::file_time_type& b) {
        if (m_sortAscending) return a < b;
        return a > b;
    };

    if (m_sortColumn >= 0) {
        std::sort(m_entries.begin(), m_entries.end(), [&](const FileEntry& a, const FileEntry& b) {
            switch (m_sortColumn) {
                case 0: return cmpStr(a.display_name, b.display_name);
                case 1: return cmpU64(a.size, b.size);
                case 2: return cmpStr(a.is_dir ? "dir" : "file", b.is_dir ? "dir" : "file");
                case 3: return cmpTime(a.mtime, b.mtime);
                case 4: return cmpU64(a.size, b.size);  // Size on disk
                case 5: return cmpStr(getExtension(a.display_name), getExtension(b.display_name));
                case 6: return cmpStr(a.is_dir ? "dir" : "file", b.is_dir ? "dir" : "file");  // Emblems
                default: return cmpStr(a.display_name, b.display_name);
            }
        });
    }
}

void FileListCtrl::JumpToPrefix(const std::string& prefix) {
    if (m_entries.empty() || prefix.empty()) {
        return;
    }

    auto ieq_prefix = [](const std::string& str, const std::string& pfx) {
        if (str.size() < pfx.size()) return false;
        for (size_t k = 0; k < pfx.size(); k++) {
            unsigned char a = static_cast<unsigned char>(str[k]);
            unsigned char b = static_cast<unsigned char>(pfx[k]);
            if (std::tolower(a) != std::tolower(b)) return false;
        }
        return true;
    };

    for (long i = 0; i < GetItemCount(); i++) {
        if (i >= 0 && static_cast<size_t>(i) < m_entries.size()) {
            if (m_entries[i].display_name.rfind(prefix, 0) == 0) {
                selectSingle(i, true);
                return;
            }
        }
    }
    for (long i = 0; i < GetItemCount(); i++) {
        if (i >= 0 && static_cast<size_t>(i) < m_entries.size()) {
            if (ieq_prefix(m_entries[i].display_name, prefix)) {
                selectSingle(i, true);
                return;
            }
        }
    }
}

std::vector<long> FileListCtrl::GetSelectedIndices() {
    std::vector<long> sel;
    long item = -1;
    for (;;) {
        item = GetNextItem(item, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
        if (item == -1) {
            break;
        }
        sel.push_back(item);
    }
    return sel;
}

void FileListCtrl::updateSingleItem(long idx, const FileEntry& e) {
    if (idx < 0 || idx >= GetItemCount()) {
        return;
    }

    const long style = GetWindowStyleFlag();
    const bool isIconMode = (style & wxLC_ICON) != 0;
    const bool isListMode = (style & wxLC_LIST) != 0;

    if (isIconMode || isListMode) {
        wxString label = wxString::FromUTF8(e.display_name.c_str());
        SetItemText(idx, label);
        SetItemImage(idx, e.is_dir ? 0 : 1);
    } else {
        const char* stateIcon = (e.state == FileState::Disabled) ? "\xe2\x9c\x97 " : "\xe2\x9c\x93 ";
        const char* typeIcon = e.is_dir ? "\xf0\x9f\x93\x81 " : "\xf0\x9f\x93\x84 ";
        wxString label = wxString::FromUTF8(stateIcon) + wxString::FromUTF8(typeIcon) + wxString::FromUTF8(e.display_name.c_str());
        SetItemText(idx, label);

        if (e.is_dir) {
            SetItem(idx, 1, "");
        } else {
            SetItem(idx, 1, format_size(e.size));
        }
        SetItem(idx, 2, e.is_dir ? "Directory" : "File");
        SetItem(idx, 3, format_mtime(e.mtime));
    }

    SetItemTextColour(idx, e.state == FileState::Disabled ? wxColour(160, 160, 160) : GetForegroundColour());
}

void FileListCtrl::selectSingle(long idx, bool ensureVisible) {
    for (long i = 0; i < GetItemCount(); i++) {
        SetItemState(i, 0, wxLIST_STATE_SELECTED);
    }

    if (idx >= 0 && idx < GetItemCount()) {
        SetItemState(idx, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);

        if (ensureVisible) {
            for (long i = 0; i < GetItemCount(); i++) {
                SetItemState(i, 0, wxLIST_STATE_FOCUSED);
            }
            SetItemState(idx, wxLIST_STATE_FOCUSED, wxLIST_STATE_FOCUSED);
            SetFocus();
            EnsureVisible(idx);
        }
    }
}

void FileListCtrl::DoActionOnSelected(Action act, bool backward) {
    auto sel = GetSelectedIndices();
    if (sel.empty()) {
        return;
    }

    long first = sel.front();
    long last = sel.back();

    std::string err;
    bool perm_error = false;
    bool any_updated = false;

    Freeze();

    for (long idx : sel) {
        if (idx < 0 || static_cast<size_t>(idx) >= m_entries.size()) {
            continue;
        }
        const auto& e = m_entries[idx];
        bool ok = false;

        try {
            switch (act) {
                case Action::Enable:
                    ok = enable_one(e.enabled_path, m_cfg, &err);
                    break;
                case Action::Disable:
                    ok = disable_one(e.enabled_path, m_cfg, &err);
                    break;
                case Action::Toggle:
                    ok = toggle_one(e.enabled_path, m_cfg, &err);
                    break;
                case Action::None:
                    ok = true;
                    break;
            }
        } catch (const fs::filesystem_error& fe) {
            if (fe.code() == std::errc::permission_denied) {
                perm_error = true;
            }
            err = fe.what();
            ok = false;
        }

        if (ok) {
            FileEntry& entry = m_entries[idx];
            entry.state = get_state(entry.enabled_path, m_cfg);
            updateSingleItem(idx, entry);
            any_updated = true;
        }

        if (!ok) {
            break;
        }
    }

    Thaw();

    if (perm_error) {
        if (relaunch_elevated(m_cfg)) {
            wxTheApp->ExitMainLoop();
            return;
        }
    }

    if (any_updated && m_frame) {
        m_frame->updateCurrentProfileFromDisabled();
    }

    long next = backward ? (first - 1) : (last + 1);
    if (next < 0) {
        next = 0;
    }
    if (next >= GetItemCount()) {
        next = GetItemCount() - 1;
    }

    selectSingle(next, true);
    updateStatusBar();
}

void FileListCtrl::updateStatusBar() {
    if (!m_frame) return;

    auto selected = getSelectedEntries();
    if (selected.empty()) {
        m_frame->updateStatusBar(wxString::Format("%zu items", m_entries.size()));
    } else if (selected.size() == 1) {
        const auto& e = selected[0];
        wxString name = wxString::FromUTF8(e.display_name.c_str());
        wxString state = (e.state == FileState::Disabled) ? " (disabled)" : "";
        if (e.is_dir) {
            m_frame->updateStatusBar(name + state + " - Directory");
        } else {
            m_frame->updateStatusBar(wxString::Format("%s%s - %s",
                name, state, wxString::FromUTF8(format_size(e.size).c_str())));
        }
    } else {
        std::uintmax_t totalSize = 0;
        int fileCount = 0;
        int dirCount = 0;
        for (const auto& e : selected) {
            if (e.is_dir) {
                dirCount++;
            } else {
                fileCount++;
                totalSize += e.size;
            }
        }
        wxString msg = wxString::Format("%d items selected", static_cast<int>(selected.size()));
        if (fileCount > 0) {
            msg += wxString::Format(" (%d files, %s)", fileCount, wxString::FromUTF8(format_size(totalSize).c_str()));
        }
        if (dirCount > 0) {
            msg += wxString::Format(" (%d dirs)", dirCount);
        }
        m_frame->updateStatusBar(msg);
    }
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
