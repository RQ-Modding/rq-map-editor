/* RQ Map Editor: a window to lay out RQ MOD's rooms of cells for Rance Quest Magnum.
 *
 * A layout is a mod's room as a JSON file of cells (rq.dungeon.room's layout, RQ MOD 2.75.0): rows
 * of floor and solid cells in one of RQ MOD's skins, floor tiles, heights and ramps, the start, the
 * exits and the spots. The editor lists a mod's layouts (the .json files in its rooms folder), shows
 * one as the game's 50 by 50 grid of 4 m cells from above, paints it with a few tools and writes it
 * back in one layout of its own. After each change it builds and checks the room with RQ MOD's own
 * builder and checks (Rance Browser's 3D library, rb3d.h), on the player's game files, so it says
 * what RQ MOD says. It reads the game folder through Rance Browser's readers (core.h) and draws with
 * Dear ImGui (cimgui). */
#ifndef EDITOR_H
#define EDITOR_H

#include "core.h"
#include "cJSON.h"

#define APP_NAME "RQ Map Editor"
#define APP_EXE "rq-map-editor"

#ifndef EDITOR_VERSION
#define EDITOR_VERSION "0.0.0"
#endif
#ifndef EDITOR_BUILD_NOTE
#define EDITOR_BUILD_NOTE ""
#endif

#define ROOM_SCHEMA "https://rq-modding.github.io/rq-modding-docs/schemas/room.schema.json"

/* Dear ImGui's colour macros, which cimgui's C header leaves out. */
#ifndef IM_COL32
#define IM_COL32(r, g, b, a) (((ImU32)(a) << 24) | ((ImU32)(b) << 16) | ((ImU32)(g) << 8) | (ImU32)(r))
#define IM_COL32_WHITE IM_COL32(255, 255, 255, 255)
#endif

/* A size in the layout at the display's scale (1 for --shot unless --scale says otherwise). */
#define S(x) ((float)(x) * CORE.scale)

/* ---- the looks (look.c, the scene editor's) ---- */

enum look_id { LOOK_COPANDON, LOOK_PARCHMENT, LOOK_COUNT };

enum col {
	C_PAGE, C_BG, C_PANEL, C_CHILD, C_RAISE, C_BORDER, C_LINE,
	C_TEXT, C_DIM, C_FAINT,
	C_ACCENT, C_ACCENT_HI, C_ACCENT_INK,
	C_BTN, C_BTN_HI, C_FIELD, C_FIELD_B,
	C_SEL, C_SEL_BAR, C_HOVER, C_TITLE,
	C_BAD, C_WARN, C_OK, C_PLAY,
	C_T_LINE, C_T_PIC, C_T_SND, C_T_FLOW, C_T_DATA, C_T_NOTE,
	C_MODAL_DIM,
	C_COUNT
};

extern int LOOK;
extern const char *const look_keys[LOOK_COUNT];    /* "copandon", "parchment" */
extern const char *const look_names[LOOK_COUNT];   /* "Copandon", "Parchment" */
int look_find(const char *key);
void look_apply(int look);
ImU32 col(int c);
ImU32 col_a(int c, float alpha);
ImVec4_c colv(int c);

extern ImFont *F_UI, *F_BOLD, *F_GAME, *F_MONO;
#define UI_SIZE 17.0f
#define GAME_SIZE 18.0f
#define MONO_SIZE 15.0f
void fonts_load(const char *game_font);

/* ---- a layout (layout.c) ---- */

#define GRID 50            /* the game's grid of cells, as rq.dungeon.grid counts them */
#define LAYOUT_READ_MAX (64u * 1024 * 1024)   /* the most RQ MOD reads of a mod's file */
#define SQUARE_LO 10       /* the game's 30 by 30 square of a room: cells 10 to 39 each way */
#define SQUARE_HI 39
#define MAX_MARKS 64       /* spots or wide spots the editor holds (the game takes 25 and 5) */
#define GAME_SPOTS 25
#define GAME_WIDE 5

