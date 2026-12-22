#pragma once

#include "cli.hpp"
#include "core.hpp"
#include "config.h"

#include "BUI_kit.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace ft::gui_detail {

namespace fs = std::filesystem;

enum class ViewMode { Icons, List, Compact };

enum Action : intptr_t {
    ActNone = 0,
    ActOpenFolder,
    ActExit,
    ActEnable,
    ActDisable,
    ActToggle,
    ActViewStop,
    ActReload,
    ActResetView,
    ActShowHidden,
    ActShowBackup,
    ActArrangeManually,
    ActArrangeName,
    ActArrangeSize,
    ActArrangeSizeOnDisk,
    ActArrangeType,
    ActArrangeModDate,
    ActArrangeEmblems,
    ActArrangeExtension,
    ActArrangeCompact,
    ActArrangeReversed,
    ActZoomIn,
    ActZoomOut,
    ActZoomNormal,
    ActViewIcons,
    ActViewList,
    ActViewCompact,
    ActProfileAdd,
    ActProfileDelete,
    ActShortcuts,
    ActAbout,
    ActProfileBase = 1000,
};

enum TimerId {
    TimerTypeFind = 1,
    TimerRename = 2,
};

struct ProfileEntry {
    std::string name;
    std::vector<std::string> files;
};

struct DirNode {
    fs::path path;
    BKTreeItem* item{nullptr};
};

std::string format_size(std::uintmax_t bytes);
std::string format_mtime(const fs::file_time_type& mtime);
bool is_backup_name(const std::string& name);
std::string get_extension(const std::string& name);
bool relaunch_elevated();
std::vector<std::string> find_invalid_files(const std::vector<std::string>& files, const Config& cfg);
void free_message_dialogs();
void message_window(const char* title, const char* body);

struct App {
    Config cfg;
    std::vector<std::string> startup_files;

    BKContext* ctx{nullptr};
    BKWindow* win{nullptr};
    BKNode* root{nullptr};
    BKNode* menubar{nullptr};
    BKNode* menu_file{nullptr};
    BKNode* menu_edit{nullptr};
    BKNode* menu_view{nullptr};
    BKNode* menu_profile{nullptr};
    BKNode* menu_help{nullptr};
    BKNode* dir_tree{nullptr};
    BKNode* right{nullptr};
    BKNode* view_row{nullptr};
    BKNode* btn_icons{nullptr};
    BKNode* btn_list{nullptr};
    BKNode* btn_compact{nullptr};
    BKNode* file_host{nullptr};
    BKNode* file_view{nullptr};
    BKNode* status{nullptr};

    std::vector<BKTreeItem*> owned_dir_items;
    std::vector<BKTreeItem*> owned_file_items;
    std::map<BKTreeItem*, fs::path> dir_item_paths;

    fs::path current_dir;
    std::vector<fs::path> history;
    int history_index{-1};
    std::vector<FileEntry> entries;
    std::vector<std::string> selected_names;

    ViewMode view_mode{ViewMode::List};
    int sort_column{0};
    bool sort_ascending{true};
    bool show_hidden{false};
    bool show_backup{false};
    bool compact_layout{false};
    bool reversed_order{false};
    float ui_scale{1.0f};

    std::vector<ProfileEntry> profiles;
    int current_profile_index{-1};

    std::string type_buffer;
    int type_timer_id{-1};
    int rename_timer_id{-1};
    int rename_row{-1};

    std::vector<BKMenuSpec> file_items;
    std::vector<BKMenuSpec> edit_items;
    std::vector<BKMenuSpec> view_items;
    std::vector<BKMenuSpec> arrange_items;
    std::vector<BKMenuSpec> help_items;
    std::vector<BKMenuSpec> profile_items;
    std::vector<std::string> profile_labels;

    void set_status(const std::string& text) {
        if (status) {
            BK_set_str(status, "text", text.c_str());
        }
    }

    void update_title() {
        if (!win) {
            return;
        }
        std::string title = "filetoggler - " + current_dir.string();
        if (current_profile_index >= 0 && current_profile_index < static_cast<int>(profiles.size())) {
            title += " [" + profiles[current_profile_index].name + "]";
        }
        BK_window_set_title(win, title.c_str());
    }

