#include "cli.hpp"
#include "config.h"

#include <bas/locale/i18n.h>
#include <bas/log/deflog.h>
#include <bas/proc/stackdump.h>

extern "C" {
#include <bas/proc/env.h>
}

#include <iostream>
#include <string>
#include <unistd.h>

define_logger();

int main(int argc, char** argv) {
    const char* exe = self_exe();
    (void)exe;
    init_i18n(LOCALEDIR);

    const stackdump_color_schema_t* color_schema = NULL;
    g_interactive = isatty(0);
    if (g_interactive) {
        color_schema = &stackdump_color_schema_default;
    }
    stackdump_install_crash_handler(color_schema);

    ft::ParsedArgs args;
    std::string err;
    if (!ft::parse_args(argc, argv, &args, &err, false)) {
        std::cerr << err << "\n";
        return 2;
    }

    if (args.mode == ft::RunMode::Completion) {
        return ft::run_completion(args);
    }

    return ft::run_cli(args);
}
