#include "gui_internal.hpp"

namespace ft::gui_detail {

void App::handle_action(Action act) {
    switch (act) {
        case ActOpenFolder:
            open_folder_dialog();
            break;
        case ActExit:
            BK_window_quit();
            break;
        case ActEnable:
            do_action_on_selected(ActEnable, false);
            break;
        case ActDisable:
            do_action_on_selected(ActDisable, false);
            break;
        case ActToggle:
            do_action_on_selected(ActToggle, false);
            break;
        case ActViewStop:
            break;
        case ActReload:
            refresh_file_view();
            update_current_profile_from_disabled();
            break;
        case ActResetView:
            reset_view();
            break;
        case ActShowHidden:
            show_hidden = !show_hidden;
            rebuild_dir_tree();
            refresh_file_view();
            rebuild_view_menu();
            break;
        case ActShowBackup:
            show_backup = !show_backup;
            refresh_file_view();
            rebuild_view_menu();
            break;
        case ActArrangeManually:
            sort_column = -1;
            refresh_file_view();
            rebuild_view_menu();
            break;
        case ActArrangeName:
            sort_column = 0;
            sort_ascending = true;
            refresh_file_view();
            rebuild_view_menu();
            break;
        case ActArrangeSize:
            sort_column = 1;
            sort_ascending = true;
            refresh_file_view();
            rebuild_view_menu();
            break;
        case ActArrangeSizeOnDisk:
            sort_column = 4;
            sort_ascending = true;
            refresh_file_view();
            rebuild_view_menu();
            break;
        case ActArrangeType:
            sort_column = 2;
            sort_ascending = true;
            refresh_file_view();
            rebuild_view_menu();
            break;
        case ActArrangeModDate:
            sort_column = 3;
            sort_ascending = true;
            refresh_file_view();
            rebuild_view_menu();
            break;
        case ActArrangeEmblems:
            sort_column = 6;
            sort_ascending = true;
            refresh_file_view();
            rebuild_view_menu();
            break;
        case ActArrangeExtension:
            sort_column = 5;
            sort_ascending = true;
            refresh_file_view();
            rebuild_view_menu();
            break;
        case ActArrangeCompact:
            compact_layout = !compact_layout;
            if (compact_layout) {
                set_view_mode(ViewMode::Compact);
            }
            rebuild_view_menu();
            break;
        case ActArrangeReversed:
            reversed_order = !reversed_order;
            refresh_file_view();
            rebuild_view_menu();
            break;
        case ActZoomIn:
            apply_zoom(1);
            break;
        case ActZoomOut:
            apply_zoom(-1);
            break;
        case ActZoomNormal:
            ui_scale = 1.0f;
            BK_set_scale(ui_scale);
            if (win) {
                BK_window_render_now(win);
            }
            break;
        case ActViewIcons:
            set_view_mode(ViewMode::Icons);
            break;
        case ActViewList:
            set_view_mode(ViewMode::List);
            break;
        case ActViewCompact:
            set_view_mode(ViewMode::Compact);
            break;
        case ActProfileAdd:
            add_profile();
            break;
        case ActProfileDelete:
            delete_current_profile();
            break;
        case ActShortcuts:
            message_window(
                "Keyboard Shortcuts",
                "File Operations:\n"
                "  Enter - Enable selected files\n"
                "  Delete - Disable selected files\n"
                "  Space - Toggle selected files\n"
                "  Shift+Enter/Delete/Space - Same but select previous\n\n"
                "Navigation:\n"
                "  Alt+Left/Right - History\n"
                "  Alt+Up - Parent / previous profile\n"
                "  Alt+Down - Open dir / next profile\n\n"
                "Search: type alphanumeric to find by prefix\n"
                "Selection: Ctrl/Shift click for multi-select");
            break;
        case ActAbout: {
            std::string msg = std::string("filetoggler v") + FILETOGGLER_VERSION +
                              "\n\nA dual-mode file toggler for quickly enabling/disabling files.\nGUI: BUI";
            message_window("About filetoggler", msg.c_str());
            break;
        }
        default:
            if (act >= ActProfileBase) {
                switch_to_profile(static_cast<int>(act - ActProfileBase));
            }
            break;
    }
}

void App::rebuild_view_menu() {
    arrange_items.clear();
    auto add_radio = [&](const char* text, Action act, bool checked) {
        BKMenuSpec s = {};
        s.text = text;
        s.checked = checked ? 1 : 0;
        s.enabled = 1;
        s.ref = reinterpret_cast<void*>(act);
        arrange_items.push_back(s);
    };
    add_radio("Manually", ActArrangeManually, sort_column < 0);
    add_radio("Name", ActArrangeName, sort_column == 0);
    add_radio("Size", ActArrangeSize, sort_column == 1);
    add_radio("Size on disk", ActArrangeSizeOnDisk, sort_column == 4);
    add_radio("Type", ActArrangeType, sort_column == 2);
    add_radio("Modification Date", ActArrangeModDate, sort_column == 3);
    add_radio("Emblems", ActArrangeEmblems, sort_column == 6);
    add_radio("Extension", ActArrangeExtension, sort_column == 5);
    {
        BKMenuSpec sep = {};
        sep.text = "-";
        sep.checked = -1;
        sep.enabled = 1;
        arrange_items.push_back(sep);
    }
    add_radio("Compact Layout", ActArrangeCompact, compact_layout);
    add_radio("Reversed Order", ActArrangeReversed, reversed_order);

    view_items.clear();
    auto add_item = [&](const char* text, const char* shortcut, Action act, int checked = -1) {
        BKMenuSpec s = {};
        s.text = text;
        s.shortcut = shortcut;
        s.checked = checked;
        s.enabled = 1;
        s.ref = reinterpret_cast<void*>(act);
        view_items.push_back(s);
    };
    add_item("Stop", nullptr, ActViewStop);
    add_item("Reload", "F5", ActReload);
    {
        BKMenuSpec sep = {};
        sep.text = "-";
        sep.checked = -1;
        sep.enabled = 1;
        view_items.push_back(sep);
    }
    add_item("Reset view to defaults", nullptr, ActResetView);
    add_item("Show hidden files", "Ctrl+H", ActShowHidden, show_hidden ? 1 : 0);
    add_item("Show backup files", "Ctrl+K", ActShowBackup, show_backup ? 1 : 0);
    {
        BKMenuSpec sep = {};
        sep.text = "-";
        sep.checked = -1;
        sep.enabled = 1;
        view_items.push_back(sep);
    }
    {
        BKMenuSpec arrange = {};
        arrange.text = "Arrange Items";
        arrange.checked = -1;
        arrange.enabled = 1;
        arrange.sub = arrange_items.data();
        arrange.nsub = static_cast<int>(arrange_items.size());
        view_items.push_back(arrange);
    }
    {
        BKMenuSpec sep = {};
        sep.text = "-";
        sep.checked = -1;
        sep.enabled = 1;
        view_items.push_back(sep);
    }
    add_item("Zoom In", "Ctrl++", ActZoomIn);
    add_item("Zoom Out", "Ctrl+-", ActZoomOut);
    add_item("Normal size", "Ctrl+0", ActZoomNormal);
    {
        BKMenuSpec sep = {};
        sep.text = "-";
        sep.checked = -1;
        sep.enabled = 1;
        view_items.push_back(sep);
    }
    add_item("Icons", "Ctrl+1", ActViewIcons, view_mode == ViewMode::Icons ? 1 : 0);
    add_item("List", "Ctrl+2", ActViewList, view_mode == ViewMode::List ? 1 : 0);
    add_item("Compact", "Ctrl+3", ActViewCompact, view_mode == ViewMode::Compact ? 1 : 0);

    BK_menubutton_set_items(menu_view, view_items.data(), static_cast<int>(view_items.size()));
}

void App::build_menus() {
    file_items.clear();
    edit_items.clear();
    help_items.clear();

    auto push = [](std::vector<BKMenuSpec>& v, const char* text, const char* shortcut, Action act) {
        BKMenuSpec s = {};
        s.text = text;
        s.shortcut = shortcut;
        s.checked = -1;
        s.enabled = 1;
        s.ref = reinterpret_cast<void*>(act);
        v.push_back(s);
    };

    push(file_items, "Select Folder...", "Ctrl+O", ActOpenFolder);
    {
        BKMenuSpec sep = {};
        sep.text = "-";
        sep.checked = -1;
        sep.enabled = 1;
        file_items.push_back(sep);
    }
    push(file_items, "Exit", "Ctrl+Q", ActExit);

    push(edit_items, "Enable", "Return", ActEnable);
    push(edit_items, "Disable", "Delete", ActDisable);
    push(edit_items, "Toggle", "Space", ActToggle);

    push(help_items, "Keyboard Shortcuts", nullptr, ActShortcuts);
    {
        BKMenuSpec sep = {};
        sep.text = "-";
        sep.checked = -1;
        sep.enabled = 1;
        help_items.push_back(sep);
    }
    push(help_items, "About", nullptr, ActAbout);

    BK_menubutton_set_items(menu_file, file_items.data(), static_cast<int>(file_items.size()));
    BK_menubutton_set_items(menu_edit, edit_items.data(), static_cast<int>(edit_items.size()));
    BK_menubutton_set_items(menu_help, help_items.data(), static_cast<int>(help_items.size()));
    rebuild_view_menu();
    rebuild_profile_menu();
}

void App::bind_hotkeys() {
    BK_bind(ctx, "ctrl+o", reinterpret_cast<void*>(ActOpenFolder));
    BK_bind(ctx, "ctrl+q", reinterpret_cast<void*>(ActExit));
    BK_bind(ctx, "f5", reinterpret_cast<void*>(ActReload));
    BK_bind(ctx, "ctrl+h", reinterpret_cast<void*>(ActShowHidden));
    BK_bind(ctx, "ctrl+k", reinterpret_cast<void*>(ActShowBackup));
    BK_bind(ctx, "ctrl+equal", reinterpret_cast<void*>(ActZoomIn));
    BK_bind(ctx, "ctrl+plus", reinterpret_cast<void*>(ActZoomIn));
    BK_bind(ctx, "ctrl+minus", reinterpret_cast<void*>(ActZoomOut));
    BK_bind(ctx, "ctrl+0", reinterpret_cast<void*>(ActZoomNormal));
    BK_bind(ctx, "ctrl+1", reinterpret_cast<void*>(ActViewIcons));
    BK_bind(ctx, "ctrl+2", reinterpret_cast<void*>(ActViewList));
    BK_bind(ctx, "ctrl+3", reinterpret_cast<void*>(ActViewCompact));
}

void App::on_timer(int id) {
    if (id == type_timer_id) {
        type_buffer.clear();
        type_timer_id = -1;
    } else if (id == rename_timer_id) {
        rename_timer_id = -1;
        // BUI starts rename via F2; delayed click-rename is approximate.
        rename_row = -1;
    }
}

void App::on_event(BKNode* node, int kind, void* ref, double a, double b) {
    (void)b;
    if (kind == BK_EV_CALL) {
        handle_action(static_cast<Action>(reinterpret_cast<intptr_t>(ref)));
        return;
    }

    if (node == btn_icons && kind == BK_EV_CHANGE && BK_get_num(btn_icons, "value") != 0) {
        set_view_mode(ViewMode::Icons);
        return;
    }
    if (node == btn_list && kind == BK_EV_CHANGE && BK_get_num(btn_list, "value") != 0) {
        set_view_mode(ViewMode::List);
        return;
    }
    if (node == btn_compact && kind == BK_EV_CHANGE && BK_get_num(btn_compact, "value") != 0) {
        set_view_mode(ViewMode::Compact);
        return;
    }

    if (node == dir_tree && kind == BK_EV_CHANGE) {
        BKTreeItem* sel = BK_tree_selected(dir_tree);
        if (sel) {
            auto it = dir_item_paths.find(sel);
            if (it != dir_item_paths.end()) {
                navigate_to(it->second, true);
            }
        }
        return;
    }

    if (node == file_view) {
        if (kind == BK_EV_CHANGE) {
            update_status_bar();
            rename_row = static_cast<int>(a);
            if (win) {
                if (rename_timer_id >= 0) {
                    BK_window_cancel_timer(win, rename_timer_id);
                }
                rename_timer_id = BK_window_timer(win, 1000);
            }
            return;
        }
        if (kind == BK_EV_ACTIVATE) {
            int idx = static_cast<int>(a);
            if (idx >= 0 && static_cast<size_t>(idx) < entries.size() && entries[idx].is_dir) {
                navigate_to(current_dir / entries[idx].display_name, true);
            } else {
                do_action_on_selected(ActToggle, false);
            }
            return;
        }
        if (kind == BK_EV_RENAME) {
            const char* edit = BK_get_str(file_view, "edit");
            if (edit) {
                rename_selected(edit);
            }
            return;
        }
        if (kind == BK_EV_KEY) {
            const char* payload = ref ? static_cast<const char*>(ref) : "";
            std::string text;
            std::string keysym;
            if (payload) {
                const char* tab = std::strchr(payload, '\t');
                if (tab) {
                    text.assign(payload, tab);
                    keysym = tab + 1;
                } else {
                    keysym = payload;
                }
            }
            int mods = static_cast<int>(a);
            bool shift = (mods & BK_SHIFT) != 0;
            bool ctrl = (mods & BK_CTRL) != 0;
            bool alt = (mods & BK_ALT) != 0;

            if (!ctrl && !alt && keysym == "Return") {
                do_action_on_selected(ActEnable, shift);
                return;
            }
            if (!ctrl && !alt && (keysym == "Delete" || keysym == "KP_Delete")) {
                do_action_on_selected(ActDisable, shift);
                return;
            }
            if (!ctrl && !alt && keysym == "space") {
                do_action_on_selected(ActToggle, shift);
                return;
            }
            if (!ctrl && !alt && keysym == "F2") {
                return;
            }
            if (alt && keysym == "Left") {
                history_back();
                return;
            }
            if (alt && keysym == "Right") {
                history_forward();
                return;
            }
            if (alt && keysym == "Up") {
                if (!profiles.empty()) {
                    int count = static_cast<int>(profiles.size());
                    int idx = current_profile_index;
                    if (idx < 0 || idx >= count) {
                        idx = 0;
                    }
                    idx = (idx - 1 + count) % count;
                    switch_to_profile(idx);
                } else {
                    go_parent();
                }
                return;
            }
            if (alt && keysym == "Down") {
                if (!profiles.empty()) {
                    int count = static_cast<int>(profiles.size());
                    int idx = current_profile_index;
                    if (idx < 0 || idx >= count) {
                        idx = 0;
                    }
                    idx = (idx + 1) % count;
                    switch_to_profile(idx);
                } else {
                    open_selected_dir();
                }
                return;
            }
            if (!ctrl && !alt && text.size() == 1) {
                unsigned char ch = static_cast<unsigned char>(text[0]);
                if (std::isalnum(ch)) {
                    type_buffer += static_cast<char>(ch);
                    jump_to_prefix(type_buffer);
                    if (win) {
                        if (type_timer_id >= 0) {
                            BK_window_cancel_timer(win, type_timer_id);
                        }
                        type_timer_id = BK_window_timer(win, 700);
                    }
                }
            }
        }
    }
}

void App::build_ui(const std::optional<fs::path>& open_dir) {
    current_dir = open_dir.value_or(fs::current_path());

    root = BK_node_new("frame");
    BK_set_num(root, "padding", 0);

    BKNode* body = BK_node_new("row");
    BK_node_add(root, body, -1);
    BK_geom_set_manager(body, BK_GEOM_PACK);
    BK_geom_set(body, "fill", 3);
    BK_geom_set(body, "expand", 1);

    dir_tree = BK_node_new("tree");
    BK_set_num(dir_tree, "selmode", 0);
    BK_node_add(body, dir_tree, -1);
    BK_geom_set_manager(dir_tree, BK_GEOM_PACK);
    BK_geom_set(dir_tree, "side", 2); // left
    BK_geom_set(dir_tree, "fill", 2);
    BK_geom_set(dir_tree, "expand", 0);
    BK_geom_set(dir_tree, "reqwidth", 260);

    right = BK_node_new("column");
    BK_node_add(body, right, -1);
    BK_geom_set_manager(right, BK_GEOM_PACK);
    BK_geom_set(right, "fill", 3);
    BK_geom_set(right, "expand", 1);

    view_row = BK_node_new("row");
    BK_node_add(right, view_row, -1);
    BK_geom_set_manager(view_row, BK_GEOM_PACK);
    BK_geom_set(view_row, "fill", 1);

    auto make_toggle = [&](const char* text) {
        BKNode* t = BK_node_new("toggle");
        BK_set_str(t, "text", text);
        BK_node_add(view_row, t, -1);
        BK_geom_set_manager(t, BK_GEOM_PACK);
        BK_geom_set(t, "padx0", 4);
        BK_geom_set(t, "pady0", 4);
        return t;
    };
    btn_icons = make_toggle("Icon");
    btn_list = make_toggle("List");
    btn_compact = make_toggle("Compact");
    BK_set_num(btn_list, "value", 1);

    file_host = BK_node_new("frame");
    BK_node_add(right, file_host, -1);
    BK_geom_set_manager(file_host, BK_GEOM_PACK);
    BK_geom_set(file_host, "fill", 3);
    BK_geom_set(file_host, "expand", 1);

    status = BK_node_new("label");
    BK_set_str(status, "text", "Ready");
    BK_node_add(right, status, -1);
    BK_geom_set_manager(status, BK_GEOM_PACK);
    BK_geom_set(status, "fill", 1);
    BK_geom_set(status, "padx0", 6);
    BK_geom_set(status, "pady0", 4);

    menubar = BK_node_new("menubar");
    auto add_menu = [&](const char* title) {
        BKNode* b = BK_node_new("menubutton");
        BK_set_str(b, "text", title);
        BK_node_add(menubar, b, -1);
        return b;
    };
    menu_file = add_menu("File");
    menu_edit = add_menu("Edit");
    menu_view = add_menu("View");
    menu_profile = add_menu("Profile");
    menu_help = add_menu("Help");

    ctx = BK_context_new(root);
    BKHost host = {};
    host.data = this;
    host.emit = [](void* data, BKNode* node, int kind, void* ref, double a, double b) {
        static_cast<App*>(data)->on_event(node, kind, ref, a, b);
    };
    BK_context_set_host(ctx, &host);
    BK_context_set_header(ctx, menubar);

    build_menus();
    bind_hotkeys();

    history.clear();
    history.push_back(current_dir);
    history_index = 0;
    rebuild_dir_tree();
    refresh_file_view();
    refresh_profiles();
}

int App::run(const std::optional<fs::path>& open_dir) {
    if (!BK_window_supported()) {
        std::fprintf(stderr, "filetoggler: no native window host (need X11/Wayland)\n");
        return 1;
    }

    build_ui(open_dir);

    win = BK_window_new(ctx, "filetoggler", 1000, 700);
    BKWindowCallbacks cb = {};
    cb.data = this;
    cb.on_timer = [](void* data, BKWindow*, int id) { static_cast<App*>(data)->on_timer(id); };
    BK_window_set_callbacks(win, &cb);
    update_title();
    BK_window_show(win);

    auto invalid = find_invalid_files(startup_files, cfg);
    if (!invalid.empty()) {
        std::string msg = "Invalid filenames:\n";
        for (const auto& s : invalid) {
            msg += "    " + s + "\n";
        }
        message_window("filetoggler", msg.c_str());
    }

    BK_window_run();

    free_message_dialogs();
    if (win) {
        BK_window_free(win);
        win = nullptr;
    }
    if (ctx) {
        BK_context_free(ctx);
        ctx = nullptr;
    }
    free_owned_file_items();
    free_owned_dir_items();
    if (root) {
        BK_node_free(root);
        root = nullptr;
    }
    return 0;
}

}  // namespace ft::gui_detail