    void free_owned_dir_items() {
        for (BKTreeItem* it : owned_dir_items) {
            BK_tree_item_free(it);
        }
        owned_dir_items.clear();
        dir_item_paths.clear();
    }

    void free_owned_file_items() {
        for (BKTreeItem* it : owned_file_items) {
            BK_tree_item_free(it);
        }
        owned_file_items.clear();
    }

    int folder_icon() const { return BK_icon_id("FILE_FOLDER"); }
    int file_icon() const { return BK_icon_id("FILE"); }
    int disabled_icon() const {
        int id = BK_icon_id("CHECKBOX_DEHLT");
        return id ? id : file_icon();
    }

    void collect_dir_children(const fs::path& dir, BKTreeItem* parent, int depth) {
        if (depth > 8) {
            return;
        }
        std::error_code ec;
        std::vector<fs::path> kids;
        for (const auto& de : fs::directory_iterator(dir, fs::directory_options::skip_permission_denied, ec)) {
            if (ec) {
                break;
            }
            if (!de.is_directory(ec)) {
                continue;
            }
            std::string name = de.path().filename().string();
            if (!show_hidden && !name.empty() && name[0] == '.') {
                continue;
            }
            kids.push_back(de.path());
        }
        std::sort(kids.begin(), kids.end());
        for (const auto& child_path : kids) {
            BKTreeItem* child = BK_tree_item_new(child_path.filename().string().c_str(), folder_icon());
            owned_dir_items.push_back(child);
            dir_item_paths[child] = child_path;
            BK_tree_item_add(parent, child);
            // Expand and fill along the path to the current directory.
            bool on_path = false;
            try {
                auto rel = fs::relative(current_dir, child_path, ec);
                on_path = !ec && (rel.empty() || *rel.begin() != "..");
                if (child_path == current_dir) {
                    on_path = true;
                }
            } catch (...) {
                on_path = false;
            }
            if (on_path || child_path == current_dir) {
                BK_tree_item_set(child, "expanded", 1);
                collect_dir_children(child_path, child, depth + 1);
            }
        }
    }

    void rebuild_dir_tree() {
        std::vector<BKTreeItem*> previous = std::move(owned_dir_items);
        owned_dir_items.clear();
        dir_item_paths.clear();

        BKTreeItem* root_item = BK_tree_item_new("/", folder_icon());
        owned_dir_items.push_back(root_item);
        dir_item_paths[root_item] = "/";
        BK_tree_item_set(root_item, "expanded", 1);
        collect_dir_children("/", root_item, 0);
        BK_tree_set_roots(dir_tree, &root_item, 1);

        for (BKTreeItem* it : previous) {
            BK_tree_item_free(it);
        }

        // Select current directory if present.
        for (auto& kv : dir_item_paths) {
            if (kv.second == current_dir) {
                BK_tree_select(dir_tree, kv.first);
                break;
            }
        }
    }

    void sort_entries() {
        auto cmp_str = [this](const std::string& a, const std::string& b) {
            return sort_ascending ? a < b : a > b;
        };
        auto cmp_u64 = [this](std::uintmax_t a, std::uintmax_t b) {
            return sort_ascending ? a < b : a > b;
        };
        auto cmp_time = [this](const fs::file_time_type& a, const fs::file_time_type& b) {
            return sort_ascending ? a < b : a > b;
        };

        if (sort_column >= 0) {
            std::sort(entries.begin(), entries.end(), [&](const FileEntry& a, const FileEntry& b) {
                switch (sort_column) {
                    case 0:
                        return cmp_str(a.display_name, b.display_name);
                    case 1:
                        return cmp_u64(a.size, b.size);
                    case 2:
                        return cmp_str(a.is_dir ? "dir" : "file", b.is_dir ? "dir" : "file");
                    case 3:
                        return cmp_time(a.mtime, b.mtime);
                    case 4:
                        return cmp_u64(a.size, b.size);
                    case 5:
                        return cmp_str(get_extension(a.display_name), get_extension(b.display_name));
                    case 6:
                        return cmp_str(a.is_dir ? "dir" : "file", b.is_dir ? "dir" : "file");
                    default:
                        return cmp_str(a.display_name, b.display_name);
                }
            });
        }
        if (reversed_order) {
            std::reverse(entries.begin(), entries.end());
        }
    }

