# RQ Map Editor

![A Castle room on the grid: its tiles, a dais 2 m high with a ramp up to it, the start, an exit, the spots, and RQ MOD taking it](pictures/room.png)

A window for drawing [RQ MOD](https://github.com/RQ-Modding/RQ-Mod)'s rooms of cells for Rance
Quest Magnum without typing JSON by hand.

A layout is a room as a JSON file of cells: which cells are floor and which are solid, each floor
cell's tile and height, the props, the start, the exits and the spots. A mod gives one to
`rq.dungeon.room` (its `layout`), and RQ MOD builds the room from it in one of its skins, the looks
of the game's own dungeons, at each load of the area. The editor lists a mod's layouts, draws one on
the game's grid, and writes the file back.

What it does:

- it finds the game folder and lists the game's mods, or opens a mod's folder from anywhere;
- it lists the mod's layouts (the `.json` files in its `rooms` folder) and makes a new one from a
  start (empty, a hall, a cross, a maze) in any skin;
- it draws the layout on the game's grid of 50 by 50 cells, north up, with the game's square
  marked (the cells 10 to 39, where the game's own rooms lie), and zooms and moves the view;
- it paints floor and solid cells, and each of the skin's floor tiles in a colour of its own, by
  the cell, a line, a box or a fill; two patches of one tile that touch keep their borders, so a
  second patch gets a character of its own;
- it paints the floor's height, 0 to 9 m, and ramps, on the skins that have them;
- it places the start with the way the party faces, the four exits with the cell the party arrives
  on, the spots and the wide spots;
- it places the skin's props, each drawn on its cell: a torch, a window or a door against a wall's
  face and moved along it, a rock, a tree or a stump standing in its cell, offset in it, sized and
  turned, on the floor or on the top; and it turns off the skin's own scattered props;
- in the natural skins (the Cave's, the forests', the Mountain's...), it shows each corner of the
  walls' outline as RQ MOD draws it, the wall's foot, middle and top, and moves them by hand within
  what RQ MOD takes; it sets how much the walls vary, from straight on the cells' sides to twice the
  game's, and draws them again another way;
- it changes the skin, keeping each tile and each prop the new skin has, among RQ MOD's 13 and the
  mod's own skin files (a `.json` with a `base`: its picture, floor tiles and props of its own);
- it builds and checks the room after each change as RQ MOD does when a mod calls
  `rq.dungeon.room`, with RQ MOD's own builder on the game's files, and lists the problems in RQ
  MOD's words, each marked on its cell; a click on one shows its cell;
- it draws the room it built in 3D beside the grid, as the game draws it, with Rance on the start:
  from above, slanted, or by the game's camera on a quest's map;
- it draws one of the game's own 10 rooms under the grid, from your game's files, to trace or to
  compare (only drawn, never written into the layout);
- it writes the file in one layout (the keys in RQ MOD's order, the rows from the first floor row
  to the last, one prop a line), so a file written by hand or by another program opens and is saved
  as the same room;
- it gives the mod's Lua line for the room, to copy;
- it plays the room in the running game (RQ MOD 2.75.0 or newer): a quest of RQ MOD's own on the
  room, the party on its start or on a cell, built again and walked into anew at each Play, and
  nothing of it left in the save;
- it exports the room as RQ MOD builds it for Blender, to model a room of your own on it (with the
  game's pictures from your copy: for your own use, never for a mod's release);
- it has undo and redo, and it notices when the file changes on disk;
- it has two looks, Copandon (dark, the default) and Parchment (light).

It is a fan project. AliceSoft and MangaGamer do not make or endorse it, and it contains nothing of
their games: it reads the copy on your own computer.

## Getting it

RQ MOD's package carries it since 2.75.0: `rq-map-editor.exe` is in the game's `xsystem4` folder,
beside `xsystem4.exe`. Each release here also has a zip with the program alone, for a game folder
that has RQ MOD already.

A layout needs RQ MOD 2.75.0 or newer in the game, and the editor checks it with the builder of that
version. The docs site has a guide:
[A dungeon from pieces](https://rq-modding.github.io/rq-modding-docs/guide/map-editor).

## Using it

Put it in the game's folder or in its `xsystem4` folder, or give the folder with `--game`; else it
asks for the folder once and remembers it. The left side lists the game's mods (or **Open a mod folder...** for one somewhere else) and the picked
mod's layouts; **New room...** makes one in its `rooms` folder from a start, in the skin picked.
The Skin list on the right has RQ MOD's 13 skins, then the mod's own skin files under "The mod's
skins", read by RQ MOD's builder from the mod's folder (one it refuses greyed, its reason under the
mouse); a layout on one keeps its path as its `skin`, and the tools take its floor tiles and props.

The grid is in the middle: the mouse wheel zooms on the mouse, the middle button or Space with the
left button moves the view, Home shows the whole grid. The cell under the mouse is named at the top
with its height and tile. The problems are under the grid; a click on one shows its cell.

**Grid**, **Grid and 3D** and **3D** at the top (F2 goes from one to the next) choose what the
middle shows. The 3D view draws the room RQ MOD built from the layout, with the game's own pictures
from your copy, and builds it again after each stroke; when a stroke leaves a layout RQ MOD cannot
build, the last room built stays, and the line under the view says why. **From above** looks
straight down with north at the top, as the grid does; **Slanted** from the south-west; **Map
camera** as the game's camera on a quest's map, on the party at the start. In the view the left
button turns it, the right button moves it, the wheel goes closer and a double click goes back.
**Cells** tints the floor cells (green where the start reaches them, orange where it does not),
**Markers** shows the start, the exits and the spots, **Walk mesh** where the party can walk,
**Rance** the party's figure on the start, and **Moving** plays its idle motion. The cell under
the mouse in the view is outlined on the grid, and the cell under the mouse on the grid ringed in
the view.

Under the skin, a list puts one of the game's 10 stock rooms of the skin's tileset (`ew01` to
`newsT02`, the rooms 1 to 302) under the grid: its floor tinted where the layout is solid and
outlined everywhere, read from your game's files and never written into the layout.

The tools are on the right:

- **Floor and tiles**: the left button paints with the brush (the skin's floor, one of its tiles, or
  solid), the right button paints solid. **Cell**, **Line**, **Box** and **Fill** (B, L, R and F)
  are how a press and a drag paint. **A second patch** gives the brush's tile a new character, for
  a patch of it beside another of the same tile.
- **Heights**: the floor's height in metres, or a ramp rising to the north, east, south or west (a
  ramp runs from the flat floor behind it to a higher one ahead, 2 m a cell at most). The natural
  skins have no heights.
- **Start**, **Exits**, **Spots** and **Wide spots**: the left button places one, the right button
  takes it away. An exit's arrival, the cell beside it toward the room, is outlined.
- **Props**: the skin's props, against a wall, standing on the floor or on the top, as the brush.
  The left button places the brush's prop where the mouse is (a wall's prop against the wall
  nearest it, a standing one where it points), or picks the prop under it and drags it; the right
  button takes the prop under it away. The prop picked has its controls under the list: the face it
  stands against and its shift along it (-2 to 2 m), or its offset from its cell's middle (-6 to
  6 m), its size (one, or across and up apart) and its turn (by its place, as RQ MOD turns one with
  no turn, or in degrees); Delete takes it away, Escape lets it go. **Scatter the skin's props**,
  on the skins that scatter rocks, trees or grass, is the layout's `scatter`. A prop the skin does
  not have is marked on its cell; a skin changed takes away the props it lacks (Undo puts them
  back).
