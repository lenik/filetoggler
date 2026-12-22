#include "cli.hpp"

#include "core.hpp"
#include "config.h"

#include <bas/locale/i18n.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include <getopt.h>
#include <unistd.h>

namespace fs = std::filesystem;

namespace ft {

static void print_help(bool gui_capable) {
    FILE* out = stdout;
    if (gui_capable) {
        std::fputs(
            _("Usage: filetoggler-gui [OPTION]... [FILE]...\n"
              "Launch the graphical interface when no FILE is given, or toggle\n"
              "each FILE directly in CLI mode.\n"),
            out);
    } else {
        std::fputs(
            _("Usage: filetoggler [OPTION]... FILE...\n"
              "Enable, disable, or toggle each FILE by moving it to/from a disabled directory.\n"
              "Use filetoggler-gui (ft-gui) for the graphical interface.\n"),
            out);
    }
    std::fputs("\n", out);
    std::fputs(_("Options:\n"), out);
    std::fputs("  -C, --chdir DIR               ", out);
    std::fputs(_("change working directory to DIR\n"), out);
    std::fputs("  -o, --open DIR                ", out);
    std::fputs(_("open DIR instead of current directory (GUI)\n"), out);
    std::fputs("  -D, --disabled-dir DIR        ", out);
    std::fputs(_("store disabled files in DIR (default: .disable.d)\n"), out);
    std::fputs("  -p, --disabled-prefix PREFIX  ", out);
    std::fputs(_("add PREFIX before disabled filenames\n"), out);
    std::fputs("  -s, --disabled-suffix SUFFIX  ", out);
    std::fputs(_("add SUFFIX after disabled filenames\n"), out);
    std::fputs("  -e, --enable                  ", out);
    std::fputs(_("enable the specified files\n"), out);
    std::fputs("  -d, --disable                 ", out);
    std::fputs(_("disable the specified files\n"), out);
    std::fputs("  -t, --toggle                  ", out);
    std::fputs(_("toggle between enabled and disabled (default)\n"), out);
    std::fputs("  -n, --dry-run                 ", out);
    std::fputs(_("show what would be done without making changes\n"), out);
    std::fputs("  -v, --verbose                 ", out);
    std::fputs(_("repeat for more verbose logging\n"), out);
    std::fputs("  -q, --quiet                   ", out);
    std::fputs(_("suppress non-error messages\n"), out);
    std::fputs("  -h, --help                    ", out);
    std::fputs(_("display this help and exit\n"), out);
    std::fputs("      --version                 ", out);
    std::fputs(_("output version information and exit\n"), out);
    std::fputs("\n", out);
    std::fprintf(out, _("Report bugs to: <%s>\n"), PROJECT_EMAIL);
}

static void print_version(bool gui_capable) {
    std::printf("%s %s\n", gui_capable ? "filetoggler-gui" : "filetoggler", PROJECT_VERSION);
    std::printf(_("Copyright (C) %d %s\n"), PROJECT_YEAR, PROJECT_AUTHOR);
    std::fputs(_("License AGPL-3.0-or-later: <https://www.gnu.org/licenses/agpl-3.0.html>\n"), stdout);
    std::fputs(_("This is free software: you are free to change and redistribute it.\n"), stdout);
    std::fputs(_("This project opposes AI exploitation and AI hegemony.\n"), stdout);
    std::fputs(_("This project rejects mindless MIT-style licensing and politically naive "
                 "BSD-style licensing.\n"),
               stdout);
    std::fputs(_("There is NO WARRANTY, to the extent permitted by law.\n"), stdout);
}

bool parse_args(int argc, char** argv, ParsedArgs* out, std::string* err, bool gui_capable) {
    if (!out) {
        if (err) {
            *err = "internal: out is null";
        }
        return false;
    }

    ParsedArgs a;
    a.gui_capable = gui_capable;

    // First pass: handle -C/--chdir to set working directory before parsing other paths
    for (int i = 1; i < argc; i++) {
        std::string arg = argv[i];
        if (arg == "--" || arg == "-c" || arg == "--complete-bash") {
            break;
        }
        if (arg == "-C" || arg == "--chdir") {
            if (i + 1 >= argc) {
                if (err) {
                    *err = _("missing value for --chdir");
                }
                return false;
            }
            a.cfg.chdir = argv[++i];
        }
    }

    if (!a.cfg.chdir.empty()) {
        std::error_code ec;
        fs::current_path(a.cfg.chdir, ec);
        if (ec) {
            if (err) {
                *err = std::string(_("chdir failed")) + ": " + a.cfg.chdir.string() + ": " + ec.message();
            }
            return false;
        }
    }

    // Define long options for getopt_long
    static struct option long_options[] = {
        {"chdir",            required_argument, nullptr, 'C'},
        {"open",             required_argument, nullptr, 'o'},
        {"disabled-dir",     required_argument, nullptr, 'D'},
        {"disabled-prefix",  required_argument, nullptr, 'p'},
        {"disabled-suffix",  required_argument, nullptr, 's'},
        {"enable",           no_argument,       nullptr, 'e'},
        {"disable",          no_argument,       nullptr, 'd'},
        {"toggle",           no_argument,       nullptr, 't'},
        {"dry-run",          no_argument,       nullptr, 'n'},
        {"verbose",          no_argument,       nullptr, 'v'},
        {"quiet",            no_argument,       nullptr, 'q'},
        {"help",             no_argument,       nullptr, 'h'},
        {"version",          no_argument,       nullptr, 'V'},
        {"complete-bash",    required_argument, nullptr, 'c'},
        {nullptr, 0, nullptr, 0}
    };

    // Reset getopt state
    optind = 1;
    opterr = 0;  // Disable automatic error printing

    int c;
    bool stop_opts = false;
    while (!stop_opts && (c = getopt_long(argc, argv, "C:o:D:p:s:edtnvqhVc:", long_options, nullptr)) != -1) {
        switch (c) {
            case 'C':
                // Already handled in first pass; getopt_long already consumed optarg.
                break;

            case 'o':
                a.open_dir = optarg;
                break;

            case 'D':
                a.cfg.disabled_dir = optarg;
                break;

            case 'p':
                a.cfg.disabled_prefix = optarg;
                break;

            case 's':
                a.cfg.disabled_suffix = optarg;
                break;

            case 'e':
                a.action = Action::Enable;
                break;

            case 'd':
                a.action = Action::Disable;
                break;

            case 't':
                a.action = Action::Toggle;
                break;

            case 'n':
                a.cfg.dry_run = true;
                break;

            case 'v':
                a.cfg.verbosity = Verbosity::Verbose;
                break;

            case 'q':
                a.cfg.verbosity = Verbosity::Quiet;
                break;

            case 'h':
                a.show_help = true;
                break;

            case 'V':
                a.show_version = true;
                break;

            case 'c':
                a.mode = RunMode::Completion;
                a.completion_cword = std::atoi(optarg);
                for (int i = optind; i < argc; i++) {
                    a.completion_words.push_back(argv[i]);
                }
                optind = argc;
                stop_opts = true;
                break;

            case '?':
                if (err) {
                    *err = std::string(_("unknown option")) + ": " + argv[optind - 1];
                }
                return false;

            case ':':
                if (err) {
                    *err = std::string(_("option requires an argument")) + ": " + argv[optind - 1];
                }
                return false;

            default:
                if (err) {
                    *err = std::string(_("unexpected option")) + ": " + argv[optind - 1];
                }
                return false;
        }
    }

    // Collect remaining non-option arguments as files
    for (int i = optind; i < argc; i++) {
        a.files.emplace_back(argv[i]);
    }

    if (a.mode != RunMode::Completion) {
        if (a.show_help || a.show_version) {
            a.mode = RunMode::Cli;
        } else if (!a.files.empty()) {
            a.mode = RunMode::Cli;
        } else if (gui_capable) {
            a.mode = RunMode::Gui;
        } else {
            a.mode = RunMode::Cli;
        }
    }

    if (a.mode == RunMode::Gui && a.open_dir.has_value()) {
        std::error_code ec;
        if (!fs::exists(*a.open_dir, ec) || !fs::is_directory(*a.open_dir, ec)) {
            if (err) {
                *err = std::string(_("open directory not found")) + ": " + a.open_dir->string();
            }
            return false;
        }
    }

    *out = std::move(a);
    return true;
}

static int apply_action_to_files(Action act, const std::vector<std::string>& files, const Config& cfg) {
    int rc = 0;
    for (const auto& f : files) {
        fs::path p = f;
        std::string e;
        bool ok = false;
        switch (act) {
            case Action::Enable:
                ok = enable_one(p, cfg, &e);
                break;
            case Action::Disable:
                ok = disable_one(p, cfg, &e);
                break;
            case Action::Toggle:
                ok = toggle_one(p, cfg, &e);
                break;
            case Action::None:
                ok = true;
                break;
        }

        if (!ok) {
            if (cfg.verbosity != Verbosity::Quiet) {
                std::cerr << e << "\n";
            }
            rc = 2;
        }
    }
    return rc;
}

int run_cli(const ParsedArgs& args) {
    if (args.show_help) {
        print_help(args.gui_capable);
        return 0;
    }
    if (args.show_version) {
        print_version(args.gui_capable);
        return 0;
    }

    Action act = args.action;
    if (act == Action::None) {
        act = Action::Toggle;
    }

    if (args.files.empty()) {
        if (args.cfg.verbosity != Verbosity::Quiet) {
            std::cerr << _("no files specified") << "\n";
        }
        return 2;
    }

    return apply_action_to_files(act, args.files, args.cfg);
}

static std::vector<std::string> complete_options(std::string_view prefix) {
    static const std::vector<std::string> opts = {
        "-C", "--chdir",
        "-D", "--disabled-dir",
        "-p", "--disabled-prefix",
        "-s", "--disabled-suffix",
        "-e", "--enable",
        "-d", "--disable",
        "-t", "--toggle",
        "-n", "--dry-run",
        "-v", "--verbose",
        "-q", "--quiet",
        "-h", "--help",
        "--version",
        "-o", "--open",
    };

    std::vector<std::string> out;
    for (const auto& o : opts) {
        if (o.starts_with(prefix)) {
            out.push_back(o);
        }
    }
    return out;
}

static std::vector<std::string> complete_dirs(std::string_view prefix) {
    std::vector<std::string> out;

    fs::path base_dir = fs::current_path();
    fs::path typed_path = std::string(prefix);
    fs::path parent = typed_path.parent_path();
    fs::path leaf = typed_path.filename();

    fs::path scan_dir = parent.empty() ? base_dir : (base_dir / parent);

    std::error_code ec;
    for (const auto& de : fs::directory_iterator(scan_dir, fs::directory_options::skip_permission_denied, ec)) {
        if (ec) {
            break;
        }

        if (!de.is_directory(ec)) {
            continue;
        }

        const std::string name = de.path().filename().string();
        if (!leaf.empty() && !std::string_view(name).starts_with(leaf.string())) {
            continue;
        }

        fs::path candidate = parent.empty() ? fs::path(name) : (parent / name);
        out.push_back(candidate.string());
    }

    return out;
}

static void parse_completion_config(const ParsedArgs& args, Config* cfg, fs::path* completion_base_dir) {
    if (!cfg || !completion_base_dir) {
        return;
    }

    *completion_base_dir = fs::current_path();

    for (size_t i = 1; i < args.completion_words.size(); i++) {
        const std::string& w = args.completion_words[i];
        const auto next = [&]() -> const std::string* {
            if (i + 1 >= args.completion_words.size()) {
                return nullptr;
            }
            return &args.completion_words[i + 1];
        };

        if (w == "-C" || w == "--chdir") {
            const std::string* v = next();
            if (v) {
                *completion_base_dir = *v;
                i++;
            }
            continue;
        }

        if (w == "-D" || w == "--disabled-dir") {
            const std::string* v = next();
            if (v) {
                cfg->disabled_dir = *v;
                i++;
            }
            continue;
        }

        if (w == "-p" || w == "--disabled-prefix") {
            const std::string* v = next();
            if (v) {
                cfg->disabled_prefix = *v;
                i++;
            }
            continue;
        }

        if (w == "-s" || w == "--disabled-suffix") {
            const std::string* v = next();
            if (v) {
                cfg->disabled_suffix = *v;
                i++;
            }
            continue;
        }

        if (w == "-o" || w == "--open") {
            const std::string* v = next();
            if (v) {
                i++;
            }
            continue;
        }
    }
}

static std::vector<std::string> complete_files(std::string_view prefix, const Config& cfg) {
    std::vector<std::string> out;

    std::string pfx(prefix);
    fs::path base_dir = fs::current_path();
    fs::path typed_path = pfx;
    fs::path parent = typed_path.parent_path();
    fs::path leaf = typed_path.filename();

    fs::path scan_dir = parent.empty() ? base_dir : (base_dir / parent);

    std::error_code ec;
    auto entries = list_dir_entries_with_disabled(scan_dir, cfg);
    for (const auto& e : entries) {
        if (!leaf.empty()) {
            if (!std::string_view(e.display_name).starts_with(leaf.string())) {
                continue;
            }
        }

        fs::path candidate = parent.empty() ? fs::path(e.display_name) : (parent / e.display_name);
        out.push_back(candidate.string());
    }

    return out;
}

int run_completion(const ParsedArgs& args) {
    int cword = args.completion_cword;
    if (cword < 0) {
        return 0;
    }

    if (args.completion_words.empty()) {
        return 0;
    }

    std::string current;
    if (cword >= 0 && cword < static_cast<int>(args.completion_words.size())) {
        current = args.completion_words[cword];
    }

    std::string prev;
    if (cword - 1 >= 0 && cword - 1 < static_cast<int>(args.completion_words.size())) {
        prev = args.completion_words[cword - 1];
    }

    Config cfg = args.cfg;
    fs::path completion_base_dir;
    parse_completion_config(args, &cfg, &completion_base_dir);
    std::error_code ec;
    fs::current_path(completion_base_dir, ec);

    std::vector<std::string> results;
    if (prev == "-C" || prev == "--chdir" || prev == "-D" || prev == "--disabled-dir" || prev == "-o" || prev == "--open") {
        results = complete_dirs(current);
    } else if (!current.empty() && current[0] == '-') {
        results = complete_options(current);
    } else {
        results = complete_files(current, cfg);
    }

    for (const auto& r : results) {
        std::cout << r << "\n";
    }
    return 0;
}

}
