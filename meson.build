project('filetoggler', ['cpp', 'c'],
    version : '1.0.1',
    license: 'AGPL-3.0-or-later',
    default_options : ['cpp_std=c++20', 'warning_level=2', 'optimization=0'])

bas_c_dep = dependency('bas-c', required : true)
glib_dep = dependency('glib-2.0', required : true)
wx_dep = dependency('wxwidgets', modules : ['base', 'core'], required : true)

# Generate config.h with version
conf_data = configuration_data()
conf_data.set_quoted('FILETOGGLER_VERSION', meson.project_version())
configure_file(
    output : 'config.h',
    configuration : conf_data,
    install : false)

executable('filetoggler',
    [
        'src/main.cpp',
        'src/core.cpp',
        'src/cli.cpp',
        'src/gui.cpp',
    ],
    dependencies : [bas_c_dep, wx_dep, glib_dep],
    include_directories : include_directories('.'),
    install : true)

prefix = get_option('prefix')
bindir = prefix / get_option('bindir')
datadir = prefix / get_option('datadir')
mandir = prefix / get_option('mandir')

install_symlink(
    'ft',
    pointing_to: 'filetoggler',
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

pkgdocdir = datadir / 'doc' / meson.project_name()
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

subdir('tests')
