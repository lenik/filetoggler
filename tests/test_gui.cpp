#include "../src/gui_internal.hpp"

#include <wx/app.h>
#include <wx/event.h>
#include <wx/textctrl.h>

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <string>
#include <vector>

#include <unistd.h>

namespace fs = std::filesystem;

static int g_assert_failures = 0;

static void strict_wx_assert_handler(const wxString& file,
                                     int line,
                                     const wxString& func,
                                     const wxString& cond,
                                     const wxString& msg) {
    g_assert_failures++;
    std::cerr << "WX ASSERT FAILED at " << file.ToUTF8() << ":" << line
              << " in " << func.ToUTF8() << " (" << cond.ToUTF8() << "): "
              << msg.ToUTF8() << "\n";
    std::abort();
}

static fs::path makeTempDir() {
    fs::path base = fs::temp_directory_path();
    for (int i = 0; i < 1000; i++) {
        fs::path p = base / ("filetoggler_gui_test_" + std::to_string(::getpid()) + "_" + std::to_string(i));
        std::error_code ec;
        if (fs::create_directory(p, ec)) {
            return p;
        }
    }
    throw std::runtime_error("failed to create temp dir");
}

static void writeFile(const fs::path& p, const std::string& content) {
    fs::create_directories(p.parent_path());
    std::ofstream f(p);
    f << content;
}

static void sendMenu(wxFrame* frame, int id) {
    wxCommandEvent evt(wxEVT_MENU, id);
    frame->GetEventHandler()->ProcessEvent(evt);
    wxTheApp->Yield(true);
}

static void clickToggleButton(wxToggleButton* btn, bool newState) {
    btn->SetValue(newState);
    wxCommandEvent evt(wxEVT_TOGGLEBUTTON, btn->GetId());
    evt.SetEventObject(btn);
    evt.SetInt(newState ? 1 : 0);
    btn->GetEventHandler()->ProcessEvent(evt);
    wxTheApp->Yield(true);
}

class GuiTestApp : public wxApp {
 public:
    bool OnInit() override {
        wxSetAssertHandler(strict_wx_assert_handler);
        return true;
    }

    int OnRun() override {
        fs::path tmp = makeTempDir();
        try {
            runAllTests(tmp);
        } catch (...) {
            fs::remove_all(tmp);
            throw;
        }
        fs::remove_all(tmp);
        return 0;
    }