    void load_entries() {
        entries = list_dir_entries_with_disabled(current_dir, cfg);
        if (!show_hidden) {
            entries.erase(std::remove_if(entries.begin(), entries.end(),
                                         [](const FileEntry& e) {
                                             return !e.display_name.empty() && e.display_name[0] == '.';
                                         }),
                          entries.end());
        }
        if (!show_backup) {
            entries.erase(std::remove_if(entries.begin(), entries.end(),
                                         [](const FileEntry& e) { return is_backup_name(e.display_name); }),
                          entries.end());
        }
        sort_entries();
    }

    void ensure_file_view() {
        if (file_view) {
            BK_node_remove(file_host, file_view);
            BK_node_free(file_view);
            file_view = nullptr;
            free_owned_file_items();
        }

        if (view_mode == ViewMode::List) {
            file_view = BK_node_new("tree");
            const char* headers[] = {"Name", "Size", "Type", "Last Modified"};
            BK_set_strs(file_view, "headers", headers, 4);
        } else if (view_mode == ViewMode::Icons) {
            file_view = BK_node_new("gridview");
        } else {
            file_view = BK_node_new("list");
        }
        BK_set_num(file_view, "selmode", 2);
        BK_set_num(file_view, "events", 1);
        BK_node_add(file_host, file_view, -1);
        BK_geom_set_manager(file_view, BK_GEOM_PACK);
        BK_geom_set(file_view, "fill", 3);
        BK_geom_set(file_view, "expand", 1);
        BK_node_relayout(file_host);
    }

    void restore_selection() {
        if (!file_view || selected_names.empty()) {
            return;
        }
        if (view_mode == ViewMode::List) {
            for (int i = 0; i < BK_tree_row_count(file_view); i++) {
                BKTreeItem* it = BK_tree_row(file_view, i);
                intptr_t idx = reinterpret_cast<intptr_t>(BK_tree_item_ref(it));
                if (idx >= 0 && static_cast<size_t>(idx) < entries.size()) {
                    bool want = std::find(selected_names.begin(), selected_names.end(),
                                          entries[idx].display_name) != selected_names.end();
                    BK_tree_item_set(it, "marked", want ? 1 : 0);
                    if (want && BK_tree_selected(file_view) == nullptr) {
                        BK_tree_select(file_view, it);
                    }
                }
            }
        } else {
            BK_set_num(file_view, "clearmarks", 1);
            for (size_t i = 0; i < entries.size(); i++) {
                if (std::find(selected_names.begin(), selected_names.end(), entries[i].display_name) !=
                    selected_names.end()) {
                    std::string key = "mark" + std::to_string(i);
                    BK_set_num(file_view, key.c_str(), 1);
                    BK_set_num(file_view, "value", static_cast<double>(i));
                }
            }
        }
    }

