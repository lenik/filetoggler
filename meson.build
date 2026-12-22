project(
    'filetoggler',
    ['cpp', 'c'],
    version: run_command(
        'sh',
        '-c', '''
        v=$(
            command -v zfr >/dev/null 2>&1 && zfr version 2>/dev/null || true
        )
        if [ -z "$v" ] && [ -f VERSION ]; then
            v=$(head -n1 VERSION | tr -d '\r')
            v=${v#v}
        fi
        if [ -z "$v" ]; then
            v="0.0.0" # FIXED TO 0.0.0, DO NOT MODIFY
        fi
        printf '%s' "$v"
        ''',
        check: false,
    ).stdout().strip(),
    license: 'AGPL-3.0-or-later',
    default_options: ['cpp_std=c++20', 'warning_level=2', 'optimization=0'],
)

prefix = get_option('prefix')
bindir = prefix / get_option('bindir')
datadir = prefix / get_option('datadir')
mandir = prefix / get_option('mandir')
localedir = prefix / get_option('localedir')
pkgdocdir = datadir / 'doc' / meson.project_name()

bas_c_dep = dependency('bas-c', required: true)
bas_cpp_dep = dependency('bas-cpp', required: true)
glib_dep = dependency('glib-2.0', required: true)
wx_dep = dependency('wxwidgets', modules: ['base', 'core'], required: true)
threads_dep = dependency('threads')

bas_args = ['-DLOGGER_NAME=' + meson.project_name(), '-DTEXT_DOMAIN=' + meson.project_name()]

# Generate config.h with version and install paths
config_h = configuration_data()
config_h.set_quoted('FILETOGGLER_VERSION', meson.project_version())
config_h.set_quoted('PROJECT_VERSION', meson.project_version())
config_h.set_quoted('LOCALEDIR', localedir)
configure_file(
    output: 'config.h',
    configuration: config_h,
    install: false,
)

ft_cli_deps = [bas_c_dep, bas_cpp_dep, threads_dep]
ft_gui_deps = [bas_c_dep, bas_cpp_dep, wx_dep, glib_dep, threads_dep]

# Console-only binary: filetoggler (alias: ft)
executable(
    'filetoggler',
    [
        'src/main.cpp',
        'src/core.cpp',
        'src/cli.cpp',
    ],
    dependencies: ft_cli_deps,
    include_directories: include_directories('.'),
    cpp_args: bas_args,
    install: true,
)

install_symlink(
    'ft',
    pointing_to: 'filetoggler',
    install_dir: bindir,
)

# GUI (+ CLI) binary: filetoggler-gui (alias: ft-gui)
executable(
    'filetoggler-gui',
    [
        'src/main_gui.cpp',
        'src/core.cpp',
        'src/cli.cpp',
        'src/gui.cpp',
    ],
    dependencies: ft_gui_deps,
    include_directories: include_directories('.'),
    cpp_args: bas_args,
    install: true,
)

install_symlink(
    'ft-gui',
    pointing_to: 'filetoggler-gui',
    install_dir: bindir,
)

bash_comp_dir = datadir / 'bash-completion' / 'completions'
install_data(
    'completions/filetoggler.bash',
    install_dir: bash_comp_dir,
    rename: 'filetoggler',
)

install_symlink(
    'ft',
    pointing_to: 'filetoggler',
    install_dir: bash_comp_dir,
)

install_symlink(
    'filetoggler-gui',
    pointing_to: 'filetoggler',
    install_dir: bash_comp_dir,
)

install_symlink(
    'ft-gui',
    pointing_to: 'filetoggler',
    install_dir: bash_comp_dir,
)

install_data(
    [
        'LICENSE',
        'README.md',
        'README-zh_CN.md',
    ],
    install_dir: pkgdocdir,
)

install_man('filetoggler.1')

install_symlink(
    'ft.1',
    pointing_to: 'filetoggler.1',
    install_dir: mandir / 'man1',
)

install_symlink(
    'filetoggler-gui.1',
    pointing_to: 'filetoggler.1',
    install_dir: mandir / 'man1',
)

install_symlink(
    'ft-gui.1',
    pointing_to: 'filetoggler.1',
    install_dir: mandir / 'man1',
)

subdir('tests')
