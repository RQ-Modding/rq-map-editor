# Credits

RQ Map Editor is GPL-2.0-or-later (`COPYING`). It is built from these, each under its own license:

| What | By | License | Where |
| --- | --- | --- | --- |
| [Rance Browser](https://github.com/RQ-Modding/rance-browser)'s readers, the `rance_core` library | RQ Modding | GPL-2.0-or-later | `subprojects/rance-browser` (submodule): the game folder and its archives, the game's pictures for a skin's look |
| Rance Browser's 3D library, `rance_3d` | RQ Modding | GPL-2.0-or-later | `subprojects/rance-browser` (submodule): its copies of [RQ MOD](https://github.com/RQ-Modding/RQ-Mod)'s layout builder (`src/core/3d/rq_layout.c`) and glTF converter (`src/core/3d/rq_glb.c`), with the game's models a skin's props are made of, so a layout is built and checked as the game builds it; its room view and its copy of RQ MOD's 3D renderer, which draws the room built and Rance's figure, after [xsystem4](https://github.com/nunuhara/xsystem4)'s 3D renderer, by kichikuou and Nunuhara Cabbage |
| [libsys4](https://github.com/nunuhara/libsys4) | Nunuhara Cabbage and contributors | GPL-2.0-or-later | `subprojects/libsys4` (submodule): the game's archives and picture formats, files with UTF-8 names |
| [cglm 0.9.7](https://github.com/recp/cglm) | Recep Aslantas and contributors | MIT | `subprojects/cglm.wrap`, which meson fetches: the 3D library's maths |
| [cgltf 1.15](https://github.com/jkuhlmann/cgltf) | Johannes Kuhlmann and contributors | MIT | through `rance_3d`: the converter's glTF reader |
| [cJSON](https://github.com/DaveGamble/cJSON) 1.7.12 | Dave Gamble and contributors | MIT | through `rance_core`: the layouts, read with the same cJSON as RQ MOD's loader |
| [Dear ImGui 1.92.9](https://github.com/ocornut/imgui) | Omar Cornut and contributors | MIT | through `rance_core` |
| [cimgui 1.92.9b](https://github.com/cimgui/cimgui) | Stephan Dilly and contributors | MIT | through `rance_core` |
| [SDL2](https://www.libsdl.org/) | Sam Lantinga and contributors | zlib | linked in |
| [libsndfile](https://libsndfile.github.io/libsndfile/), with libogg, libvorbis, FLAC, Opus, mpg123 and LAME | their authors | LGPL-2.1-or-later and others | linked in, through `rance_core` |
| libpng | its authors | libpng license | linked in, for RQ MOD's PNG reader in `rance_core` as well as through libsys4 |
| libjpeg-turbo, libwebp, zlib, libdeflate | their authors | BSD-style, zlib, MIT | linked in, through libsys4 |

The program's icon is a placeholder drawn by `tools/make-icon.py`.

How the editor reads and checks a layout (the size limit, a byte-order mark, the keys, the cells,
the markers, the room's walk mesh, and the messages) is RQ MOD's own code, so that a layout the game
refuses is refused here with the same words.