    void refresh_file_view() {
        selected_names = get_selected_names();
        load_entries();
        ensure_file_view();

        if (view_mode == ViewMode::List) {
            std::vector<BKTreeItem*> previous = std::move(owned_file_items);
            owned_file_items.clear();
            std::vector<BKTreeItem*> roots;
            roots.reserve(entries.size());
            for (size_t i = 0; i < entries.size(); i++) {
                const auto& e = entries[i];
                std::string label = e.display_name;
                if (e.state == FileState::Disabled) {
                    label = std::string("[off] ") + label;
                }
                int icon = e.is_dir ? folder_icon() : (e.state == FileState::Disabled ? disabled_icon() : file_icon());
                BKTreeItem* it = BK_tree_item_new(label.c_str(), icon);
                BK_tree_item_set_ref(it, reinterpret_cast<void*>(static_cast<intptr_t>(i)));
                std::string size = e.is_dir ? "" : format_size(e.size);
                std::string type = e.is_dir ? "Directory" : "File";
                std::string mtime = format_mtime(e.mtime);
                const char* vals[] = {size.c_str(), type.c_str(), mtime.c_str()};
                BK_tree_item_set_values(it, vals, 3);
                owned_file_items.push_back(it);
                roots.push_back(it);
            }
            BK_tree_set_roots(file_view, roots.data(), static_cast<int>(roots.size()));
            for (BKTreeItem* it : previous) {
                BK_tree_item_free(it);
            }
        } else {
            std::vector<const char*> items;
            std::vector<std::string> storage;
            storage.reserve(entries.size());
            items.reserve(entries.size());
            for (const auto& e : entries) {
                std::string label = e.display_name;
                if (e.state == FileState::Disabled) {
                    label = std::string("[off] ") + label;
                }
                storage.push_back(std::move(label));
            }
            for (const auto& s : storage) {
                items.push_back(s.c_str());
            }
            BK_set_strs(file_view, "items", items.data(), static_cast<int>(items.size()));

            std::vector<const char*> icons;
            icons.reserve(entries.size());
            for (const auto& e : entries) {
                icons.push_back(e.is_dir ? "FILE_FOLDER" : (e.state == FileState::Disabled ? "CHECKBOX_DEHLT" : "FILE"));
            }
            // Prefer "icons" if supported; fall back silently when unknown.
            BK_set_strs(file_view, "icons", icons.data(), static_cast<int>(icons.size()));
        }

        restore_selection();
        update_status_bar();
        BK_set_num(btn_icons, "value", view_mode == ViewMode::Icons ? 1 : 0);
        BK_set_num(btn_list, "value", view_mode == ViewMode::List ? 1 : 0);
        BK_set_num(btn_compact, "value", view_mode == ViewMode::Compact ? 1 : 0);
    }

    std::vector<int> get_selected_indices() const {
        std::vector<int> out;
        if (!file_view) {
            return out;
        }
        if (view_mode == ViewMode::List) {
            for (int i = 0; i < BK_tree_row_count(file_view); i++) {
                BKTreeItem* it = BK_tree_row(file_view, i);
                if (BK_tree_item_get(it, "marked") != 0 || BK_tree_selected(file_view) == it) {
                    intptr_t idx = reinterpret_cast<intptr_t>(BK_tree_item_ref(it));
                    if (idx >= 0 && static_cast<size_t>(idx) < entries.size()) {
                        out.push_back(static_cast<int>(idx));
                    }
                }
            }
            if (out.empty()) {
                BKTreeItem* sel = BK_tree_selected(file_view);
                if (sel) {
                    intptr_t idx = reinterpret_cast<intptr_t>(BK_tree_item_ref(sel));
                    if (idx >= 0 && static_cast<size_t>(idx) < entries.size()) {
                        out.push_back(static_cast<int>(idx));
                    }
                }
            }
        } else {
            bool any_mark = false;
            for (size_t i = 0; i < entries.size(); i++) {
                std::string key = "mark" + std::to_string(i);
                if (BK_get_num(file_view, key.c_str()) != 0) {
                    out.push_back(static_cast<int>(i));
                    any_mark = true;
                }
            }
            if (!any_mark) {
                int v = static_cast<int>(BK_get_num(file_view, "value"));
                if (v >= 0 && static_cast<size_t>(v) < entries.size()) {
                    out.push_back(v);
                }
            }
        }
        std::sort(out.begin(), out.end());
        out.erase(std::unique(out.begin(), out.end()), out.end());
        return out;
    }

    std::vector<std::string> get_selected_names() const {
        std::vector<std::string> names;
        for (int idx : get_selected_indices()) {
            names.push_back(entries[idx].display_name);
        }
        return names;
    }

