test_sources = [
    'test_core.cpp',
]

test_exe = executable(
    'filetoggler_tests',
    test_sources + [
        '../src/core.cpp',
    ],
    include_directories: include_directories('..', '../src'),
    install: false,
)

test('filetoggler_tests', test_exe)

gui_test_exe = executable(
    'filetoggler_gui_tests',
    [
        'test_gui.cpp',
        '../src/core.cpp',
        '../src/cli.cpp',
        '../src/file_list_ctrl.cpp',
        '../src/gui.cpp',
    ],
    dependencies: ft_gui_deps,
    include_directories: include_directories('..', '../src'),
    cpp_args: bas_args,
    install: false,
)

xvfb_run = find_program('xvfb-run', required: false)
if xvfb_run.found()
    test(
        'filetoggler_gui_tests',
        xvfb_run,
        args: ['-a', gui_test_exe],
        timeout: 60,
    )
endif

python3 = find_program('python3', required: false)
if python3.found()
    test(
        'filetoggler_e2e_tests',
        python3,
        args: [files('test_e2e.py'), meson.project_build_root()],
        depends: e2e_deps,
        timeout: 90,
    )
endif
