# RQ Map Editor: a window to lay out RQ MOD's rooms of cells (a mod's rooms as JSON layouts) for
# Rance Quest Magnum, checked by RQ MOD's own builder. Built on Windows with MSYS2 UCRT64; see
# README.md.
#
# Alone:           meson setup build && ninja -C build
#                  (Rance Browser and libsys4 come as the submodules in subprojects/, cglm from its
#                  wrap there)
#
# It reads the game through Rance Browser's readers (the rance_core library) and builds and checks a
# layout with Rance Browser's 3D library (rance_3d, its option 3d), which carries RQ MOD's builder of
# a room from a layout (rq_layout.c) and its reader of a room's file (rq_glb.c), unchanged, on cglm;
# Dear ImGui (cimgui) on SDL2 and OpenGL 3. Play speaks to the running game through RQ MOD's pipe
# (rqmod-ctl playroom).
project('rq-map-editor', 'c', 'cpp',
        version : '0.7.0',
        meson_version : '>= 0.59',
        default_options : ['c_std=c11', 'cpp_std=c++17', 'warning_level=1'])
add_project_arguments('-D_DEFAULT_SOURCE', language : 'c')

browser = subproject('rance-browser', default_options : ['3d=enabled'])
rance_core_dep = browser.get_variable('rance_core_dep')
rance_3d_dep = browser.get_variable('rance_3d_dep')

c_warnings = ['-Wno-unused-parameter', '-Wno-sign-compare', '-Wno-missing-field-initializers',
              '-Wno-format-truncation']
editor_version = meson.project_version()
build_note = get_option('build_note')

editor_src = ['src/main.c', 'src/look.c', 'src/win.c', 'src/mods.c', 'src/layout.c', 'src/starters.c',
              'src/check.c', 'src/grid.c', 'src/ui.c', 'src/view3d.c', 'src/stock.c', 'src/props.c', 'src/walls.c',
              'src/pipe.c', 'src/game.c']
# The exe's icon (res/rq-map-editor.ico, from res/rq-map-editor.png).
if host_machine.system() == 'windows'
    editor_src += import('windows').compile_resources('res/rq-map-editor.rc',
        include_directories : include_directories('res'))
endif

executable('rq-map-editor',
    editor_src,
    c_args : c_warnings + [
              '-DEDITOR_VERSION="' + editor_version + '"',
              '-DEDITOR_BUILD_NOTE="' + build_note + '"'],
    include_directories : include_directories('src'),
    dependencies : [rance_3d_dep, rance_core_dep],
    link_args : ['-static', '-lstdc++', '-lcomdlg32', '-lole32', '-lshell32', '-luuid'],
    win_subsystem : 'windows',
    install : true)
