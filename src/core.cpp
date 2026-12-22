#include "core.hpp"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <system_error>
#include <unordered_map>

namespace fs = std::filesystem;

namespace ft {

static void log_line(const Config& cfg, std::string_view msg) {
    if (cfg.verbosity == Verbosity::Quiet) {
        return;
    }
    std::cerr << msg << "\n";
}

std::string decorate_disabled_name(std::string_view original, const Config& cfg) {
    std::string out;
    out.reserve(cfg.disabled_prefix.size() + original.size() + cfg.disabled_suffix.size());
    out.append(cfg.disabled_prefix);
    out.append(original);
    out.append(cfg.disabled_suffix);
    return out;
}

std::optional<std::string> undecorate_disabled_name(std::string_view decorated, const Config& cfg) {
    if (decorated.size() < cfg.disabled_prefix.size() + cfg.disabled_suffix.size()) {
        return std::nullopt;
    }

    if (!cfg.disabled_prefix.empty()) {
        if (!decorated.starts_with(cfg.disabled_prefix)) {
            return std::nullopt;
        }
    }

    if (!cfg.disabled_suffix.empty()) {
        if (!decorated.ends_with(cfg.disabled_suffix)) {
            return std::nullopt;
        }
    }

    const size_t start = cfg.disabled_prefix.size();
    const size_t end = decorated.size() - cfg.disabled_suffix.size();
    if (end < start) {
        return std::nullopt;
    }

    return std::string(decorated.substr(start, end - start));
}

static fs::path strip_trailing_slashes(const fs::path& p) {
    std::string s = p.string();
    while (s.size() > 1 && s.back() == '/') {
        s.pop_back();
    }
    return fs::path(s);
}

static std::vector<fs::path> split_components(const fs::path& p, bool skip_dot) {
    std::vector<fs::path> comps;
    for (const auto& part : p) {
        if (part.empty()) {
            continue;
        }
        if (skip_dot && part == ".") {
            continue;
        }
        comps.push_back(part);
    }
    return comps;
}

static fs::path join_components(const std::vector<fs::path>& comps, size_t count) {
    fs::path out;
    for (size_t i = 0; i < count; i++) {
        out /= comps[i];
    }
    return out;
}

fs::path normalize_enabled_path(const fs::path& path, const Config& cfg) {
    fs::path p = strip_trailing_slashes(path);
    if (p.empty() || !p.has_filename()) {
        return p;
    }

    const std::string fname = p.filename().string();
    if (fname.empty() || fname == "." || fname == "..") {
        return p;
    }

    const fs::path parent = p.parent_path();
    const auto dd_comps = split_components(strip_trailing_slashes(cfg.disabled_dir), true);

    if (!dd_comps.empty()) {
        const auto parent_comps = split_components(parent, false);
        if (parent_comps.size() >= dd_comps.size()) {
            bool matches = true;
            const size_t offset = parent_comps.size() - dd_comps.size();
            for (size_t i = 0; i < dd_comps.size(); i++) {
                if (parent_comps[offset + i] != dd_comps[i]) {
                    matches = false;
                    break;
                }
            }
            if (matches) {
                auto original = undecorate_disabled_name(fname, cfg);
                if (original) {
                    fs::path base = join_components(parent_comps, offset);
                    return base.empty() ? fs::path(*original) : (base / *original);
                }
            }
        }
    } else if (!cfg.disabled_prefix.empty() || !cfg.disabled_suffix.empty()) {
        auto original = undecorate_disabled_name(fname, cfg);
        if (original) {
            return parent.empty() ? fs::path(*original) : (parent / *original);
        }
    }

    return p;
}

fs::path disabled_path_for(const fs::path& enabled_path, const Config& cfg) {
    fs::path base = enabled_path.parent_path();
    fs::path dd = base / cfg.disabled_dir;
    std::string name = enabled_path.filename().string();
    return dd / decorate_disabled_name(name, cfg);
}

static bool path_exists_or_symlink(const fs::path& p) {
    std::error_code ec;
    fs::file_status st = fs::symlink_status(p, ec);
    return !ec && fs::exists(st);
}

FileState get_state(const fs::path& path, const Config& cfg) {
    fs::path enabled_path = normalize_enabled_path(path, cfg);
    if (path_exists_or_symlink(enabled_path)) {
        return FileState::Enabled;
    }

    fs::path dp = disabled_path_for(enabled_path, cfg);
    if (path_exists_or_symlink(dp)) {
        return FileState::Disabled;
    }

    return FileState::Missing;
}

void ensure_disabled_dir_exists(const fs::path& base_dir, const Config& cfg, bool dry_run) {
    fs::path dd = base_dir / cfg.disabled_dir;
    std::error_code ec;
    if (fs::exists(dd, ec)) {
        return;
    }
    if (dry_run) {
        return;
    }
    fs::create_directories(dd, ec);
}

void move_path(const fs::path& from, const fs::path& to, const Config& cfg) {
    if (cfg.verbosity == Verbosity::Verbose) {
        log_line(cfg, std::string("move: ") + from.string() + " -> " + to.string());
    }

    if (cfg.dry_run) {
        return;
    }

    std::error_code ec;
    fs::rename(from, to, ec);
    if (!ec) {
        return;
    }

    if (ec == std::errc::cross_device_link) {
        fs::file_status st = fs::symlink_status(from, ec);
        if (ec) {
            throw fs::filesystem_error("symlink_status", from, ec);
        }
        if (fs::is_directory(st)) {
            fs::copy(from, to, fs::copy_options::recursive | fs::copy_options::copy_symlinks, ec);
            if (ec) {
                throw fs::filesystem_error("copy", from, to, ec);
            }
            fs::remove_all(from, ec);
            if (ec) {
                throw fs::filesystem_error("remove_all", from, ec);
            }
        } else if (fs::is_symlink(st)) {
            fs::path target = fs::read_symlink(from, ec);
            if (ec) {
                throw fs::filesystem_error("read_symlink", from, ec);
            }
            fs::create_symlink(target, to, ec);
            if (ec) {
                throw fs::filesystem_error("create_symlink", from, to, ec);
            }
            fs::remove(from, ec);
            if (ec) {
                throw fs::filesystem_error("remove", from, ec);
            }
        } else {
            fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
            if (ec) {
                throw fs::filesystem_error("copy_file", from, to, ec);
            }
            fs::remove(from, ec);
            if (ec) {
                throw fs::filesystem_error("remove", from, ec);
            }
        }
        return;
    }

    throw fs::filesystem_error("rename", from, to, ec);
}

bool enable_one(const fs::path& path, const Config& cfg, std::string* err) {
    try {
        fs::path enabled_path = normalize_enabled_path(path, cfg);
        fs::path dp = disabled_path_for(enabled_path, cfg);
        if (!path_exists_or_symlink(dp)) {
            if (err) {
                *err = "disabled file not found: " + dp.string();
            }
            return false;
        }

        move_path(dp, enabled_path, cfg);
        return true;
    } catch (const std::exception& e) {
        if (err) {
            *err = e.what();
        }
        return false;
    }
}

bool disable_one(const fs::path& path, const Config& cfg, std::string* err) {
    try {
        fs::path enabled_path = normalize_enabled_path(path, cfg);
        if (!path_exists_or_symlink(enabled_path)) {
            if (err) {
                *err = "enabled file not found: " + enabled_path.string();
            }
            return false;
        }

        ensure_disabled_dir_exists(enabled_path.parent_path(), cfg, cfg.dry_run);

        fs::path dp = disabled_path_for(enabled_path, cfg);
        move_path(enabled_path, dp, cfg);
        return true;
    } catch (const std::exception& e) {
        if (err) {
            *err = e.what();
        }
        return false;
    }
}

bool toggle_one(const fs::path& path, const Config& cfg, std::string* err) {
    fs::path enabled_path = normalize_enabled_path(path, cfg);
    switch (get_state(enabled_path, cfg)) {
        case FileState::Enabled:
            return disable_one(enabled_path, cfg, err);
        case FileState::Disabled:
            return enable_one(enabled_path, cfg, err);
        case FileState::Missing:
            break;
    }
    if (err) {
        *err = "file not found (enabled or disabled): " + enabled_path.string();
    }
    return false;
}

bool rename_one(const fs::path& path, std::string_view new_display_name, const Config& cfg, std::string* err) {
    fs::path enabled_path = normalize_enabled_path(path, cfg);
    if (new_display_name.empty() || new_display_name.find('/') != std::string_view::npos) {
        if (err) {
            *err = "invalid new name";
        }
        return false;
    }
    fs::path base = enabled_path.parent_path();
    fs::path new_enabled = base / std::string(new_display_name);
    if (new_enabled == enabled_path) {
        return true;
    }
    std::error_code ec;
    switch (get_state(enabled_path, cfg)) {
        case FileState::Enabled: {
            if (path_exists_or_symlink(new_enabled)) {
                if (err) {
                    *err = "target already exists: " + new_enabled.string();
                }
                return false;
            }
            fs::rename(enabled_path, new_enabled, ec);
            if (ec && ec == std::errc::cross_device_link) {
                if (fs::is_directory(enabled_path, ec)) {
                    fs::copy(enabled_path, new_enabled, fs::copy_options::recursive, ec);
                } else {
                    fs::copy_file(enabled_path, new_enabled, fs::copy_options::overwrite_existing, ec);
                }
                if (!ec) {
                    fs::remove_all(enabled_path, ec);
                }
            }
            if (ec) {
                if (err) {
                    *err = ec.message();
                }
                return false;
            }
            return true;
        }
        case FileState::Disabled: {
            fs::path old_disabled = disabled_path_for(enabled_path, cfg);
            fs::path new_disabled = base / cfg.disabled_dir / decorate_disabled_name(std::string(new_display_name), cfg);
            if (path_exists_or_symlink(new_disabled)) {
                if (err) {
                    *err = "target already exists: " + new_disabled.string();
                }
                return false;
            }
            fs::rename(old_disabled, new_disabled, ec);
            if (ec && ec == std::errc::cross_device_link) {
                if (fs::is_directory(old_disabled, ec)) {
                    fs::copy(old_disabled, new_disabled, fs::copy_options::recursive, ec);
                } else {
                    fs::copy_file(old_disabled, new_disabled, fs::copy_options::overwrite_existing, ec);
                }
                if (!ec) {
                    fs::remove_all(old_disabled, ec);
                }
            }
            if (ec) {
                if (err) {
                    *err = ec.message();
                }
                return false;
            }
            return true;
        }
        case FileState::Missing:
            break;
    }
    if (err) {
        *err = "file not found (enabled or disabled): " + enabled_path.string();
    }
    return false;
}

static std::optional<FileEntry> build_enabled_entry(const fs::path& p, const Config& cfg) {
    std::error_code ec;
    fs::file_status st = fs::status(p, ec);
    bool broken_symlink = false;
    if (ec) {
        fs::file_status sst = fs::symlink_status(p, ec);
        if (ec || !fs::exists(sst)) {
            return std::nullopt;
        }
        st = sst;
        broken_symlink = true;
    }

    FileEntry e;
    e.display_name = p.filename().string();
    e.enabled_path = p;
    e.disabled_path = disabled_path_for(p, cfg);
    e.is_dir = !broken_symlink && fs::is_directory(st);
    e.state = FileState::Enabled;
    if (!e.is_dir && !broken_symlink) {
        e.size = fs::file_size(p, ec);
        if (ec) {
            e.size = 0;
        }
    }
    e.mtime = fs::last_write_time(p, ec);
    if (ec) {
        e.mtime = fs::file_time_type{};
    }
    return e;
}

static std::optional<FileEntry> build_disabled_entry(const fs::path& disabled_file, const std::string& original_name, const fs::path& dir, const Config&) {
    std::error_code ec;
    fs::file_status st = fs::status(disabled_file, ec);
    bool broken_symlink = false;
    if (ec) {
        fs::file_status sst = fs::symlink_status(disabled_file, ec);
        if (ec || !fs::exists(sst)) {
            return std::nullopt;
        }
        st = sst;
        broken_symlink = true;
    }

    FileEntry e;
    e.display_name = original_name;
    e.enabled_path = dir / original_name;
    e.disabled_path = disabled_file;
    e.is_dir = !broken_symlink && fs::is_directory(st);
    e.state = FileState::Disabled;
    if (!e.is_dir && !broken_symlink) {
        e.size = fs::file_size(disabled_file, ec);
        if (ec) {
            e.size = 0;
        }
    }
    e.mtime = fs::last_write_time(disabled_file, ec);
    if (ec) {
        e.mtime = fs::file_time_type{};
    }
    return e;
}

std::vector<FileEntry> list_dir_entries_with_disabled(const fs::path& dir, const Config& cfg) {
    std::vector<FileEntry> out;

    std::unordered_map<std::string, size_t> by_name;

    std::error_code ec;
    for (const auto& de : fs::directory_iterator(dir, fs::directory_options::skip_permission_denied, ec)) {
        if (ec) {
            break;
        }

        fs::path p = de.path();
        if (p.filename() == cfg.disabled_dir) {
            continue;
        }

        auto eopt = build_enabled_entry(p, cfg);
        if (!eopt) {
            continue;
        }

        by_name[eopt->display_name] = out.size();
        out.push_back(std::move(*eopt));
    }

    fs::path dd = dir / cfg.disabled_dir;
    if (fs::exists(dd, ec) && fs::is_directory(dd, ec)) {
        for (const auto& de : fs::directory_iterator(dd, fs::directory_options::skip_permission_denied, ec)) {
            if (ec) {
                break;
            }

            fs::path p = de.path();
            std::string decorated = p.filename().string();
            // Skip internal GUI profile storage directory inside disabled_dir.
            if (decorated == "profile" && fs::is_directory(p, ec)) {
                continue;
            }
            auto original_opt = undecorate_disabled_name(decorated, cfg);
            if (!original_opt) {
                continue;
            }

            auto it = by_name.find(*original_opt);
            if (it != by_name.end()) {
                FileEntry& existing = out[it->second];
                existing.state = FileState::Disabled;
                existing.disabled_path = p;
                existing.mtime = fs::last_write_time(p, ec);
                if (!existing.is_dir) {
                    existing.size = fs::file_size(p, ec);
                    if (ec) {
                        existing.size = 0;
                    }
                }
                continue;
            }

            auto eopt2 = build_disabled_entry(p, *original_opt, dir, cfg);
            if (!eopt2) {
                continue;
            }
            by_name[eopt2->display_name] = out.size();
            out.push_back(std::move(*eopt2));
        }
    }

    std::sort(out.begin(), out.end(), [](const FileEntry& a, const FileEntry& b) {
        return a.display_name < b.display_name;
    });

    return out;
}

}
