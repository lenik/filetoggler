#pragma once

#include "cli.hpp"
#include "core.hpp"
#include "gui.hpp"

#include <wx/dirctrl.h>
#include <wx/listctrl.h>
#include <wx/menu.h>
#include <wx/splitter.h>
#include <wx/tglbtn.h>

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace ft {

enum {
    ID_EditEnable = wxID_HIGHEST + 1,
    ID_EditDisable,
    ID_EditToggle,
    ID_ViewStop,
    ID_ViewReload,
    ID_ViewReset,
    ID_ViewShowHidden,
    ID_ViewShowBackup,
    ID_ArrangeManually,
    ID_ArrangeName,
    ID_ArrangeSize,
    ID_ArrangeSizeOnDisk,
    ID_ArrangeType,
    ID_ArrangeModDate,
    ID_ArrangeEmblems,
    ID_ArrangeExtension,
    ID_ArrangeCompactLayout,
    ID_ArrangeReversedOrder,
    ID_ViewIcons,
    ID_ViewList,
    ID_ViewCompact,
    ID_HelpShortcuts,
    ID_ProfileAdd,
    ID_ProfileDelete,
    ID_ProfileFirst,  // Must remain last: [ID_ProfileFirst, ID_ProfileFirst + 1000]
};

enum class ViewMode { Icons, List, Compact };

class MainFrame;

class FileListCtrl : public wxListCtrl {
 public:
    explicit FileListCtrl(wxWindow* parent, const Config& cfg, MainFrame* frame);
    ~FileListCtrl() override;

    void StopTimers();
    void setupImageList();
    int getIconSize() const;
    int getSmallIconSize() const;

    bool getShowHidden() const { return m_showHidden; }
    void setShowHidden(bool v) { m_showHidden = v; }
    bool getShowBackup() const { return m_showBackup; }
    void setShowBackup(bool v) { m_showBackup = v; }
    bool getCompactLayout() const { return m_compactLayout; }
    void setCompactLayout(bool v) { m_compactLayout = v; }
    bool getReversedOrder() const { return m_reversedOrder; }
    void setReversedOrder(bool v) { m_reversedOrder = v; }
    int getIconZoom() const { return m_iconZoom; }
    void setIconZoom(int z) { m_iconZoom = z; }
    int getSortColumn() const { return m_sortColumn; }
    bool getSortAscending() const { return m_sortAscending; }
    void setSortColumn(int c) { m_sortColumn = c; }
    void setSortAscending(bool a) { m_sortAscending = a; }

    void setArrangeBy(int col);
    void setReversedOrderAndRefresh(bool v);
    void setCompactLayoutAndRefresh(bool v);
    void zoomIn();
    void zoomOut();
    void zoomReset();
    void applyIconSize(bool refresh = true);
    void applyViewMode(ViewMode mode);

    static bool isBackupName(const std::string& name);

    void setupColumns();
    void updateColumnHeaders();

    void setDir(const fs::path& dir);
    fs::path getDir() const { return m_dir; }

    void refreshEntries();

    void EnableSelected(bool backward);
    void DisableSelected(bool backward);
    void ToggleSelected(bool backward);
    void startEditSelected();

    void updateStatusBar();

    const std::vector<FileEntry>& getEntries() const { return m_entries; }
    std::vector<FileEntry> getSelectedEntries();
    std::vector<std::string> getSelectedNames();
    std::string getFocusedName() const;

    void selectByName(const std::string& name, bool ensureVisible = true);
    void selectSingle(long idx, bool ensureVisible = true);

 private:
    void refreshEntriesInternal(const std::vector<std::string>& selectedNames,
                                const std::string& focusedName,
                                bool preserveScroll);
    void OnActivate(wxListEvent& evt);
    void handleDirActivation(const fs::path& dir);
    void OnCharHook(wxKeyEvent& evt);
    void OnLeftDown(wxMouseEvent& evt);
    void OnLeftDClick(wxMouseEvent& evt);
    void OnSelectionChanged(wxListEvent&);
    void OnTypeTimer(wxTimerEvent&);
    void OnColumnClick(wxListEvent& evt);
    void OnRenameTimer(wxTimerEvent&);
    void OnBeginLabelEdit(wxListEvent& evt);
    void OnEndLabelEdit(wxListEvent& evt);

    static std::string getExtension(const std::string& name);
    void sortEntries();
    void JumpToPrefix(const std::string& prefix);
    std::vector<long> GetSelectedIndices();
    void updateSingleItem(long idx, const FileEntry& e);
    void DoActionOnSelected(Action act, bool backward);

    Config m_cfg;
    MainFrame* m_frame;
    fs::path m_dir;
    std::vector<FileEntry> m_entries;

    int m_sortColumn{0};
    bool m_sortAscending{true};
    bool m_showHidden{false};
    bool m_showBackup{false};
    bool m_compactLayout{false};
    bool m_reversedOrder{false};
    int m_iconZoom{0};
    wxFont m_baseFont;

    wxTimer m_typeTimer;
    std::string m_typeBuffer;
    wxTimer m_renameTimer;
    int m_renameItemIndex{-1};
};

class MainFrame : public wxFrame {
 public:
    explicit MainFrame(const Config& cfg, const std::optional<fs::path>& open_dir = std::nullopt);

    void updateStatusBar(const wxString& text);
    void setViewMode(ViewMode mode);
    ViewMode getViewMode() const { return m_viewMode; }

    FileListCtrl* getFileList() const { return m_list; }
    wxGenericDirCtrl* getDirCtrl() const { return m_dirCtrl; }
    wxToggleButton* getIconButton() const { return m_btnIcon; }
    wxToggleButton* getListButton() const { return m_btnList; }
    wxToggleButton* getCompactButton() const { return m_btnCompact; }
    wxMenu* getProfileMenu() const { return m_profileMenu; }

    void navigateToDir(const fs::path& dir, bool addToHistory);
    bool goBack();
    bool goForward();
    int getDirHistorySize() const { return static_cast<int>(m_dirHistory.size()); }
    int getDirHistoryIndex() const { return m_dirHistoryIndex; }

    void updateCurrentProfileFromDisabled();
    void refreshProfilesForCurrentDir();
    void addProfileFromCurrentDisabled();
    void deleteCurrentProfile();
    void switchToProfile(int index);
    int getProfileCount() const { return static_cast<int>(m_profiles.size()); }
    int getCurrentProfileIndex() const { return m_currentProfileIndex; }

    void syncArrangeMenuFromSortColumn();

 private:
    void createMenuBar();
    int getArrangeIdForSortColumn(int col) const;
    int getSortColumnForArrangeId(int id) const;

    void OnSelectFolder(wxCommandEvent&);
    void OnExit(wxCommandEvent&);
    void OnClose(wxCloseEvent& evt);
    void OnEnable(wxCommandEvent&);
    void OnDisable(wxCommandEvent&);
    void OnToggle(wxCommandEvent&);
    void OnViewStop(wxCommandEvent&);
    void OnViewReload(wxCommandEvent&);
    void OnViewReset(wxCommandEvent&);
    void OnViewShowHidden(wxCommandEvent&);
    void OnViewShowBackup(wxCommandEvent&);
    void OnArrange(wxCommandEvent& evt);
    void OnZoomIn(wxCommandEvent&);
    void OnZoomOut(wxCommandEvent&);
    void OnZoomNormal(wxCommandEvent&);
    void OnViewMode(wxCommandEvent& evt);
    void OnSelectProfile(wxCommandEvent& evt);
    void OnAddProfile(wxCommandEvent&);
    void OnDeleteProfile(wxCommandEvent&);
    void OnKeyboardShortcuts(wxCommandEvent&);
    void OnAbout(wxCommandEvent&);
    void OnCharHook(wxKeyEvent& evt);
    void OnDirChanged(wxTreeEvent&);
    void OnViewModeToggle(wxCommandEvent& evt);

    fs::path currentProfileDir() const;
    static std::vector<std::string> readProfileFile(const fs::path& path);
    std::vector<std::string> currentDisabledFilesSorted() const;
    void rebuildProfileMenu();
    void updateWindowTitleForProfile();

    friend class FileListCtrl;

    Config m_cfg;

    wxSplitterWindow* m_splitter{nullptr};
    wxGenericDirCtrl* m_dirCtrl{nullptr};
    wxPanel* m_rightPanel{nullptr};
    wxToggleButton* m_btnIcon{nullptr};
    wxToggleButton* m_btnList{nullptr};
    wxToggleButton* m_btnCompact{nullptr};
    FileListCtrl* m_list{nullptr};
    ViewMode m_viewMode{ViewMode::List};
    bool m_viewModeUpdating{false};
    bool m_navigating{false};

    wxMenu* m_profileMenu{nullptr};
    struct ProfileEntry {
        std::string name;
        std::vector<std::string> files;
    };
    std::vector<ProfileEntry> m_profiles;
    int m_currentProfileIndex{-1};

    std::vector<fs::path> m_dirHistory;
    int m_dirHistoryIndex{0};
};

}
