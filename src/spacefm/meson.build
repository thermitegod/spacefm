sources = files(
    'main.cxx',

    'gui/archiver.cxx',
    'gui/browser.cxx',
    'gui/clipboard.cxx',
    'gui/layout.cxx',
    'gui/main-window.cxx',
    'gui/menubar.cxx',
    'gui/task.cxx',
    'gui/task-view.cxx',

    'gui/tab/path.cxx',
    'gui/tab/search.cxx',
    'gui/tab/side.cxx',
    'gui/tab/statusbar.cxx',
    'gui/tab/tab.cxx',
    'gui/tab/toolbar.cxx',

    'gui/tab/files/base.cxx',
    'gui/tab/files/grid.cxx',
    'gui/tab/files/list.cxx',

    'gui/tab/utils/history.cxx',

    'gui/action/open.cxx',

    'gui/dialog/about.cxx',
    'gui/dialog/action.cxx',
    'gui/dialog/app-chooser.cxx',
    'gui/dialog/bookmarks.cxx',
    'gui/dialog/create.cxx',
    'gui/dialog/donate.cxx',
    'gui/dialog/overwrite.cxx',
    'gui/dialog/pattern.cxx',
    'gui/dialog/rename.cxx',
    'gui/dialog/preferences.cxx',
    'gui/dialog/properties.cxx',
    'gui/dialog/task.cxx',
    'gui/dialog/text.cxx',
    'gui/dialog/trash.cxx',

    'gui/dialog/media/audio-video-metadata.cxx',
    'gui/dialog/media/image-metadata.cxx',

    'gui/dialog/widgets/button-box.cxx',
    'gui/dialog/widgets/checksum.cxx',
    'gui/dialog/widgets/copy-button.cxx',
    'gui/dialog/widgets/icon-button.cxx',
    'gui/dialog/widgets/paste-button.cxx',
    'gui/dialog/widgets/radio-button-box.cxx',
    'gui/dialog/widgets/text-entry.cxx',

    'gui/utils/write-texture.cxx',

    'settings/config.cxx',
)

spacefm_exe = executable(
    'spacefm',
    sources,
    include_directories: include_directories('.'),
    install: true,
    install_dir: bindir,
    dependencies: [
        base_dependencies,
        gtk_dependencies,
        media_dependencies,
        natsort_dep,
        vfs_dep,
        glycin_wrapper_dep
    ],
    cpp_pch: '../../pch/pch.hxx',
)