- **Rough walls**, in the natural skins: each corner of the floor's outline as RQ MOD's builder
  drew it at the last change, three points a corner: the wall's foot, where the floor ends (on a
  gold line round the floor), its middle and its top, where the top begins (at the Mountain's
  cliffs the edge, the middle and the bottom). The left button takes a point and drags it, the
  right puts its corner back as the builder draws it; a corner placed by hand is filled, and is
  the layout's `corners`. A point stays within what RQ MOD takes: within its reach into the rock
  and along the wall, inside the room's square, the foot no further into the floor than 0.6 m (1.4
  at the floor's outer corner), each point at least as far into the rock as the one under it (a
  point dragged past another takes it along). Whether the walls fold round it is RQ MOD's to say,
  with the cell, at the next check; until a change RQ MOD builds, the corners stay as it last drew
  them, faded. The corner chosen has its numbers under the list (into the rock and along the wall,
  for each point) and **Put it back** (Delete); **Put them all back** clears `corners`.
  **Variation** is `rough`, how far the walls stray from the cells' sides: 1 the game's, 0 straight
  on them, 2 twice the game's. **Draw** is `seed`, another draw of the same cells (the walls, the
  scattered props, the patches on the floor and the top), **Another draw** the next. A stroke of
  floor or solid that takes a corner placed by hand off the outline takes it away, with a line at
  the top; a skin whose walls are straight takes `rough` and `corners` away (Undo puts them back).

**The room** gives the floor cells and how many the start reaches, the spots, the props, and the
room's size as built. **In the mod's Lua** is the line that gives the room to the game, such as
`rq.dungeon.room({ id = "mymod:hall", layout = "rooms/hall.json" })`.

