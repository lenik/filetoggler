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

}
