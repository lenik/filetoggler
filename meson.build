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

project_author = 'Lenik'
project_email = 'filetoggler@bodz.net'
project_year = 2026

fs = import('fs')
cmake = import('cmake')

prefix = get_option('prefix')
bindir = prefix / get_option('bindir')
datadir = prefix / get_option('datadir')
mandir = prefix / get_option('mandir')
localedir = prefix / get_option('localedir')
pkgdocdir = datadir / 'doc' / meson.project_name()

bui_path = get_option('bui_path')
if not fs.is_absolute(bui_path)
    bui_path = meson.project_source_root() / bui_path
endif
if not fs.is_dir(bui_path)
    error('BUI not found at @0@ (set -Dbui_path=...)'.format(bui_path))
endif

# cmake.subproject reads subprojects/bui; keep that path pointed at bui_path.
run_command(find_program('mkdir'), '-p',
            meson.project_source_root() / 'subprojects', check: true)
run_command(find_program('ln'), '-sfn', bui_path,
            meson.project_source_root() / 'subprojects' / 'bui', check: true)

bui_opt = cmake.subproject_options()
bui_opt.add_cmake_defines({
    'BUI_BUILD_PYTHON_BINDINGS': false,
    'BUI_BUILD_TESTS': false,
    'BUI_BUILD_EXAMPLES': false,
    'BUI_BUILD_LUA_BINDINGS': false,
    'BUI_BUILD_QT_BACKEND': false,
})
bui_proj = cmake.subproject('bui', options: bui_opt)
# Meson's cmake.subproject does not always propagate PUBLIC link deps, so pull
# the kit stack explicitly (kit -> gpu -> core).
bui_kit_dep = bui_proj.dependency('bui_kit')
bui_gpu_dep = bui_proj.dependency('bui_gpu')
bui_core_dep = bui_proj.dependency('bui_core')

bas_c_dep = dependency('bas-c', required: true)
bas_cpp_dep = dependency('bas-cpp', required: true)
glib_dep = dependency('glib-2.0', required: true)
threads_dep = dependency('threads')
dl_dep = meson.get_compiler('cpp').find_library('dl', required: false)
m_dep = meson.get_compiler('cpp').find_library('m', required: false)

bas_args = ['-DLOGGER_NAME=' + meson.project_name(), '-DTEXT_DOMAIN=' + meson.project_name()]

# Generate config.h with version and install paths
config_h = configuration_data()
config_h.set_quoted('FILETOGGLER_VERSION', meson.project_version())
config_h.set_quoted('PROJECT_VERSION', meson.project_version())
config_h.set_quoted('PROJECT_AUTHOR', project_author)
config_h.set_quoted('PROJECT_EMAIL', project_email)
config_h.set('PROJECT_YEAR', project_year)
config_h.set_quoted('LOCALEDIR', localedir)
configure_file(
    output: 'config.h',
    configuration: config_h,
    install: false,
)

ft_cli_deps = [bas_c_dep, bas_cpp_dep, threads_dep]
ft_gui_deps = [bas_c_dep, bas_cpp_dep, glib_dep, bui_kit_dep, bui_gpu_dep, bui_core_dep, threads_dep]
if dl_dep.found()
    ft_gui_deps += dl_dep
endif
if m_dep.found()
    ft_gui_deps += m_dep
endif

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
        'src/gui_ui.cpp',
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

subdir('po')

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

zfr_prog = find_program('zfr', required: false)
if zfr_prog.found()
    run_target(
        'posync',
        command: [
            zfr_prog,
            'translate',
            '--sync',
            '-C', meson.project_source_root(),
        ],
    )

    run_target(
        'look',
        command: [
            zfr_prog,
            'build',
            '--look',
            '-C', meson.project_source_root(),
            '-b', meson.project_build_root(),
        ],
    )
endif

run_target(
    'install-symlinks',
    command: [
        'bash',
        '-euc', '''
            prefix="@0@"
            bindir="@1@"
            datadir="@2@"
            mandir="@3@"
            mkdir -p "$bindir" "$datadir/bash-completion/completions" "$mandir/man1"
            sudo ln -sfn "@BUILD_ROOT@/filetoggler" "$bindir/filetoggler"
            sudo ln -sfn filetoggler "$bindir/ft"
            sudo ln -sfn "@BUILD_ROOT@/filetoggler-gui" "$bindir/filetoggler-gui"
            sudo ln -sfn filetoggler-gui "$bindir/ft-gui"
            sudo ln -sfn "@SOURCE_ROOT@/filetoggler.1" "$mandir/man1/filetoggler.1"
            sudo ln -sfn filetoggler.1 "$mandir/man1/ft.1"
            sudo ln -sfn filetoggler.1 "$mandir/man1/filetoggler-gui.1"
            sudo ln -sfn filetoggler.1 "$mandir/man1/ft-gui.1"
            sudo ln -sfn "@SOURCE_ROOT@/completions/filetoggler.bash" "$datadir/bash-completion/completions/filetoggler"
            sudo ln -sfn filetoggler "$datadir/bash-completion/completions/ft"
            sudo ln -sfn filetoggler "$datadir/bash-completion/completions/filetoggler-gui"
            sudo ln -sfn filetoggler "$datadir/bash-completion/completions/ft-gui"
            printf "Symlinks installed under %s\n" "$prefix"
        '''.format(get_option('prefix'), bindir, datadir, mandir),
    ],
)

run_target(
    'uninstall-symlinks',
    command: [
        'bash',
        '-euc', '''
            for p in \
                "@1@/filetoggler" \
                "@1@/ft" \
                "@1@/filetoggler-gui" \
                "@1@/ft-gui" \
                "@3@/man1/filetoggler.1" \
                "@3@/man1/ft.1" \
                "@3@/man1/filetoggler-gui.1" \
                "@3@/man1/ft-gui.1" \
                "@2@/bash-completion/completions/filetoggler" \
                "@2@/bash-completion/completions/ft" \
                "@2@/bash-completion/completions/filetoggler-gui" \
                "@2@/bash-completion/completions/ft-gui"
            do
                if [ -L "$p" ]; then
                    sudo rm -f "$p"
                    printf "Removed %s\n" "$p"
                else
                    printf "Skipped (not a symlink): %s\n" "$p"
                fi
            done
        '''.format(get_option('prefix'), bindir, datadir, mandir),
    ],
)