**Export for Blender...**, under **The room**, writes the room RQ MOD builds as a `.glb` where you
pick, with its walk mesh and its markers as empties (`start.N`, `exit.E`, `spot01`...): open it in
Blender to model a room of your own on it, then give your room to `rq.dungeon.room`'s `file`. The
file holds the game's own pictures, read from your copy: it is for your own use, never for a mod's
release; put pictures of your own in their place. RQ MOD's guide
[A room of your own](https://rq-modding.github.io/rq-modding-docs/guide/mod-rooms) makes a room in
Blender.

Ctrl+S saves, Ctrl+Z and Ctrl+Y undo and redo, Ctrl+N makes a new room.

### Playing it in the game

Start the game with RQ MOD (2.75.0 or newer), with the mod in its `mods` folder, and load a save.
The pill beside **Play** finds the game on its own through RQ MOD's pipe and says what it does.

- **Play** (F5) saves the room and, from the hub, plays it in the game: RQ MOD builds the room as
  the mod's `rq.dungeon.room` would and plays it on a quest of its own, which is never on the quest
  list. Each exit leads back into the room, beside that exit, and no random fight comes. **F6**
  plays it with the party on the floor cell under the mouse, on the grid or in the 3D view.
- On that quest's map, **Play again** (F5 or F6) builds the room again from the file as saved and
  walks the party into it anew: change the room, then try it where you stand.
- **Stop** (Shift+F5) ends the play as with the escape device, back to the hub; Give Up on the map
  does the same.

The play leaves nothing in the save: the game writes no save while it plays (its autosaves at the
quest's start and end, and the suspend save, are skipped), and at its end the quest's number is
freed. The money, the items, the EXP and the quests are as they were. Play is `rqmod-ctl playroom
MOD FILE [X,Z[,F]]` (`stop`, `status`), which any program can send. Play is held back while RQ MOD
refuses the room, while the game runs the mod from another folder or does not load it, and while
the game is paused (`rqmod-ctl pause`).

### On the command line

```
rq-map-editor [--game DIR] [--mod ID | --mod-dir DIR] [--file REL] [--look copandon|parchment] [--scale F]
rq-map-editor --check [FILE...] [--dir DIR | --game DIR [--mod ID]] [--out FILE.json] [--strict]
rq-map-editor --format FILE...
rq-map-editor --shot FILE.png --game DIR [--mod ID | --mod-dir DIR] [--file REL]
              [--look copandon|parchment] [--size WxH] [--scale F] [--do ACTION]...
rq-map-editor --selftest FILE
```

- `--check` builds and checks each layout as RQ MOD does at `rq.dungeon.room`'s call, on the game's
  files (`--game`, else the folder the program is in or above it), then writes it in the editor's
  layout and reads that back: a file passes when a second write gives the same text and, when RQ
  MOD takes it, the same room is built from both. The files named, else every layout under `--dir`
  (a `.json` with `skin` and `cells`), else every mod's layouts (`--mod`: one mod's); a layout on a
  skin file is read from its mod, the folder above it (or the current one) with a `mod.json`. It
  prints each file's problems and, with `--out`, writes them as JSON. Exit 0 when RQ MOD takes each, 3 when it
  refuses one (with `--strict` also one with a note), 1 when one could not be checked or does not
  read back the same, 2 for a command line that makes no sense.
- `--format` writes the files in the editor's layout.
- `--shot` draws the window without showing it and saves it. `--do` does what the window's buttons
  do first: `tool=paint|height|start|exit|spot|wide|prop|wall`, `shape=cell|line|box|fill`,
  `brush=solid|floor|TILE`, `newpatch`, `level=0-9|^|>|v|<`, `facing=N|E|S|W`, `side=N|S|E|W`,
  `paint=X,Z[:X,Z]` and `erase=X,Z[:X,Z]` (a press there, or a drag between the two cells),
  `skin=NAME`, `undo`, `redo`, `open=REL`, `problem=N` (its row clicked), `zoom=PIXELS` (a cell's
  size), `center=X,Z`, `hover=X,Z`, `modal=unsaved|new|changed|about`, `newname=NAME`,
  `view=grid|both|3d`, `camera=above|slanted|map`, `cells=on|off`, `marks=on|off`, `walk=on|off`,
  `rance=on|off`, `moving=on|off`, `turn=YAW,PITCH` (degrees), `zoom3d=F`, `shadow=NAME|none`; the
  props: `prop=KIND` (the brush), `brushface=N|E|S|W` (the face `paint=` puts a wall's prop on),
  `place=E,N` (the brush's prop placed as a click places it, at a point in metres east of the grid's
  west edge and north of its south edge), `pick=E,N`, `select=N|none`, `dragto=E,N`, and for the
  prop picked `propface=`, `propshift=M`, `propoffset=E,N`, `propsize=F|ACROSS,UP`,
  `propturn=DEGREES|place`, `propmove=X,Z`, `delete`; `scatter=on|off`; the rough walls:
  `rough=F`, `seed=N`, `anotherdraw`, `corner=X,Z|none` (the grid's corner chosen, cell X,Z's
  south-west corner), `wallpoint=foot|middle|top`, `grab=E,N` (the point under a point in metres
  taken, as a click takes it), `wallto=E,N` (the point taken dragged there), `wallinto=A,B,C` and
  `wallalong=A,B,C` (the corner chosen's numbers, as the panel sets them), `wallback`, `wallsback`;
  and `print`,
  `printproblems`, `printlua`, `print3d` (what the 3D view shows and what it cost), `printshadow`
  (the stock room's floor cells, a row a line from the north), `printprops` (each prop and where it
  stands, and what drawing them cost), `printkinds` (the skin's props), `printskins` (the Skin list,
  each skin's floor tiles and props, a skin file RQ MOD refuses with its words) and `printwalls[=given]`
  (each corner of the walls' outline, or those placed by hand and the one chosen, and what they
  cost) on stdout. `save` and
  `new=NAME:SKIN:START` write the mod's files; nothing else is saved (but Play, which saves first).
  `export=FILE.glb` writes the room for Blender (the game's pictures from your copy: for your own
  use), a line on stdout.
  `frame` draws a frame before the actions after it (the 3D view loads its room as a frame draws
  it). The game running, asked only from the first of these: `game`, `pipe=NAME` (another pipe
  than RQ MOD's `rqmod`), `gameplay[=X,Z[,F]]` (Play, or F6 from cell X,Z facing F), `gamestop`,
  `gamewait=STATE[:SECS]` (the actions after it wait, 15 s at most, for `looking`, `off`,
  `silent`, `old`, `notloaded`, `otherdir`, `ready`, `idle`, `starting`, `playing`, `stopping`,
  `refused` or `version=X`) and `printgame` (the game, its play, the pill and why Play is held
  back, on stdout).
- `--selftest` tries painting, undo, props, the rough walls, saving and changes on disk on FILE, builds each start in
  each skin, and reads the game's 10 stock rooms of each skin's tileset. FILE must be a copy: it is
  written.

The runs that need no one (`--check`, `--format`, `--shot`, `--selftest`) print a failure to the
console and exit, never with a dialog.

## Building

Windows, with [MSYS2](https://www.msys2.org/) in its UCRT64 shell:

```
pacman -S --needed base-devel git mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-meson \
    mingw-w64-ucrt-x86_64-pkg-config mingw-w64-ucrt-x86_64-python mingw-w64-ucrt-x86_64-SDL2 \
    mingw-w64-ucrt-x86_64-libsndfile mingw-w64-ucrt-x86_64-libjpeg-turbo mingw-w64-ucrt-x86_64-libwebp \
    mingw-w64-ucrt-x86_64-libpng mingw-w64-ucrt-x86_64-libdeflate
git clone --recurse-submodules https://github.com/RQ-Modding/rq-map-editor.git
cd rq-map-editor
meson setup build --buildtype=release
ninja -C build
```

The program is `build/rq-map-editor.exe`, linked statically: it needs only Windows' own DLLs.

libjpeg-turbo 3.2.1 cannot be linked statically beside zlib (both define `z_errmsg`). Until that is
fixed, install 3.2.0:
`pacman -U https://repo.msys2.org/mingw/ucrt64/mingw-w64-ucrt-x86_64-libjpeg-turbo-3.2.0-1-any.pkg.tar.zst`.

The editor reads the game through [Rance Browser](https://github.com/RQ-Modding/rance-browser)'s
readers, the static library `rance_core`, and builds, checks and draws a layout with its 3D library
`rance_3d`, which carries copies of RQ MOD's layout builder, glTF reader and 3D renderer (each kept
the same as the engine's). Rance Browser and libsys4 are submodules in `subprojects/`; the 3D library needs
cglm, which meson fetches at its first setup (`subprojects/cglm.wrap`, cglm 0.9.7).

The window uses Windows' own fonts: Segoe UI, and Consolas for the Lua line.

## License

GPL-2.0-or-later (`COPYING`). `CREDITS.md` names what it is built from.