 private:
    void runAllTests(const fs::path& tmp) {
        writeFile(tmp / "alpha.txt", "a");
        writeFile(tmp / "beta.log", "bbbbbbbbbb");
        writeFile(tmp / "gamma.md", "gg");
        writeFile(tmp / "中文文件.txt", "utf8");
        writeFile(tmp / ".hidden_file", "secret");
        writeFile(tmp / "backup.txt~", "bak1");
        writeFile(tmp / "old.bak", "bak2");
        writeFile(tmp / ".disable.d" / "disabled.txt", "off");
        writeFile(tmp / "sub" / "nested.txt", "inside");

        ft::Config cfg;
        auto* frame = new ft::MainFrame(cfg, tmp);
        frame->Show(true);
        wxTheApp->Yield(true);

        auto* list = frame->getFileList();
        assert(list != nullptr);

        // 1. Initial List view state: 6 visible items (alpha, beta, disabled, gamma, sub, 中文文件)
        // hidden (.hidden_file) and backups (backup.txt~, old.bak) excluded by default.
        assert(frame->getViewMode() == ft::ViewMode::List);
        assert(list->GetItemCount() == 6);
        assert(list->GetColumnCount() == 4);
        assert(frame->getListButton()->GetValue());
        assert(!frame->getIconButton()->GetValue());
        assert(!frame->getCompactButton()->GetValue());
        assert(frame->GetMenuBar()->IsChecked(ft::ID_ViewList));

        // 2. Test View Mode switching in all transitions via Menu (Ctrl+1/2/3)
        const std::vector<std::pair<int, ft::ViewMode>> modeSeq = {
            {ft::ID_ViewIcons, ft::ViewMode::Icons},
            {ft::ID_ViewCompact, ft::ViewMode::Compact},
            {ft::ID_ViewIcons, ft::ViewMode::Icons},
            {ft::ID_ViewList, ft::ViewMode::List},
            {ft::ID_ViewCompact, ft::ViewMode::Compact},
            {ft::ID_ViewList, ft::ViewMode::List},
        };
        for (const auto& [menuId, expectedMode] : modeSeq) {
            sendMenu(frame, menuId);
            assert(frame->getViewMode() == expectedMode);
            assert(list->GetItemCount() == 6);
            assert(frame->getIconButton()->GetValue() == (expectedMode == ft::ViewMode::Icons));
            assert(frame->getListButton()->GetValue() == (expectedMode == ft::ViewMode::List));
            assert(frame->getCompactButton()->GetValue() == (expectedMode == ft::ViewMode::Compact));
            assert(frame->GetMenuBar()->IsChecked(menuId));
            if (expectedMode == ft::ViewMode::List) {
                assert(list->GetColumnCount() == 4);
            } else {
                assert(list->GetColumnCount() <= 1);
            }
        }

        // 3. Test Toggle Buttons including clicking the already-active button
        clickToggleButton(frame->getListButton(), false);
        assert(frame->getViewMode() == ft::ViewMode::List);
        assert(frame->getListButton()->GetValue());  // Must stay pressed!

        clickToggleButton(frame->getIconButton(), true);
        assert(frame->getViewMode() == ft::ViewMode::Icons);
        assert(frame->getIconButton()->GetValue());
        assert(!frame->getListButton()->GetValue());

        clickToggleButton(frame->getCompactButton(), true);
        assert(frame->getViewMode() == ft::ViewMode::Compact);
        assert(frame->getCompactButton()->GetValue());
        assert(!frame->getIconButton()->GetValue());

        clickToggleButton(frame->getListButton(), true);
        assert(frame->getViewMode() == ft::ViewMode::List);

        // 4. In EVERY view mode, test ALL Arrange options, Zoom (-4..+4), Hidden/Backup, Reload, Toggle
        const std::vector<int> arrangeIds = {
            ft::ID_ArrangeManually,
            ft::ID_ArrangeName,
            ft::ID_ArrangeSize,
            ft::ID_ArrangeSizeOnDisk,
            ft::ID_ArrangeType,
            ft::ID_ArrangeModDate,
            ft::ID_ArrangeEmblems,
            ft::ID_ArrangeExtension,
            ft::ID_ArrangeCompactLayout,
            ft::ID_ArrangeCompactLayout,
            ft::ID_ArrangeReversedOrder,
            ft::ID_ArrangeReversedOrder,
        };

        for (ft::ViewMode mode : {ft::ViewMode::List, ft::ViewMode::Icons, ft::ViewMode::Compact}) {
            frame->setViewMode(mode);
            wxTheApp->Yield(true);

            // All arrange options must work without assertion
            for (int aid : arrangeIds) {
                sendMenu(frame, aid);
                assert(list->GetItemCount() == 6);
            }
            sendMenu(frame, ft::ID_ArrangeName);

            // Zoom across full range -4..+4 and back to 0
            for (int z = 0; z < 6; z++) {
                sendMenu(frame, wxID_ZOOM_IN);
            }
            assert(list->getIconZoom() == 4);
            for (int z = 0; z < 10; z++) {
                sendMenu(frame, wxID_ZOOM_OUT);
            }
            assert(list->getIconZoom() == -4);
            sendMenu(frame, wxID_ZOOM_100);
            assert(list->getIconZoom() == 0);

            // Hidden & backup filters
            sendMenu(frame, ft::ID_ViewShowHidden);
            assert(list->getShowHidden());
            assert(list->GetItemCount() == 7);
            sendMenu(frame, ft::ID_ViewShowBackup);
            assert(list->getShowBackup());
            assert(list->GetItemCount() == 9);
            sendMenu(frame, ft::ID_ViewShowHidden);
            sendMenu(frame, ft::ID_ViewShowBackup);
            assert(list->GetItemCount() == 6);

            // Reload
            sendMenu(frame, wxID_REFRESH);
            assert(list->GetItemCount() == 6);

            // Multi-select preservation across refreshEntries()
            list->selectSingle(0, false);
            list->SetItemState(2, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
            auto beforeSel = list->getSelectedNames();
            assert(beforeSel.size() == 2);
            list->refreshEntries();
            auto afterSel = list->getSelectedNames();
            assert(afterSel == beforeSel);

            // Toggle selected file and restore it
            list->selectByName("alpha.txt", true);
            assert(ft::get_state(tmp / "alpha.txt", cfg) == ft::FileState::Enabled);
            sendMenu(frame, ft::ID_EditDisable);
            assert(ft::get_state(tmp / "alpha.txt", cfg) == ft::FileState::Disabled);
            list->selectByName("alpha.txt", true);
            sendMenu(frame, ft::ID_EditEnable);
            assert(ft::get_state(tmp / "alpha.txt", cfg) == ft::FileState::Enabled);
            list->selectByName("alpha.txt", true);
            sendMenu(frame, ft::ID_EditToggle);
            assert(ft::get_state(tmp / "alpha.txt", cfg) == ft::FileState::Disabled);
            list->selectByName("alpha.txt", true);
            sendMenu(frame, ft::ID_EditToggle);
            assert(ft::get_state(tmp / "alpha.txt", cfg) == ft::FileState::Enabled);
        }

        // 5. Test View Reset
        frame->setViewMode(ft::ViewMode::Icons);
        sendMenu(frame, ft::ID_ViewShowHidden);
        sendMenu(frame, wxID_ZOOM_IN);
        sendMenu(frame, ft::ID_ViewReset);
        assert(frame->getViewMode() == ft::ViewMode::List);
        assert(!list->getShowHidden());
        assert(!list->getShowBackup());
        assert(list->getIconZoom() == 0);
        assert(list->getSortColumn() == 0);
        assert(list->getSortAscending());
        assert(!list->getReversedOrder());

        // 6. Test Profiles (3 profiles to verify NO ID_ProfileFirst / Add / Delete collision!)
        // Profile 1: disabled.txt disabled (initial state)
        sendMenu(frame, ft::ID_ProfileAdd);
        assert(frame->getProfileCount() == 1);
        assert(frame->getCurrentProfileIndex() == 0);
        // Verify .disable.d/profile is NOT shown in file list!
        list->refreshEntries();
        assert(list->GetItemCount() == 6);
        for (const auto& e : list->getEntries()) {
            assert(e.display_name != "profile");
        }

        // Profile 2: alpha.txt + disabled.txt disabled
        list->selectByName("alpha.txt", true);
        sendMenu(frame, ft::ID_EditDisable);
        assert(frame->getCurrentProfileIndex() == -1);  // Title/profile updated immediately!
        sendMenu(frame, ft::ID_ProfileAdd);
        assert(frame->getProfileCount() == 2);
        assert(frame->getCurrentProfileIndex() == 1);

        // Profile 3: beta.log + alpha.txt + disabled.txt disabled
        list->selectByName("beta.log", true);
        sendMenu(frame, ft::ID_EditDisable);
        sendMenu(frame, ft::ID_ProfileAdd);
        assert(frame->getProfileCount() == 3);
        assert(frame->getCurrentProfileIndex() == 2);

        // Switch via menu IDs (previously collided with ID_ProfileAdd/ID_ProfileDelete!)
        sendMenu(frame, ft::ID_ProfileFirst + 0);
        assert(frame->getCurrentProfileIndex() == 0);
        assert(ft::get_state(tmp / "alpha.txt", cfg) == ft::FileState::Enabled);
        assert(ft::get_state(tmp / "beta.log", cfg) == ft::FileState::Enabled);
        assert(ft::get_state(tmp / "disabled.txt", cfg) == ft::FileState::Disabled);

        sendMenu(frame, ft::ID_ProfileFirst + 2);
        assert(frame->getCurrentProfileIndex() == 2);
        assert(ft::get_state(tmp / "alpha.txt", cfg) == ft::FileState::Disabled);
        assert(ft::get_state(tmp / "beta.log", cfg) == ft::FileState::Disabled);
        assert(ft::get_state(tmp / "disabled.txt", cfg) == ft::FileState::Disabled);

        sendMenu(frame, ft::ID_ProfileFirst + 1);
        assert(frame->getCurrentProfileIndex() == 1);
        assert(ft::get_state(tmp / "alpha.txt", cfg) == ft::FileState::Disabled);
        assert(ft::get_state(tmp / "beta.log", cfg) == ft::FileState::Enabled);
        assert(frame->GetTitle().Find("[Profile 2]") != wxNOT_FOUND);

        // Delete Profile 2 via menu
        sendMenu(frame, ft::ID_ProfileDelete);
        assert(frame->getProfileCount() == 2);

        // 7. Test Directory Navigation & Back/Forward History (Alt+Left / Alt+Right)
        assert(frame->getDirHistorySize() == 1);
        assert(frame->getDirHistoryIndex() == 0);

        frame->navigateToDir(tmp / "sub", true);
        wxTheApp->Yield(true);
        assert(list->getDir() == fs::weakly_canonical(tmp / "sub"));
        assert(list->GetItemCount() == 1);
        assert(frame->getDirHistorySize() == 2);
        assert(frame->getDirHistoryIndex() == 1);

        assert(frame->goBack());
        wxTheApp->Yield(true);
        assert(list->getDir() == fs::weakly_canonical(tmp));
        assert(frame->getDirHistorySize() == 2);  // Must NOT be clobbered by OnDirChanged!
        assert(frame->getDirHistoryIndex() == 0);

        assert(frame->goForward());
        wxTheApp->Yield(true);
        assert(list->getDir() == fs::weakly_canonical(tmp / "sub"));
        assert(frame->getDirHistorySize() == 2);
        assert(frame->getDirHistoryIndex() == 1);

        assert(frame->goBack());
        wxTheApp->Yield(true);

        // 8. Test Inline Label Edit (F2) clean display name & cancel preservation
        list->selectByName("gamma.md", true);
        long gammaIdx = list->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
        assert(gammaIdx >= 0);
        wxString origLabel = list->GetItemText(gammaIdx);
        list->startEditSelected();
        wxTheApp->Yield(true);
        wxTextCtrl* editCtrl = list->GetEditControl();
        if (editCtrl) {
            assert(editCtrl->GetValue() == "gamma.md");
            list->EndEditLabel(true);
            wxTheApp->Yield(true);
        }
        assert(list->GetItemText(gammaIdx) == origLabel);

        // 9. Test UTF-8 status bar update
        list->selectByName("中文文件.txt", true);
        wxTheApp->Yield(true);
        assert(frame->GetStatusBar()->GetStatusText().Find(wxString::FromUTF8("中文文件.txt")) != wxNOT_FOUND);

        // 10. Clean close
        frame->Close(true);
        wxTheApp->Yield(true);

        // 11. Test opening with a relative directory path
        fs::path oldCwd = fs::current_path();
        fs::current_path(tmp);
        auto* frameRel = new ft::MainFrame(cfg, fs::path("sub"));
        frameRel->Show(true);
        wxTheApp->Yield(true);
        assert(frameRel->getFileList()->getDir() == fs::weakly_canonical(tmp / "sub"));
        assert(frameRel->getFileList()->GetItemCount() == 1);
        frameRel->Close(true);
        wxTheApp->Yield(true);
        fs::current_path(oldCwd);

        assert(g_assert_failures == 0);
        std::cout << "ALL GUI INTEGRATION TESTS PASSED!\n";
    }
};

wxIMPLEMENT_APP_NO_MAIN(GuiTestApp);

int main(int argc, char** argv) {
    return wxEntry(argc, argv);
}