enum side { SIDE_N, SIDE_S, SIDE_E, SIDE_W };   /* rq_glb_marks' order */
extern const char SIDE_CHARS[4];                /* "NSEW" */

/* The keys of a layout, in the order the editor writes them. */
enum key {
	K_SCHEMA, K_SKIN, K_AT, K_CELLS, K_LEVELS, K_TILES, K_PROPS, K_SCATTER, K_ROUGH, K_SEED, K_CORNERS,
	K_START, K_EXITS, K_SPOTS, K_WIDE, K_COUNT
};
extern const char *const KEY_NAMES[K_COUNT];

struct layout {
	char skin[64];                 /* its skin's name, as the file gives it */
	char cell[GRID * GRID];        /* x + GRID * z: '#' solid, '.' the skin's floor, else a character of tiles */
	char level[GRID * GRID];       /* on a floor cell: '0' to '9' (m) or a ramp's arrow '^' '>' 'v' '<' */
	char tile[128][48];            /* a character's floor tile ("" for none) */
	bool has_start;
	int sx, sz;
	char facing;                   /* 'N', 'E', 'S' or 'W'; 0 when the file gives none (south) */
	bool has_exit[4];
	int ex[4], ez[4];
	int nspots, spots[MAX_MARKS][2];
	int nwide, wide[MAX_MARKS][2];
	cJSON *props, *scatter;        /* kept as the file gives them */
	cJSON *rough, *seed, *corners; /* a natural skin's walls (walls.c), kept as the file gives them */
	cJSON *raw[K_COUNT];           /* a key the editor could not read, written back as it was */
	cJSON *extra;                  /* keys RQ MOD does not know, in their order (an object), or NULL */
	char note[256];                /* what reading changed (rows made one length), or "" */
};

void layout_init(struct layout *l, const char *skin);    /* every cell solid, no marker */
void layout_free(struct layout *l);
/* Reads a layout's text into l. False with *why when the editor cannot show it (not JSON, not an
 * object, no rows of cells); a key it cannot read is kept as it is (l->raw). */
bool layout_parse(const char *text, struct layout *l, char *why, size_t n);
/* The editor's one layout of a file (malloc'd, ends in a newline): its keys in KEY_NAMES' order, a
 * row a line, the rows cropped to the floor cells and one solid cell round them, with "at". */
char *layout_write(const struct layout *l);
/* Reads a file as the loader does: a byte-order mark skipped, at most 1 MB. */
char *layout_read_file(const char *path, size_t *len, char *why, size_t n);
bool layout_is_floor(const struct layout *l, int x, int z);
int layout_floor_count(const struct layout *l);
bool layout_uses_levels(const struct layout *l);   /* a floor cell not at '0' */
/* The tile a cell shows (index in the skin's floors, 0 for '.'), or -1 for solid or unknown. */
int layout_cell_tile(const struct layout *l, int skin, int x, int z);
/* The character the editor paints a skin's floor tile k with: the one tiles gives it, else a new one
 * (fresh: always a new one, for a patch tile's second patch); 0 when none is left. */
char layout_tile_char(struct layout *l, int skin, int k, bool fresh);
/* The skin moved to another: each tile kept where the new skin has one of its name, else the
 * skin's floor. */
int layout_set_skin(struct layout *l, const char *skin);   /* the props it took away */
/* The marker on a cell: 0 none, 'S' start, 'N'/'s'/'E'/'W' an exit (lower s for south), 'p' a spot,
 * 'w' a wide spot; *index the spot's or wide spot's. */
int layout_mark_at(const struct layout *l, int x, int z, int *index);
void layout_remove_mark(struct layout *l, int x, int z);

/* The skins RQ MOD builds (rq_layout.h), by index. */
int skin_count(void);
const char *skin_name(int i);
int skin_find(const char *name);   /* -1 when unknown */
bool skin_rough(int i);
int skin_floors(int i);
const char *skin_floor_name(int i, int k);
const char *skin_floor_pattern(int i, int k);
int skin_kind(int i);
const char *skin_title(int i);     /* "Castle", "Crypt (skins/crypt.json)" */
/* The mod's own skins come after RQ MOD's: its skin files (a JSON object with "base" and no "cells"
 * anywhere in its folder), each read as RQ MOD's builder reads one alone (rq_layout_read_skin), its
 * name its path from the mod's folder. skins_scan gives them (rooms_scan calls it; a file read again
 * when its time or size changes); skins_generation changes when they do. */
