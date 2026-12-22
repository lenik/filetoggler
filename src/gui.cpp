#include "gui.hpp"
#include "gui_internal.hpp"

#include <spawn.h>
#include <unistd.h>

extern char** environ;

namespace ft {
namespace gui_detail {

namespace {

App* g_app = nullptr;

struct MessageDialog {
    BKNode* root{nullptr};
    BKContext* ctx{nullptr};
    BKWindow* win{nullptr};
    std::string body_storage;
};

std::vector<std::unique_ptr<MessageDialog>> g_dialogs;

}  // namespace

std::string format_size(std::uintmax_t bytes) {
    const char* units[] = {"B", "KB", "MB", "GB", "TB"};
    int unit_idx = 0;
    double size = static_cast<double>(bytes);
    while (size >= 1024.0 && unit_idx < 4) {
        size /= 1024.0;
        unit_idx++;
    }
    char buf[64];
    if (unit_idx == 0) {
        snprintf(buf, sizeof(buf), "%.0f %s", size, units[unit_idx]);
    } else {
        snprintf(buf, sizeof(buf), "%.2f %s", size, units[unit_idx]);
    }
    return std::string(buf);
}

std::string format_mtime(const fs::file_time_type& mtime) {
    auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
        mtime - fs::file_time_type::clock::now() + std::chrono::system_clock::now());
    std::time_t tt = std::chrono::system_clock::to_time_t(sctp);
    char buf[64];
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", std::localtime(&tt));
    return std::string(buf);
}

bool is_backup_name(const std::string& name) {
    if (name.empty()) {
        return false;
    }
    if (name.back() == '~') {
        return true;
    }
    size_t dot = name.rfind('.');
    if (dot != std::string::npos) {
        std::string ext = name.substr(dot + 1);
        if (ext == "bak" || ext == "swp" || ext == "orig" || ext == "backup") {
            return true;
        }
    }
    return false;
}

std::string get_extension(const std::string& name) {
    size_t dot = name.rfind('.');
    if (dot == std::string::npos) {
        return "";
    }
    return name.substr(dot + 1);
}

bool relaunch_elevated() {
    const std::string cwd = fs::current_path().string();
    const char* exe = "filetoggler-gui";

    {
        const char* argv[] = {"pkexec", exe, "--chdir", cwd.c_str(), nullptr};
        pid_t pid = 0;
        if (posix_spawnp(&pid, "pkexec", nullptr, nullptr, const_cast<char**>(argv), environ) == 0) {
            return true;
        }
    }

    std::string cmd = std::string(exe) + " --chdir \"" + cwd + "\"";
    {
        const char* argv[] = {"kdesu", "-c", cmd.c_str(), nullptr};
        pid_t pid = 0;
        if (posix_spawnp(&pid, "kdesu", nullptr, nullptr, const_cast<char**>(argv), environ) == 0) {
            return true;
        }
    }
    return false;
}

std::vector<std::string> find_invalid_files(const std::vector<std::string>& files, const Config& cfg) {
    std::vector<std::string> invalid;
    std::error_code ec;
    for (const auto& f : files) {
        fs::path p = f;
        if (fs::exists(p, ec)) {
            continue;
        }
        if (fs::exists(disabled_path_for(p, cfg), ec)) {
            continue;
        }
        invalid.push_back(f);
    }
    return invalid;
}

void free_message_dialogs() {
    for (auto& dlg : g_dialogs) {
        if (!dlg) {
            continue;
        }
        if (dlg->win) {
            if (BK_window_is_open(dlg->win)) {
                BK_window_close(dlg->win);
            }
            BK_window_free(dlg->win);
            dlg->win = nullptr;
        }
        if (dlg->ctx) {
            BK_context_free(dlg->ctx);
            dlg->ctx = nullptr;
        }
        if (dlg->root) {
            BK_node_free(dlg->root);
            dlg->root = nullptr;
        }
    }
    g_dialogs.clear();
}

void message_window(const char* title, const char* body) {
    auto dlg = std::make_unique<MessageDialog>();
    dlg->body_storage = body ? body : "";
    dlg->root = BK_node_new("frame");
    BK_set_num(dlg->root, "padding", 12);

    BKNode* label = BK_node_new("label");
    BK_set_str(label, "text", dlg->body_storage.c_str());
    BK_node_add(dlg->root, label, -1);
    BK_geom_set_manager(label, BK_GEOM_PACK);
    BK_geom_set(label, "fill", 1);

    BKNode* ok = BK_node_new("button");
    BK_set_str(ok, "text", "OK");
    BK_node_add(dlg->root, ok, -1);
    BK_geom_set_manager(ok, BK_GEOM_PACK);
    BK_geom_set(ok, "pady0", 10);

    dlg->ctx = BK_context_new(dlg->root);
    MessageDialog* raw = dlg.get();
    BKHost host = {};
    host.data = raw;
    host.emit = [](void* data, BKNode* node, int kind, void*, double, double) {
        auto* d = static_cast<MessageDialog*>(data);
        if (kind == BK_EV_CLICK && node && std::strcmp(BK_node_type(node), "button") == 0 && d && d->win) {
            BK_window_close(d->win);
        }
    };
    BK_context_set_host(dlg->ctx, &host);

    dlg->win = BK_window_new(dlg->ctx, title, 520, 280);
    BK_window_show(dlg->win);
    g_dialogs.push_back(std::move(dlg));
}

}  // namespace gui_detail

int run_gui(const Config& cfg, const std::vector<std::string>& files, const std::optional<std::filesystem::path>& open_dir) {
    gui_detail::App app;
    app.cfg = cfg;
    app.startup_files = files;
    gui_detail::g_app = &app;
    int rc = app.run(open_dir);
    gui_detail::g_app = nullptr;
    return rc;
}

}  // namespace ft
