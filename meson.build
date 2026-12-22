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
ft_gui_deps = [bas_c_dep, bas_cpp_dep, wx_dep, glib_dep, threads_dep]

# Console-only binary: filetoggler (alias: ft)
ft_cli_exe = executable(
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
ft_gui_exe = executable(
    'filetoggler-gui',
    [
        'src/main_gui.cpp',
        'src/core.cpp',
        'src/cli.cpp',
        'src/file_list_ctrl.cpp',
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

e2e_deps = [ft_cli_exe, ft_gui_exe]
ln_prog = find_program('ln', required: false)
if host_machine.system() != 'windows' and ln_prog.found()
    ft_symlink_tgt = custom_target(
        'ft-build-symlink',
        output: 'ft',
        depends: ft_cli_exe,
        command: [ln_prog, '-sfn', 'filetoggler', '@OUTPUT@'],
        build_by_default: true,
        install: false,
    )

    ft_gui_symlink_tgt = custom_target(
        'ft-gui-build-symlink',
        output: 'ft-gui',
        depends: ft_gui_exe,
        command: [ln_prog, '-sfn', 'filetoggler-gui', '@OUTPUT@'],
        build_by_default: true,
        install: false,
    )

    e2e_deps += [ft_symlink_tgt, ft_gui_symlink_tgt]
endif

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

asciidoctor = find_program('asciidoctor')

custom_target(
    'filetoggler.1',
    input: 'man/filetoggler.1.adoc',
    output: 'filetoggler.1',
    command: [
        asciidoctor,
        '-b', 'manpage',
        '-a', 'revnumber=' + meson.project_version(),
        '-a', 'mansource=' + meson.project_name(),
        '-a', 'manmanual=User Commands',
        '-o', '@OUTPUT@',
        '@INPUT@',
    ],
    install: true,
    install_dir: mandir / 'man1',
)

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
            sudo ln -sfn "@BUILD_ROOT@/filetoggler.1" "$mandir/man1/filetoggler.1"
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
