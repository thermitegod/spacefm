## Test only dependencies

doctest_dep = dependency('doctest', include_type: 'system', required: true)

## Spacefm Test Source files

sources = files()

# TODO need something better here
sources += files(
    '../src/spacefm/gui/tab/utils/history.cxx',
)

# Test Source Files
sources += files(
    'src/main.cxx',

    'src/natsort/natsort.cxx',
    'src/reflection/enum.cxx',

    # gui
    'src/gui/utils/history.cxx',

    # vfs
    'src/vfs/error.cxx',
    'src/vfs/execute.cxx',
    'src/vfs/trash.cxx',

    'src/vfs/task/manager.cxx',
    'src/vfs/task/progress.cxx',

    'src/vfs/utils/utils.cxx',
    'src/vfs/utils/file-ops.cxx',
    'src/vfs/utils/permissions.cxx',
    'src/vfs/utils/stopwatch/clock/manual.cxx',
    'src/vfs/utils/stopwatch/stopwatch.cxx',
    # notify-cpp
    'src/notify-cpp/controller.cxx',
)

test_suite_exe = executable(
    'test_suite',
    sources,
    include_directories: include_directories(['./src', '../src/spacefm']),
    install: false,
    dependencies: [
        doctest_dep,

        base_dependencies,
        gtk_dependencies,
        natsort_dep,
        vfs_dep,
    ],
    cpp_pch: '../pch/pch.hxx',
)

test('Test Suite', test_suite_exe)