bool skin_own(int i);
const char *skin_refused(int i);   /* a skin file RQ MOD refuses: its first error; else NULL */
int skin_base(int i);              /* RQ MOD's skin whose rules it takes (itself for RQ MOD's) */
struct rq_layout_skin;
struct rq_layout_prop_info;
bool skin_rq(int i, struct rq_layout_skin *s);
bool skin_prop_rq(int i, int k, struct rq_layout_prop_info *p);
void skins_scan(const char *dir, int n, const char *const *rels, const long long *mtimes, const long long *sizes);
int skins_generation(void);
const char *skins_mod_dir(void);
double skin_read_ms(int i);  /* a mod skin file: what reading it took, ms */   /* the mod's folder they were read from ("" none) */

/* The starting layouts (starters.c): ours, laid out for any skin. */
enum starter { START_EMPTY, START_HALL, START_CROSS, START_MAZE, START_COUNT };
extern const char *const starter_names[START_COUNT];
extern const char *const starter_titles[START_COUNT];
/* A starter's text in a skin (malloc'd): its tiles kept where the skin has them. */
char *starter_text(int starter, const char *skin);

/* ---- the check (check.c) ---- */

struct problem_row {
	bool error;
	char *text;
	int x, z;     /* its cell, or -1 */
};

struct check {
	bool done;
	bool taken;
	bool built;
	int nerrors, nnotes;
	struct problem_row *rows;
	int nrows;
	int floor, reached;
	double ms;
	char skin[64];
	int light_side, triangles, walls, top;
	unsigned char bad[GRID * GRID];   /* 1 for a cell an error names */
	/* a natural skin's corners as the builder drew them (rq_layout_corners), when it built the room */
	struct rq_layout_corner *corners;
	int ncorners;
	int x0, z0, x1, z1;   /* the room's square */
	double corners_ms;
};

/* Builds and checks a layout's text as RQ MOD does at its call (rb3d_layout_check on the game's
 * ReignData.red). */
void check_text(const char *text, size_t len, const char *name, struct check *out);
/* The same, the result kept in *keep (rb3d_layout_result_free) for the 3D view to load its room: built
 * with the builder's calls that keep the game's pictures (check_game), which live as long as the
 * program. */
struct rb3d_layout_result;
void check_text_keep(const char *text, size_t len, const char *name, struct check *out,
                     struct rb3d_layout_result *keep);
/* The builder's calls on the game's ReignData.red with its pictures decoded once and kept
 * (rb3d_layout_game_kept), or NULL without the game. */
struct rq_layout_game;
const struct rq_layout_game *check_game(void);
void check_free(struct check *c);

int run_check(int nfiles, char **files, const char *dir, const char *game_dir, const char *mod, const char *out,
              bool strict);
int run_format(int argc, char **argv, int from);
int run_selftest(const char *path);

/* ---- the mods and their rooms (mods.c) ---- */

struct mod {
	char id[128];
	char name[256];
	char dir[1024];
	bool outside;
};

struct room_file {
	char rel[512];      /* rooms/crypt.json */
	char path[1600];
	char name[128];     /* crypt */
	bool layout;        /* a layout: a "skin" and "cells" */
	char why[256];      /* why it is not one */
	char skin[64];
	long long mtime, size;
	bool skin_file;     /* a skin file of the mod's own: "base" and no "cells" */
};

extern struct mod *MODS;
extern int NMODS;
extern struct room_file *ROOMS;
extern int NROOMS;
void mods_scan(const char *game_dir, const char *outside_dir);
int mod_find(const char *id_or_dir);
bool mod_read(const char *dir, struct mod *m);
void rooms_scan(const struct mod *m);
int room_find(const char *rel);
bool file_stat(const char *path, long long *mtime, long long *size);
bool room_name_ok(const char *name);   /* letters, digits, - and _ */

