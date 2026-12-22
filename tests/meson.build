test_sources = [
    'test_core.cpp',
]

test_exe = executable('filetoggler_tests',
    test_sources + [
        '../src/core.cpp',
    ],
    include_directories : include_directories('..', '../src'),
    install : false)

test('filetoggler_tests', test_exe)