    void select_single(int idx, bool ensure_visible) {
        if (idx < 0 || static_cast<size_t>(idx) >= entries.size() || !file_view) {
            return;
        }
        selected_names = {entries[idx].display_name};
        if (view_mode == ViewMode::List) {
            for (int i = 0; i < BK_tree_row_count(file_view); i++) {
                BKTreeItem* it = BK_tree_row(file_view, i);
                intptr_t row = reinterpret_cast<intptr_t>(BK_tree_item_ref(it));
                BK_tree_item_set(it, "marked", row == idx ? 1 : 0);
                if (row == idx) {
                    BK_tree_select(file_view, it);
                    if (ensure_visible) {
                        int rect[4];
                        BK_tree_row_rect(file_view, i, rect);
                        (void)rect;
                    }
                }
            }
        } else {
            BK_set_num(file_view, "clearmarks", 1);
            std::string key = "mark" + std::to_string(idx);
            BK_set_num(file_view, key.c_str(), 1);
            BK_set_num(file_view, "value", static_cast<double>(idx));
        }
        update_status_bar();
    }

    void select_by_name(const std::string& name) {
        for (size_t i = 0; i < entries.size(); i++) {
            if (entries[i].display_name == name) {
                select_single(static_cast<int>(i), true);
                return;
            }
        }
    }

    void update_status_bar() {
        auto sel = get_selected_indices();
        if (sel.empty()) {
            set_status(std::to_string(entries.size()) + " items");
            return;
        }
        if (sel.size() == 1) {
            const auto& e = entries[sel[0]];
            std::string state = (e.state == FileState::Disabled) ? " (disabled)" : "";
            if (e.is_dir) {
                set_status(e.display_name + state + " - Directory");
            } else {
                set_status(e.display_name + state + " - " + format_size(e.size));
            }
            return;
        }
        std::uintmax_t total = 0;
        int files = 0;
        int dirs = 0;
        for (int i : sel) {
            if (entries[i].is_dir) {
                dirs++;
            } else {
                files++;
                total += entries[i].size;
            }
        }
        std::string msg = std::to_string(sel.size()) + " items selected";
        if (files > 0) {
            msg += " (" + std::to_string(files) + " files, " + format_size(total) + ")";
        }
        if (dirs > 0) {
            msg += " (" + std::to_string(dirs) + " dirs)";
        }
        set_status(msg);
    }

    void navigate_to(const fs::path& dir, bool add_history) {
        std::error_code ec;
        fs::path resolved = fs::weakly_canonical(dir, ec);
        if (ec) {
            resolved = dir;
        }
        if (!fs::is_directory(resolved, ec)) {
            return;
        }
        if (add_history) {
            if (history_index >= 0 && history_index < static_cast<int>(history.size()) - 1) {
                history.erase(history.begin() + history_index + 1, history.end());
            }
            history.push_back(resolved);
            history_index = static_cast<int>(history.size()) - 1;
        }
        current_dir = resolved;
        rebuild_dir_tree();
        refresh_file_view();
        refresh_profiles();
        update_title();
    }

    void history_back() {
        if (history_index > 0) {
            history_index--;
            navigate_to(history[history_index], false);
        }
    }

    void history_forward() {
        if (history_index >= 0 && history_index < static_cast<int>(history.size()) - 1) {
            history_index++;
            navigate_to(history[history_index], false);
        }
    }

    void go_parent() {
        if (current_dir.has_parent_path() && current_dir != current_dir.root_path()) {
            navigate_to(current_dir.parent_path(), true);
        }
    }

    void open_selected_dir() {
        auto sel = get_selected_indices();
        if (sel.empty()) {
            return;
        }
        const auto& e = entries[sel[0]];
        if (e.is_dir) {
            navigate_to(current_dir / e.display_name, true);
        }
    }