/* ---- the window (ui.c, grid.c) ---- */

enum tool { TOOL_PAINT, TOOL_HEIGHT, TOOL_START, TOOL_EXIT, TOOL_SPOT, TOOL_WIDE, TOOL_PROP, TOOL_WALL, TOOL_COUNT };
enum shape { SHAPE_CELL, SHAPE_LINE, SHAPE_BOX, SHAPE_FILL, SHAPE_COUNT };
/* What the middle of the window shows: the grid, the grid and the 3D view side by side, the 3D view. */
enum view_mode { VIEW_GRID, VIEW_BOTH, VIEW_3D, VIEW_COUNT };
extern const char *const view_keys[VIEW_COUNT];     /* "grid", "both", "3d" */

struct ui {
	bool shot;
	bool quit;
	bool do_again;
	unsigned frame;
	char game_dir[1024];
	int mod;                    /* in MODS, or -1 */
	char rel[512];              /* the open file, from the mod's folder, or "" */
	char path[1600];
	struct layout doc;
	char *saved;                /* the text as saved (or read), to compare */
	char *text;                 /* the document's text now */
	long long mtime, size;      /* the file's on disk when read or saved */
	char *edit_before;          /* the text before the change being made */
	char **undo;                /* texts before each change */
	int nundo, cap_undo;
	char **redo;
	int nredo, cap_redo;
	struct check check;
	/* the tools */
	int tool, shape;
	char brush;                 /* the cell paint: '#', '.' or a tile's character */
	int brush_tile;             /* the skin's floor tile the brush paints, -1 solid */
	char level;                 /* the height tool's level or arrow */
	char facing;                /* the start's facing */
	int exit_side;
	int prop_brush;             /* the skin's prop the Props tool places (props.c's skin_prop), or -1 */
	int prop_sel;               /* the layout's prop chosen, or -1 */
	char prop_face;             /* the face a --do paint= puts a wall's prop on */
	int wall_x, wall_z;         /* the corner the Rough walls tool chose, or -1 */
	/* the grid's view */
	float zoom;                 /* pixels a cell at scale 1 */
	float pan_x, pan_y;         /* the grid's middle's offset from the view's middle */
	bool fit;                   /* fit the grid at the next frame */
	bool fit_room;              /* frame the room's floor and markers at the next frame */
	int hover_x, hover_z;       /* the cell under the mouse (on the grid or in the 3D view), or -1 */
	int look_x, look_z;         /* the cell under the mouse in the 3D view at the last frame, or -1 */
	int view;                   /* enum view_mode */
	int shadow;                 /* the game's stock room drawn under the grid (stock.c), or -1 */
	int sel_x, sel_z;           /* a cell a problem's click shows, or -1 */
	unsigned sel_frame;
	int problem;                /* the problem row clicked, or -1 */
	char status[512];
	unsigned status_frame;
	int modal;                  /* enum modal */
	int after_modal;            /* what to do once the unsaved question is answered */
	char pending_rel[512];
	int pending_mod;
	/* the new room's dialog */
	char new_name[128];
	int new_skin, new_starter;
	char new_why[256];
};

enum modal { MODAL_NONE, MODAL_UNSAVED, MODAL_NEW, MODAL_CHANGED, MODAL_ABOUT };
enum after { AFTER_NONE, AFTER_QUIT, AFTER_OPEN, AFTER_NEW, AFTER_MOD };

extern struct ui UI;

void ui_init(const char *game_dir, const char *mod_dir, const char *mod, const char *file);
void ui_frame(void);
bool ui_wants_quit(void);
bool ui_animating(void);
bool ui_poll_disk(void);
void ui_title(char *out, size_t n);
void ui_status(const char *fmt, ...);
bool ui_do(const char *action);
/* A change to UI.doc: begin keeps the text before it; end writes the text again and, when it
 * changed, makes the change a step of undo and checks the room. Whether it changed. */
