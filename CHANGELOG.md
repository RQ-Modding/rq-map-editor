# Changelog

Each version, newest first.

## 1.0.0 (not released)

The first release: in RQ MOD's package since 2.75.0 (`rq-map-editor.exe` in the game's `xsystem4`
folder, beside `xsystem4.exe`), and as a zip of its own.

RQ Map Editor draws RQ MOD's rooms of cells for Rance Quest Magnum, the layouts a mod gives to
`rq.dungeon.room`, without typing JSON. It lists a mod's layouts and makes new ones from four
starts; paints the floor, the skin's floor tiles, the heights and ramps on the game's grid; places
the start, the exits, the spots and the skin's props; moves a natural skin's walls by hand; builds
and checks each change with RQ MOD's own builder on the game's files, in RQ MOD's words; draws the
room built in 3D beside the grid, and one of the game's own rooms under it; takes a mod's own skin
files; exports the room for Blender; and plays it in the running game. Versions 0.1.0 to 0.7.0
below were built and tried on the way; none of them was released.

- A workflow builds the zip at each push and publishes it as a release from a tag `v<version>`: the
  program, its README, CHANGELOG, credits and license, and the licenses of what it is built from.
- `CREDITS.md` no longer names libsndfile and the sound libraries it brings: the editor plays no
  sound, so none of them is linked in (Rance Browser's readers carry them for its own player).
- The window's title names the version with a layout open too (`hall.json - My Mod - RQ Map
  Editor 1.0.0`): it showed only with none, as its About window opens only from `--do modal=about`.
- An icon of its own, on the exe in Explorer, on the window and in the taskbar, in the place of
  the placeholder drawn by code (`res/rq-map-editor.png`, made into `res/rq-map-editor.ico`, 16
  to 256 pixels).
- The README says where to get it and links the docs' guide,
  [A dungeon from pieces](https://rq-modding.github.io/rq-modding-docs/guide/map-editor).
- **Fewer frames, and a word when another GPU shows them.** While something moved the window drew
  as many frames as it could, about 290 a second where VSync is not held. Windows draws an OpenGL
  program on its main display's GPU, so on a monitor another GPU drives each frame is copied from
  one GPU to the other, and many frames there mean long delays. Now, through Rance Browser's
  `frame.c`, it draws 60 frames a second at most, and the status line says **Frames copied between
  GPUs** when another GPU shows the window's monitor, its tip naming both GPUs and what to do. After
  the last event a still window keeps drawing 36 frames (0.6 s) before it waits: its 8 frames had
  ended before Dear ImGui's tooltip delays. `--display N` opens the window, or a `--shot`, on
  monitor N.

## 0.7.0 (not released)

A skin of the mod's own.

- **The mod's skin files in the Skin list**, after RQ MOD's 13 under "The mod's skins": each `.json`
  in the mod's folder with a `base` and no `cells` (RQ MOD 2.75.0's skin file), read by RQ MOD's
  builder from the mod's folder with its picture and models, named by its file's name and path
  (`Crypt (skins/crypt.json)`). A layout in one keeps its path as its `skin`. One RQ MOD refuses is
  greyed, its reason under the mouse and in the status line when a layout uses it; a skin file
  changed on disk is read again, as the rooms are.
- In a skin file the tools take what it gives: its floor tiles (each laid by its pattern), its
  props, the base's it keeps and its own models' meshes against the walls, standing or on the top,
  each with a colour of its own on the grid, and its base's rules (a natural base's heights at 0 m
  and its Rough walls, its stock rooms under the grid). The four starts make a room in one (`--do
  new=NAME:skins/crypt.json:hall`), and each change is built and checked with the skin file as
  RQ MOD builds it, the 3D view drawing the room in its picture.
- A skin RQ MOD refuses (or does not have) leaves the layout's floor its plain colour on the grid,
  its tiles' characters marked as before, and its words wrap under the Skin list and in the 3D
  view, where a long refusal ran past the panel's edge.
- `--check` finds each layout's mod by the `mod.json` in a folder above it (or the current one), for
  a layout on a skin file, and `--do printskins` prints the Skin list with each skin's floor tiles and props, a refused
  one with RQ MOD's words.
- Costs: nothing while the window is still; the mod's skin files read when the mod opens and when
  one changes on disk (the check's four in 0.12 to 0.90 ms each over two runs, the crypt's picture
  and props file with it); a change in a room on one checked in 0.2 to 7.0 ms, as in RQ MOD's own
  skins.

## 0.6.0 (not released)

The room for Blender.

- **Export for Blender...**, under **The room**, writes the room RQ MOD builds from the layout as a
  `.glb` where you pick: its meshes with the game's pictures read from your copy of the game, its
  walk mesh, and its markers as empties named as a room's file names them (`start.N`, `exit.E`,
  `spot01`, `wide1`), so you can model a room of your own on it in Blender and give it to
  `rq.dungeon.room`'s `file`. The file holds the game's own pictures: it is for your own use, never
  for a mod's release, and it says so in its properties, as the status line does when it is
  written. Held back while RQ MOD refuses the room. Rance Browser's 3D library writes it
  (`rb3d_layout_export`), as Rance Browser's own **Export the room for Blender** does.
- `--do export=FILE.glb` writes it from the command line, with a line on stdout (its size, its
  pictures, its markers and what it cost).
- Costs: nothing until it is asked for; an export builds the room again (as at each change) and
  writes it in 78 to 332 ms (the made hall, maze and peak and the Cave's `news01`, 661 KB to
  2.5 MB; the `news01` room 1.4 MB in the Castle's skin, 2.5 MB in the Forest's). The check script
  reads each export back with Rance Browser as a room RQ MOD takes, with the floor cells, those
  reached and the markers of the layout it came from.

## 0.5.0 (not released)

Play in the game.

- **Play** (F5) saves the room and plays it in the running game, through RQ MOD's
  `rqmod-ctl playroom`: from the hub (with a save loaded), RQ MOD builds the room as the mod's
  `rq.dungeon.room` builds it and plays it on a quest of its own, which is never on the quest list,
  holds random fights off, leads each exit back into the room beside it and leaves nothing in the
  save: no save is written while it plays, and at its end its quest's number is freed. The party
  stands on the start, or with **F6** on the floor cell under the mouse, on the grid or in the 3D
  view, facing the start's way.
- On the play's map **Play again** (F5, or F6 from a cell) builds the room again from the file as
  saved and walks the party into it anew, so a change is tried where the party stands; a room RQ
  MOD refuses is refused with its reason, and the play goes on.
- **Stop** (Shift+F5) ends the play as with the escape device: its result screen, then the hub.
  Give Up on the map ends it too.
- A pill beside the buttons says what the game is doing: not running, the mod not loaded or loaded
  from another folder (Play then held back, with the reason), running with RQ MOD's version,
  starting the play, playing (the mod and file, when another), stopping. Play is held back while RQ
  MOD refuses the room, with the count of its problems. The game's refusal, in RQ MOD's words, is
  the line under the buttons.
- The editor asks the game a little at a time, on a thread of its own, never in the window's way:
  which mods it loaded every 10 s (every 2 s while no game answers), RQ MOD's version once, and
  what plays every 4 s (every half second while a play starts, plays or stops); a still window
  wakes to draw only when what it shows of the game changes.
- `--do game`, `pipe=NAME`, `gameplay[=X,Z[,F]]`, `gamestop`, `gamewait=STATE[:SECS]` and
  `printgame` for the unattended runs; a `--shot` asks the game nothing until one of them.

## 0.4.0 (not released)

A natural skin's walls by hand.

- **Rough walls**, a tool of its own in the natural skins (the Cave's, the Water Cave's, the Snow's,
  the forests', the Waterside's, the Mountain's): each corner of the floor's outline as RQ MOD's
  builder drew it at the last change, its three points drawn on the grid: the wall's foot, where
  the floor ends, on a gold line round the floor; its middle; its top, where the top begins, on a
  pale line round the gold one. At the Mountain's cliffs they are the edge, the middle and the
  bottom.
  - The left button takes a point and drags it; the corner is then placed by hand (filled), the
    layout's `corners`, its numbers to the centimetre. The right button puts it back as the builder
    draws it. A press to a release is one step of undo; RQ MOD builds and checks the room at the
    release.
  - A point stays within what RQ MOD takes: within the corner's reach on each axis (across a
    straight wall 3 m into deep rock and 1.7 m into a strip one cell wide, 1.6 m along it; at a
    corner of the floor 3 m or 1.5 m each way; the cliffs' further), a centimetre inside it, and
    inside the room's square; the foot at most 0.6 m into the floor (1.4 at the floor's outer
    corner); each point at least as far into the rock as the one under it, a point dragged past
    another taking it along (its place along the wall drawn in where that would take it past its
    reach). Whether the walls fold round the corner is RQ MOD's to say at the check, with the
    cell; until a change it builds, the corners stay as it last drew them, faded, with a line in the
    panel.
  - The corner chosen has its numbers under the list, into the rock and along the wall for each
    point, its kind and its rock (two cells deep or one cell wide), and **Put it back** (Delete;
    Escape lets it go). The point under the mouse names its corner and its numbers.
  - **Variation** is the layout's `rough` (0 to 2, by 0.05; 1, the game's, writes nothing),
    **Draw** its `seed` (0 to 999999; 0 writes nothing), **Another draw** the next seed. **Put them
    all back** clears `corners`.
- The layout's `rough`, `seed` and `corners` are read and written in RQ MOD's order (after
  `scatter`), the corners one a line, `{ "at": [25, 14], "into": [-0.6, 0.2, 2.99], "along": 0.4 }`.
- A stroke of floor or solid that takes a corner placed by hand off the floor's outline takes it
  away, with a line at the top (not in the Waterside, whose stream past an exit RQ MOD counts as
  floor to the outline: there RQ MOD's check names it). A skin whose walls are straight takes
  `rough` and `corners` away, with a line; Undo puts them back.
- `--do` takes `tool=wall`, `rough=`, `seed=`, `anotherdraw`, `corner=`, `wallpoint=`, `grab=`,
  `wallto=`, `wallinto=`, `wallalong=`, `wallback` and `wallsback`, and prints with `printwalls`;
  `--selftest` drags, sets and puts back a corner within RQ MOD's limits, sets the variation and the
  draw, and paints the floor round a corner placed by hand.
- Rance Browser's 3D library at RQ MOD 2.75.0's builder with `rough`, `seed`, `corners` and
  `rq_layout_corners`, the corners as the builder drew them.

Costs, measured on the Cave's cross (88 corners):

- **A check** finds the corners as the builder drew them (`rq_layout_corners`) in 0.03 to 0.05 ms,
  only in a natural skin; a built skin's check is as before.
- **The grid** draws the corners' handles in 0.05 ms a frame, only with the Rough walls tool, and
  finds the point under the mouse in under a microsecond.
- **A drag** writes the layout's text at each move and builds the room once, at the release, as a
  prop's drag does.

## 0.3.0 (not released)

The props.

- **Props**, a tool of its own: the skin's props, grouped against a wall, standing on the floor and
  on the top, as the brush, each in a colour of its own. The left button places the brush's prop
  where the mouse is, or picks the prop under it and drags it; the right button takes it away; a
  press to a release is one step of undo.
  - A wall's prop (a torch, a window, a door, a pillar, a plant, a poster, the Building's doors,
    shutters and graffiti) goes against the wall nearest the mouse: of the floor cells round it, the
    side whose neighbour is solid. A mesh slides along its face by its shift (-2 to 2 m, in steps of
    0.05 m); a square of the wall's picture takes its whole face, or two for a double door.
  - A standing prop (a rock, grass, a stump, a tree on the top) stands where the mouse puts it: its
    cell and its offset from the cell's middle, in steps of 0.05 m, none within 0.25 m of it.
  - The prop picked has its controls under the list: its face and shift, or its offset, its size
    (one, or across and up apart, 0.1 to 4) and its turn (by its place, as RQ MOD turns a prop with
    no turn, or -180 to 180 degrees). The grid draws it as it slides; the room is built and checked
    when the slider is let go. Delete takes it away, Escape lets it go.
  - On the grid a wall's prop is a bar along its face inside its cell, a standing one a disc of its
    size (a triangle on the top) with a tick for its turn; the prop picked is framed, the one under
    the mouse ringed, the brush's drawn faint where a click would put it, and a prop the skin does
    not have marked on its cell. The cell under the mouse names its props at the top.
- **Scatter the skin's props**, on the skins that scatter rocks, trees or grass: off writes
  `"scatter": false`.
- The props are written one a line, `{ "kind": "torch", "at": [21, 29], "face": "N" }`, their keys in
  one order. A number the editor does not change and a key it does not know are kept as the file
  gives them.
- A skin changed takes away the props it lacks, and a `scatter` that says nothing on a skin that
  scatters nothing, with a line at the top; Undo puts them back.
- `--do` takes `tool=prop`, `prop=`, `brushface=`, `place=`, `pick=`, `select=`, `dragto=`,
  `propface=`, `propshift=`, `propoffset=`, `propsize=`, `propturn=`, `propmove=`, `delete` and
  `scatter=`, and prints with `printprops` and `printkinds`; `--selftest` places, finds, drags,
  changes and takes away props in a built skin and a natural one.

Costs, measured on a room with 1000 small rocks (RQ MOD takes 1024 at most):

- **The grid** draws them in 0.43 to 0.75 ms a frame, and finds the prop under the mouse in 0.13 to
  0.15 ms. A first try that walked the list by its index took 8.8 and 8.4 ms, as each step counted
  the list from its start.
- **A still window** draws nothing: 0 ms of CPU in 20 s on the 1000 rocks (16 ms, the timer's step,
  at most). Since 0.1.0 the half-second wake that looks at the file on disk drew a whole frame, two
  a second, under the timer's step on a small room but 16 to 31 ms in 6 s with the rocks; it now
  looks at the file and draws only when it changed.
- **A change** is checked by RQ MOD's builder in 18.6 to 22.0 ms with the 1000 rocks, 1.2 to 4.6 ms
  on the hall's and the cross's few props; the room loads in the 3D view in 25 ms.
- **The skins' props** are read from the builder's table once a skin.

## 0.2.0 (not released)

The room in 3D beside the grid, and the game's own rooms under it.

- **Grid**, **Grid and 3D** and **3D** at the top (F2 goes from one to the next): the room RQ MOD
  builds from the layout drawn as the game draws it, with the game's pictures from the player's copy
  and Rance's figure on the start, by Rance Browser's room view. It is built again after each stroke;
  a stroke that leaves a layout RQ MOD cannot build keeps the last room built, with the reason under
  the view. **From above** (north at the top, as on the grid), **Slanted**, or **Map camera** (the
  game's camera on a quest's map, on the party at the start); the left button turns the view, the
  right button moves it, the wheel goes closer, a double click goes back. **Cells**, **Markers**,
  **Walk mesh**, **Rance** and **Moving** (its idle motion). The cell under the mouse in the view is
  outlined on the grid and named at the top; the cell under the mouse on the grid is ringed in the
  view. The choices are kept in the settings.
- The game's pictures are decoded once, at the first room that needs them, and each room built after
  a stroke loads with copies of them.
- **A game room under the grid**: one of the game's 10 stock rooms of the skin's tileset (`ew01` to
  `newsT02`, the rooms 1 to 302), its floor cells read from the player's game files (its walk mesh
  under each cell's middle, as RQ MOD finds a room's floor), tinted where the layout is solid and
  outlined over everything, to trace or to compare. It is only drawn, never written into a layout.
- `--do` takes `view=`, `camera=`, `cells=`, `marks=`, `walk=`, `rance=`, `moving=`, `turn=`,
  `zoom3d=`, `shadow=`, and prints with `print3d` and `printshadow`; `--selftest` reads the 10 stock
  rooms of each skin's tileset.

Costs, measured:

- **A still window** draws nothing: 0 ms of CPU in 6 s with the room in 3D. The view draws when
  something changes, in 0.1 to 0.3 ms, and each frame only while Moving is on.
- **The view**:
  - It is made when it is first shown, in 32 to 35 ms; with **Grid** alone it is never made.
  - A room loads in 14 to 34 ms the first time, Rance's figure with it (the game's model list read
    once, in 3.5 ms).
  - A room built after a stroke loads in about 9 ms, with the game's pictures kept (1.0 to 2.9 MB).
- **Memory**: the view and its first room take 44 to 51 MB, so the editor holds 196 to 207 MB at
  1280 by 800, and about 250 MB in a window with the game's Cave room.
- **A game room under the grid**: its cells read in about 2.5 ms the first time it is shown.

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