    void do_action_on_selected(Action act_kind, bool backward) {
        auto sel = get_selected_indices();
        if (sel.empty()) {
            return;
        }
        int first = sel.front();
        int last = sel.back();
        std::string err;
        bool perm_error = false;

        for (int idx : sel) {
            const auto& e = entries[idx];
            bool ok = false;
            try {
                switch (act_kind) {
                    case ActEnable:
                        ok = enable_one(e.enabled_path, cfg, &err);
                        break;
                    case ActDisable:
                        ok = disable_one(e.enabled_path, cfg, &err);
                        break;
                    case ActToggle:
                        ok = toggle_one(e.enabled_path, cfg, &err);
                        break;
                    default:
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
            if (!ok) {
                break;
            }
        }

        if (perm_error) {
            if (relaunch_elevated()) {
                BK_window_quit();
                return;
            }
            message_window("Permission denied", err.c_str());
        }

        refresh_file_view();
        update_current_profile_from_disabled();

        int next = backward ? first - 1 : last + 1;
        if (next < 0) {
            next = 0;
        }
        if (next >= static_cast<int>(entries.size())) {
            next = static_cast<int>(entries.size()) - 1;
        }
        if (next >= 0) {
            select_single(next, true);
        }
    }

    void jump_to_prefix(const std::string& prefix) {
        if (prefix.empty() || entries.empty()) {
            return;
        }
        for (size_t i = 0; i < entries.size(); i++) {
            if (entries[i].display_name.rfind(prefix, 0) == 0) {
                select_single(static_cast<int>(i), true);
                return;
            }
        }
    }

    void rename_selected(const std::string& new_name) {
        auto sel = get_selected_indices();
        if (sel.size() != 1 || new_name.empty()) {
            return;
        }
        const auto& e = entries[sel[0]];
        if (new_name == e.display_name) {
            return;
        }
        std::string err;
        if (!rename_one(e.enabled_path, new_name, cfg, &err)) {
            message_window("Rename failed", err.c_str());
            return;
        }
        refresh_file_view();
        select_by_name(new_name);
        update_current_profile_from_disabled();
    }

    fs::path profile_dir() const { return current_dir / cfg.disabled_dir / "profile"; }

    static std::vector<std::string> read_profile_file(const fs::path& path) {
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

    std::vector<std::string> current_disabled_sorted() const {
        std::vector<std::string> out;
        auto all = list_dir_entries_with_disabled(current_dir, cfg);
        for (const auto& e : all) {
            if (!e.is_dir && e.state == FileState::Disabled) {
                out.push_back(e.display_name);
            }
        }
        std::sort(out.begin(), out.end());
        return out;
    }

    void rebuild_profile_menu() {
        profile_items.clear();
        profile_labels.clear();
        profile_labels.reserve(profiles.size() + 2);
        for (size_t i = 0; i < profiles.size(); i++) {
            profile_labels.push_back(profiles[i].name);
            BKMenuSpec spec = {};
            spec.text = profile_labels.back().c_str();
            spec.checked = (static_cast<int>(i) == current_profile_index) ? 1 : 0;
            spec.enabled = 1;
            spec.ref = reinterpret_cast<void*>(ActProfileBase + static_cast<intptr_t>(i));
            profile_items.push_back(spec);
        }
        if (!profiles.empty()) {
            BKMenuSpec sep = {};
            sep.text = "-";
            sep.checked = -1;
            sep.enabled = 1;
            profile_items.push_back(sep);
        }
        {
            BKMenuSpec add = {};
            add.text = "Add Profile";
            add.checked = -1;
            add.enabled = 1;
            add.ref = reinterpret_cast<void*>(ActProfileAdd);
            profile_items.push_back(add);
        }
        {
            BKMenuSpec del = {};
            del.text = "Delete Profile";
            del.checked = -1;
            del.enabled = 1;
            del.ref = reinterpret_cast<void*>(ActProfileDelete);
            profile_items.push_back(del);
        }
        BK_menubutton_set_items(menu_profile, profile_items.data(), static_cast<int>(profile_items.size()));
    }

    void update_current_profile_from_disabled() {
        auto disabled = current_disabled_sorted();
        current_profile_index = -1;
        for (size_t i = 0; i < profiles.size(); i++) {
            if (profiles[i].files == disabled) {
                current_profile_index = static_cast<int>(i);
                break;
            }
        }
        rebuild_profile_menu();
        update_title();
    }

    void refresh_profiles() {
        profiles.clear();
        current_profile_index = -1;
        fs::path root = profile_dir();
        std::error_code ec;
        if (fs::exists(root, ec) && fs::is_directory(root, ec)) {
            for (const auto& de : fs::directory_iterator(root, fs::directory_options::skip_permission_denied, ec)) {
                if (ec) {
                    break;
                }
                if (!de.is_regular_file(ec)) {
                    continue;
                }
                ProfileEntry pe;
                pe.name = de.path().filename().string();
                pe.files = read_profile_file(de.path());
                profiles.push_back(std::move(pe));
            }
            std::sort(profiles.begin(), profiles.end(),
                      [](const ProfileEntry& a, const ProfileEntry& b) { return a.name < b.name; });
        }
        rebuild_profile_menu();
        update_current_profile_from_disabled();
    }

    void add_profile() {
        auto disabled = current_disabled_sorted();
        if (disabled.empty()) {
            return;
        }
        fs::path root = profile_dir();
        std::error_code ec;
        fs::create_directories(root, ec);
        std::set<std::string> existing;
        for (const auto& p : profiles) {
            existing.insert(p.name);
        }
        int n = 1;
        std::string name;
        do {
            name = "Profile " + std::to_string(n++);
        } while (existing.count(name) > 0);
        std::ofstream out(root / name);
        if (!out.is_open()) {
            return;
        }
        for (const auto& s : disabled) {
            out << s << "\n";
        }
        refresh_profiles();
    }

    void delete_current_profile() {
        if (current_profile_index < 0 || current_profile_index >= static_cast<int>(profiles.size())) {
            return;
        }
        std::error_code ec;
        fs::remove(profile_dir() / profiles[current_profile_index].name, ec);
        refresh_profiles();
    }

    void switch_to_profile(int index) {
        if (index < 0 || index >= static_cast<int>(profiles.size())) {
            return;
        }
        const auto& prof = profiles[index];
        std::set<std::string> target(prof.files.begin(), prof.files.end());
        auto all = list_dir_entries_with_disabled(current_dir, cfg);
        std::string err;
        for (const auto& e : all) {
            if (e.is_dir) {
                continue;
            }
            bool should = target.count(e.display_name) > 0;
            if (!should && e.state == FileState::Disabled) {
                enable_one(e.enabled_path, cfg, &err);
            }
        }
        for (const auto& e : all) {
            if (e.is_dir) {
                continue;
            }
            bool should = target.count(e.display_name) > 0;
            if (should && e.state == FileState::Enabled) {
                disable_one(e.enabled_path, cfg, &err);
            }
        }
        refresh_file_view();
        update_current_profile_from_disabled();
    }

    void set_view_mode(ViewMode mode) {
        if (view_mode == mode) {
            return;
        }
        view_mode = mode;
        refresh_file_view();
        rebuild_view_menu();
    }

    void open_folder_dialog() {
        char** paths = nullptr;
        int n = BK_file_dialog("Select Folder", 2, current_dir.string().c_str(), "", nullptr, 0, 0, &paths);
        if (n > 0 && paths && paths[0]) {
            navigate_to(fs::path(paths[0]), true);
        }
        if (paths) {
            BK_file_dialog_free(paths);
        }
    }

    void reset_view() {
        show_hidden = false;
        show_backup = false;
        sort_column = 0;
        sort_ascending = true;
        compact_layout = false;
        reversed_order = false;
        ui_scale = 1.0f;
        BK_set_scale(ui_scale);
        view_mode = ViewMode::List;
        refresh_file_view();
        rebuild_view_menu();
        update_current_profile_from_disabled();
    }

    void apply_zoom(int delta) {
        ui_scale += 0.125f * static_cast<float>(delta);
        if (ui_scale < 0.5f) {
            ui_scale = 0.5f;
        }
        if (ui_scale > 2.5f) {
            ui_scale = 2.5f;
        }
        BK_set_scale(ui_scale);
        if (win) {
            BK_window_render_now(win);
        }
    }

    void handle_action(Action act);
    void rebuild_view_menu();
    void build_menus();
    void bind_hotkeys();
    void on_timer(int id);
    void on_event(BKNode* node, int kind, void* ref, double a, double b);
    void build_ui(const std::optional<fs::path>& open_dir);
    int run(const std::optional<fs::path>& open_dir);
};

}  // namespace ft::gui_detail