void doc_edit_begin(void);
bool doc_edit_end(void);
bool doc_dirty(void);
bool doc_open(int mod, const char *rel);
bool doc_open_path(const char *path);
bool doc_save(void);
void doc_undo(void);
void doc_redo(void);
void doc_set_skin(const char *skin);
/* The open file looked at on disk: read again when it changed and nothing is unsaved, else the
 * question. Whether it changed. */
bool doc_poll_disk(void);
char *lua_line(void);          /* malloc'd */

void grid_draw(void);          /* the grid in the space left, its tools on the mouse */
void grid_center(int x, int z);
/* A tool applied to cells as a stroke does (for --do and the self-test): a shape from (x0, z0) to
 * (x1, z1). True when something changed. */
bool grid_apply(int tool, int shape, int x0, int z0, int x1, int z1, bool erase);
/* The Props tool as the mouse uses it, at a point of the grid in metres (east of its west edge,
 * north of its south edge), each one step of undo: the brush's prop placed (its index, or -1), a
 * prop moved as a drag moves it, the prop under a point (-1 for none). */
int grid_prop_place(double e, double n);
bool grid_prop_move(int i, double e, double n);
int grid_prop_at(double e, double n);
double grid_props_ms(void);    /* the props drawn on the grid at the last frame */
double grid_walls_ms(void);    /* the corners' handles drawn at the last frame */
/* The Rough walls tool's handle at a point of the grid (metres), as the mouse finds it: whether one is
 * there, its corner and point (0 foot, 1 middle, 2 top). */
bool grid_wall_at(double e, double n, int *x, int *z, int *t);

/* ---- the props (props.c) ---- */

/* A skin's prop as RQ MOD's builder gives it (rq_layout_skin_prop). */
struct prop_kind {
	const char *name;    /* NULL: none */
	bool mesh;           /* one of the game's meshes; else a square of the wall's picture */
	bool free;           /* standing in its cell (no face); else against a wall */
	bool top;            /* standing on the top, in a solid cell */
	bool light;          /* lights the floor round it */
	bool scattered;      /* the skin scatters it */
	float width;         /* m: along the wall, or a standing one's across */
	int faces;           /* a wall's tile: the faces it takes (1 or 2) */
};
int skin_props(int skin);
bool skin_prop(int skin, int k, struct prop_kind *out);
int skin_prop_find(int skin, const char *name);   /* -1 when the skin has none so named */
bool skin_scatters(int skin);

/* A layout's prop as the editor reads it (its numbers as the file gives them). */
struct prop {
	int index;           /* in the layout's props */
	bool ok;             /* an object with a kind and a cell, each key of the right kind */
	bool other;          /* a key the editor does not know (kept; RQ MOD refuses it) */
	char kind[48];
	bool has_at;
	int x, z;
	char face;           /* 'N', 'E', 'S' or 'W'; 0 for a standing prop */
	bool has_shift, has_offset, has_turn;
	double shift;        /* m along the wall */
	double east, north;  /* m from the cell's middle */
	int nsize;           /* 0 none, 1 a number, 2 across and up */
	double across, up;
	double turn;         /* degrees */
};
bool props_editable(const struct layout *l);     /* no props, or a list of them */
int props_count(const struct layout *l);
bool prop_get(const struct layout *l, int i, struct prop *out);
bool prop_read(const cJSON *o, int i, struct prop *out);   /* one of the props' objects, the i-th */
/* The layout's props in turn: for (const cJSON *o = PROPS_FIRST(l); o; o = o->next) */
#define PROPS_FIRST(l) ((l)->props && cJSON_IsArray((l)->props) ? (l)->props->child : NULL)
bool prop_put(struct layout *l, const struct prop *p);   /* p's object written back, in one order */
int prop_add(struct layout *l, const char *kind, int x, int z, char face);   /* its index, or -1 */
void prop_remove(struct layout *l, int i);
/* Where a prop stands on the grid, in metres east and north of its south-west corner: a standing
 * prop's point (e0, n0 = e1, n1), a wall's prop's line along its face. k may be NULL. */
