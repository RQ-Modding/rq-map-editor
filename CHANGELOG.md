# Changelog

Each version, newest first.

## 0.1.0 (not released)

The window and the grid: a mod's layouts drawn and painted on the game's grid, and checked as RQ MOD
checks them.

- The game folder found as RQ Scene Editor finds it (the program's folder, the one above it, the
  last one used, else asked once), the game's mods listed, or a mod's folder opened from anywhere;
  the mod's layouts in its `rooms` folder listed, a file that is not one named with why.
- **New room...**: a layout made in `rooms` from a start (empty, a hall, a cross, a maze) in any of
  RQ MOD's skins, each start one that RQ MOD takes in every skin.
- The grid: the game's 50 by 50 cells, north up, the game's square (the cells 10 to 39) outlined,
  each floor tile in a colour of its own, the heights and ramps written on their cells, the start
  with its facing, the exits with the cell the party arrives on, the spots, the wide spots, and the
  cells of the errors marked; the mouse wheel zooms on the mouse, the middle button or Space moves
  the view, Home shows the whole grid.
- Painting with the left button and solid with the right, by the cell, a line, a box or a fill (B,
  L, R, F): floor, solid, a tile of the skin, a second patch of a tile under a character of its own;
  heights 0 to 9 m and ramps on the skins that have them; the start, the exits, the spots and the
  wide spots placed and taken away; the skin changed, each tile the new skin has kept.
- The room built and checked after each change as RQ MOD builds and checks it at `rq.dungeon.room`'s
  call, with RQ MOD's own layout builder and glTF reader (Rance Browser's 3D library) on the game's
  files: the problems in RQ MOD's words under the grid, each on its cell, a click showing it; the
  floor cells, those reached from the start, the walls, the top and the triangles.
- One layout for every file: the keys in RQ MOD's order, the rows cropped to the floor with their
  `at`, `levels` only when a height is painted, the tiles in the order the rows use them, one prop a
  line, a key the editor does not edit written back as it was; a file written another way opens and
  is saved as the same room.
- The Lua line for the room (`rq.dungeon.room({ id = "mod:name", layout = "rooms/name.json" })`),
  to copy.
- Undo and redo of every change, Ctrl+S, Ctrl+Z, Ctrl+Y and Ctrl+N; the file read again when it
  changes on disk, or the window asking when there are unsaved changes.
- The Copandon and Parchment looks, sharp on a scaled monitor.
- `--check` (each file built and checked, then written and read back: the same text twice and the
  same room), `--format`, `--shot` with `--do` and `--selftest`, for checks with no one at the
  window.

Costs: nothing while the window is still (it waits for an event, or half a second to look at the
file on disk: 0 ms of CPU in 6 s); a change checked in the time RQ MOD's builder takes for it (the
Test Lab's broken layouts up to 1.6 ms, the game's rooms read into layouts 2.3 to 13.1 ms with their
props); about 220 MB in memory with the game's archives open.