void prop_place(const struct prop *p, const struct prop_kind *k, double *e0, double *n0, double *e1, double *n1);
double prop_radius(const struct prop *p, const struct prop_kind *k);   /* a standing prop's, m */
/* The prop at a point of the grid (metres), within reach metres, or -1. */
int prop_hit(const struct layout *l, int skin, double e, double n, double reach);
/* The props on a cell named ("torch (N), rock"); how many. */
int props_on_cell(const struct layout *l, int x, int z, char *out, size_t n);
/* The props a skin lacks taken away (a kind it has not, or against a wall where it stands); how many. */
int props_keep_skin(struct layout *l, int skin);
double round_to(double v, double step);

/* ---- a natural skin's walls by hand (walls.c) ---- */

/* The layout's "rough" (1, the game's, without it), "seed" (0 without it) and "corners", each read as
 * RQ MOD's builder reads them; set back to the default the key goes. */
double walls_rough(const struct layout *l);
void walls_set_rough(struct layout *l, double v);
int walls_seed(const struct layout *l);
void walls_set_seed(struct layout *l, int v);
/* A corner the layout places by hand, as the file gives it. */
struct hand {
	int index;           /* in the layout's corners */
	bool ok;             /* an object with at and into, each of the right kind, no other key */
	int x, z;            /* the grid's corner: cell x,z's south-west corner */
	double into[3], along[3];
};
bool walls_editable(const struct layout *l);   /* no corners, or a list of them */
int walls_count(const struct layout *l);
bool walls_get(const struct layout *l, int i, struct hand *out);
int walls_find(const struct layout *l, int x, int z);   /* the corner given at x,z, or -1 */
/* h written as the layout's corner at h->x, h->z, replacing the one there or added after the others,
 * its numbers to the centimetre; along left out when 0. */
void walls_put(struct layout *l, const struct hand *h);
bool walls_remove(struct layout *l, int x, int z);
int walls_remove_all(struct layout *l);
bool walls_on_outline(const struct layout *l, int x, int z);
/* The corners no longer on the floor's outline taken away (a cell stroke); how many. */
int walls_keep_outline(struct layout *l);
/* A skin whose walls are straight: rough and corners taken away; how many keys. */
int walls_keep_skin(struct layout *l, int skin);

/* The corners as RQ MOD's builder drew them at the last check that built the room (rq_layout_corners),
 * the layout's own corners in their place from the layout as it is now; NULL when there are none or
 * the cells or the skin changed since. *stale: the last check did not build the room (shown faded). */
struct rq_layout_corner;
struct check;
void walls_took(const struct check *c, const struct layout *l);   /* a check made: its corners kept if it built */
const struct rq_layout_corner *walls_shown(const struct layout *l, int *n, bool *stale);
const struct rq_layout_corner *walls_corner_at(const struct layout *l, int x, int z);
/* A corner's point t (0 foot, 1 middle, 2 top) moved to e, n (m east and north on the grid) as the
 * builder's checks allow: within its reach and the room's square, the foot no further into the floor
 * than RQ MOD takes, the points under and over it pushed to keep their order; the corner placed by
 * hand from its drawn points when it was not. Whether the layout changed. */
bool walls_move(struct layout *l, int x, int z, int t, double e, double n);
/* The same for its numbers as the panel gives them: into for each point, along for each point. */
bool walls_set(struct layout *l, int x, int z, const double into[3], const double along[3], int moved);
extern const char *const WALL_POINTS[3];   /* "foot", "middle", "top" */

/* ---- the 3D view (view3d.c) ---- */

/* The newest check's result (NULL: no room), the view's from now on: its room loaded at the view's
 * next frame, the room shown before it let go then. */
void view3d_take(struct rb3d_layout_result *r);
void view3d_panel(void);       /* the view and its controls in the space left */
bool view3d_animating(void);   /* the view draws each frame (Rance moving) */
void view3d_load_settings(void);
/* A --do action of the view's (camera=, cells=, turn=, print3d...): whether key is one; *ok whether
 * it did something. */
bool view3d_do(const char *key, const char *val, bool *ok);

/* ---- the game's stock rooms as a shadow under the grid (stock.c) ---- */

#define STOCK_COUNT 10     /* the game's 10 stock layouts, the same cells in each tileset */
const char *stock_name(int i);    /* "news01" */
int stock_number(int i);          /* the game's room number, 201 */
int stock_find(const char *name); /* -1 when none */
/* The stock room i of a skin's tileset: its floor cells (x + GRID * z), read from the player's game
 * files once and kept; the floor cells' count, or -1 when the room has no walk mesh. */
int stock_cells(int skin, int i, const unsigned char **cells);

/* ---- the game's pipe (pipe.c, RQ Scene Editor's): RQ MOD's \\.\pipe\rqmod, on a thread of its own ---- */

enum { PIPE_ANSWER, PIPE_NO_GAME, PIPE_NO_ANSWER };

struct pipe_answer {
	int id, tag;
	int how;       /* PIPE_*: an answer, no game has the pipe, or it stayed busy or broke */
	char *text;    /* the answer without its last line end (malloc'd), or NULL */
	unsigned long pid;   /* the game's process, 0 when unknown */
};

/* A command queued (a line of RQ MOD's words): its id, or 0 when it is too long or the queue is
 * full. Its answer comes back from pipe_take, in order. */
int pipe_send(int tag, const char *line);
bool pipe_take(struct pipe_answer *out);
int pipe_waiting(void);
size_t pipe_line_max(void);                 /* the longest line the game reads */
void pipe_set_name(const char *name);       /* another pipe than rqmod (--do pipe=NAME) */

/* ---- the game running (game.c): Play and Stop, through rqmod-ctl playroom ---- */

enum { GAME_LOOKING, GAME_OFF, GAME_SILENT, GAME_OLD, GAME_NO_MOD, GAME_OTHER_DIR, GAME_READY };
enum { PLAY_IDLE, PLAY_STARTING, PLAY_PLAYING, PLAY_STOPPING };

/* Once a frame: the open mod (its id and folder) and file; asks the game a little at a time. */
void game_frame(const char *mod, const char *mod_dir, const char *rel);
/* While the window is still: the game's answers taken and the next question asked as at a frame;
 * whether the window should draw (what it shows of the game changed). */
bool game_poll(void);
void game_enable(bool on);                  /* --shot: off until an action asks for the game */
int game_state(void);                       /* GAME_* */
const char *game_version(void);             /* RQ MOD's, "" until known */
bool game_paused(void);                     /* rqmod-ctl pause */
/* What plays in the game (PLAY_*), and its mod, file and quest (NULL and 0 when idle). */
int game_play_state(const char **mod, const char **file, int *quest);
/* Play the open file (saved): the party on its start, or on cell x,z (x < 0: none) facing f ('N', 'E',
 * 'S', 'W', or 0 for the start's way). False and why when it cannot be sent. */
bool game_play(int x, int z, char f, char *why, size_t n);
void game_stop(void);
bool game_play_known(void);                 /* whether the game said what plays */
const char *game_refused(void);             /* the game's last refusal of a Play or a Stop, or "" */
/* The pill in the top bar: its text, its colour (enum col) and its tip. */
void game_pill(char *out, size_t n, int *colour, char *tip, size_t tn);

/* ---- Windows (win.c) ---- */

bool win_exe_dir(char *out, size_t n);
void win_init(void);
bool win_relaunch(const char *game_dir);
bool win_replace(const char *from, const char *to);
bool win_stat(const char *path, long long *mtime, long long *size);
double win_memory_mb(void);    /* the program's working set */
const char *settings_get(const char *key);
void settings_set(const char *key, const char *value);
bool win_pick_folder(const char *title, char *out, size_t n);
/* The system's window to save a file: name the name it starts with, ext its kind ("glb"); the path
 * picked (UTF-8) in out, false when the creator cancels. */
bool win_pick_save(const char *title, const char *name, const char *ext, char *out, size_t n);
void win_message(const char *title, const char *text);
void win_attach_console(void);
const char *path_shown(const char *path, char *out, size_t n);

#endif /* EDITOR_H */
