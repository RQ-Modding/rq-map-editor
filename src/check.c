/* The check: a layout built and checked as RQ MOD does at rq.dungeon.room's call (rb3d_layout_check,
 * the copy of RQ MOD's builder on the player's ReignData.red), and the unattended runs:
 *
 *   --check: each layout checked, then written in the editor's layout and read again: the same text
 *            when written twice, and, when RQ MOD takes it, the same room built from both.
 *   --format: files written in the editor's layout.
 *   --selftest: the editing calls tried on a copy (painting, undo, saving, a change on disk), and
 *            each starting layout built in each skin. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "system4.h"
#include "system4/file.h"

#include "rb3d.h"
#include "rq_layout.h"
#include "editor.h"

static void rows_from(const struct rb3d_layout_result *r, struct check *out)
{
	out->rows = r->nproblems ? xcalloc((size_t)r->nproblems, sizeof *out->rows) : NULL;
	out->nrows = r->nproblems;
	for (int i = 0; i < r->nproblems; i++) {
		const struct rb3d_layout_problem *p = &r->problems[i];
		out->rows[i].error = p->error;
		out->rows[i].text = xstrdup(p->text);
		out->rows[i].x = p->x;
		out->rows[i].z = p->z;
		if (p->error && p->x >= 0)
			out->bad[p->x + GRID * p->z] = 1;
	}
}

const struct rq_layout_game *check_game(void)
{
	static struct rq_layout_game game;
	static bool made;
	if (!made && G.h.red) {
		rb3d_layout_game_kept(G.h.red, &game);
		made = true;
	}
	return made ? &game : NULL;
}

/* --check's file's mod folder (the folder above it with a mod.json), else the open mod's, for a skin
 * file of the mod's own. */
static char file_mod_dir[1024];

static const char *mod_folder(void)
{
	return file_mod_dir[0] ? file_mod_dir : skins_mod_dir();
}

static void check_run(const char *text, size_t len, const char *name, struct check *out, struct rb3d_layout_result *keep)
{
	struct rb3d_layout_result r;
	memset(out, 0, sizeof *out);
	rb3d_layout_mod_folder(mod_folder());
	if (keep)
		rb3d_layout_check_with(G.h.red, check_game(), text, len, name, &r);
	else
		rb3d_layout_check(G.h.red, text, len, name, &r);
	rb3d_layout_mod_folder(NULL);
	rows_from(&r, out);
	out->done = true;
	out->taken = r.taken;
	out->built = r.built;
	out->nerrors = r.nerrors;
	out->nnotes = r.nnotes;
	out->floor = r.floor;
	out->reached = r.reached;
	out->ms = r.ms;
	if (r.layout) {
		struct rq_layout_info li;
		rq_layout_info(r.layout, &li);
		snprintf(out->skin, sizeof out->skin, "%s", li.skin);
		out->light_side = li.light_side;
		out->triangles = li.triangles;
		out->walls = li.walls;
		out->top = li.top;
		out->x0 = li.x0;
		out->z0 = li.z0;
		out->x1 = li.x1;
		out->z1 = li.z1;
		/* a natural skin's corners as the builder drew them, for the Rough walls tool's handles */
		if (li.rough) {
			static struct rq_layout_corner all[(GRID + 1) * (GRID + 1)];
			Uint64 t0 = SDL_GetPerformanceCounter();
			int n = rq_layout_corners(r.layout, all, (GRID + 1) * (GRID + 1));
			if (n > (GRID + 1) * (GRID + 1))
				n = (GRID + 1) * (GRID + 1);
			out->corners = n ? xmalloc((size_t)n * sizeof *out->corners) : NULL;
			if (n)
				memcpy(out->corners, all, (size_t)n * sizeof *out->corners);
			out->ncorners = n;
			out->corners_ms = (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency();
		}
	}
	if (keep)
		*keep = r;
	else
		rb3d_layout_result_free(&r);
}

void check_text(const char *text, size_t len, const char *name, struct check *out)
{
	check_run(text, len, name, out, NULL);
}

void check_text_keep(const char *text, size_t len, const char *name, struct check *out,
                     struct rb3d_layout_result *keep)
{
	check_run(text, len, name, out, keep);
}

void check_free(struct check *c)
{
	for (int i = 0; i < c->nrows; i++)
		free(c->rows[i].text);
	free(c->rows);
	free(c->corners);
	memset(c, 0, sizeof *c);
}

/* ---- --check ---- */

static char **names;
static int nnames, cap_names;

static void add_name(const char *path)
{
	if (nnames == cap_names) {
		cap_names = cap_names ? cap_names * 2 : 64;
		names = xrealloc(names, (size_t)cap_names * sizeof *names);
	}
	names[nnames++] = xstrdup(path);
}

static void walk_dir(const char *dir, int depth)
{
	UDIR *d = opendir_utf8(dir);
	char *name;
	while (d && (name = readdir_utf8(d))) {
		if (name[0] != '.') {
			char full[2200];
			snprintf(full, sizeof full, "%s/%s", dir, name);
			size_t n = strlen(name);
			if (is_directory(full)) {
				if (depth < 6)
					walk_dir(full, depth + 1);
			} else if (n > 5 && !strcasecmp(name + n - 5, ".json") && strcasecmp(name, "mod.json")) {
				add_name(full);
			}
		}
		free(name);
	}
	if (d)
		closedir_utf8(d);
}

/* The name RQ MOD's messages give a file: its path from the mod's folder (from rooms/ when the path
 * has one), else its name. */
static const char *rel_name(const char *path)
{
	const char *p = path, *best = NULL;
	for (const char *s = path; *s; s++)
		if ((s == path || s[-1] == '/' || s[-1] == '\\') && !strncasecmp(s, "rooms", 5) && (s[5] == '/' || s[5] == '\\'))
			best = s;
	if (best)
		return best;
	for (const char *s = path; *s; s++)
		if (*s == '/' || *s == '\\')
			p = s + 1;
	return p;
}

static bool is_layout_text(const char *text)
{
	cJSON *j = cJSON_Parse(text);
	bool ok = cJSON_IsObject(j) && cJSON_GetObjectItemCaseSensitive(j, "skin")
	          && cJSON_GetObjectItemCaseSensitive(j, "cells");
	cJSON_Delete(j);
	return ok;
}

/* The room a text builds, as the bytes of the built file, or NULL. */
static uint8_t *built_bytes(const char *text, const char *name, size_t *size)
{
	struct rb3d_layout_result r;
	uint8_t *out = NULL;
	*size = 0;
	rb3d_layout_mod_folder(mod_folder());
	bool ok = rb3d_layout_check(G.h.red, text, strlen(text), name, &r);
	rb3d_layout_mod_folder(NULL);
	if (ok && r.layout) {
		size_t n = 0;
		const uint8_t *b = rq_layout_glb(r.layout, &n);
		out = xmalloc(n ? n : 1);
		memcpy(out, b, n);
		*size = n;
	}
	rb3d_layout_result_free(&r);
	return out;
}

/* The editor's layout of a text, written twice: whether the two are the same, and the first. */
static bool editor_layout(const char *text, char **first, char *why, size_t n)
{
	struct layout a, b;
	*first = NULL;
	if (!layout_parse(text, &a, why, n))
		return false;
	char *t1 = layout_write(&a);
	layout_free(&a);
	if (!layout_parse(t1, &b, why, n)) {
		free(t1);
		return false;
	}
	char *t2 = layout_write(&b);
	layout_free(&b);
	bool same = !strcmp(t1, t2);
	if (!same)
		snprintf(why, n, "written twice, the editor's layout changes");
	free(t2);
	*first = t1;
	return same;
}

int run_check(int nfiles, char **files, const char *dir, const char *game_dir, const char *mod, const char *out,
              bool strict)
{
	nnames = 0;
	bool listed = nfiles > 0;
	for (int i = 0; i < nfiles; i++)
		add_name(files[i]);
	if (!listed && dir)
		walk_dir(dir, 0);
	if (!listed && !dir) {
		mods_scan(game_dir, NULL);
		for (int m = 0; m < NMODS; m++) {
			if (mod && strcmp(MODS[m].id, mod))
				continue;
			rooms_scan(&MODS[m]);
			for (int i = 0; i < NROOMS; i++)
				if (ROOMS[i].layout)
					add_name(ROOMS[i].path);
		}
		if (mod && mod_find(mod) < 0) {
			fprintf(stderr, APP_EXE ": no mod %s in %s/mods\n", mod, game_dir);
			return 1;
		}
	}
	cJSON *report = cJSON_CreateObject();
	cJSON *arr = cJSON_AddArrayToObject(report, "files");
	int taken = 0, refused = 0, failed = 0, skipped = 0;
	for (int i = 0; i < nnames; i++) {
		char why[256];
		size_t len = 0;
		char *text = layout_read_file(names[i], &len, why, sizeof why);
		const char *name = rel_name(names[i]);
		char shown[1600];
		path_shown(names[i], shown, sizeof shown);
		if (!text) {
			printf("%s: could not be checked: %s\n", shown, why);
			failed++;
			continue;
		}
		if (!listed && !is_layout_text(text)) {
			free(text);
			skipped++;
			continue;
		}
		struct check c;
		if (!rb3d_mod_folder_of(names[i], file_mod_dir, sizeof file_mod_dir, NULL, 0))
			file_mod_dir[0] = 0;
		check_text(text, len, name, &c);
		char *mine = NULL, rwhy[256] = "";
		bool stable = editor_layout(text, &mine, rwhy, sizeof rwhy);
		bool same_room = true;
		if (c.taken && mine) {
			size_t a = 0, b = 0;
			uint8_t *ga = built_bytes(text, name, &a), *gb = built_bytes(mine, name, &b);
			same_room = ga && gb && a == b && !memcmp(ga, gb, a);
			if (!same_room)
				snprintf(rwhy, sizeof rwhy, "the editor's layout builds another room (%zu bytes against %zu)", b, a);
			free(ga);
			free(gb);
		}
		bool round = mine && stable && same_room;
		bool fail = c.taken ? !round : (mine && !stable);
		printf("%s: %s (%d errors, %d notes) in %.1f ms; %s\n", shown,
		       c.taken ? "RQ MOD takes it" : "RQ MOD refuses it", c.nerrors, c.nnotes, c.ms,
		       round ? "the editor's layout reads back the same" : mine ? rwhy : "the editor cannot open it");
		if (!mine && rwhy[0] == 0)
			printf("    the editor: %s\n", why);
		for (int k = 0; k < c.nrows; k++)
			printf("    %s: %s\n", c.rows[k].error ? "error" : "note", c.rows[k].text);
		cJSON *f = cJSON_CreateObject();
		cJSON_AddStringToObject(f, "file", shown);
		cJSON_AddStringToObject(f, "name", name);
		cJSON_AddBoolToObject(f, "taken", c.taken);
		cJSON_AddBoolToObject(f, "built", c.built);
		cJSON_AddNumberToObject(f, "errors", c.nerrors);
		cJSON_AddNumberToObject(f, "notes", c.nnotes);
		cJSON_AddNumberToObject(f, "ms", c.ms);
		cJSON_AddNumberToObject(f, "floor", c.floor);
		cJSON_AddNumberToObject(f, "reached", c.reached);
		cJSON_AddBoolToObject(f, "roundtrip", round);
		if (!round)
			cJSON_AddStringToObject(f, "roundtrip_why", mine ? rwhy : "the editor cannot open it");
		cJSON *ps = cJSON_AddArrayToObject(f, "problems");
		for (int k = 0; k < c.nrows; k++) {
			cJSON *p = cJSON_CreateObject();
			cJSON_AddBoolToObject(p, "error", c.rows[k].error);
			cJSON_AddStringToObject(p, "text", c.rows[k].text);
			cJSON_AddNumberToObject(p, "x", c.rows[k].x);
			cJSON_AddNumberToObject(p, "z", c.rows[k].z);
			cJSON_AddItemToArray(ps, p);
		}
		cJSON_AddItemToArray(arr, f);
		if (fail)
			failed++;
		else if (!c.taken || (strict && c.nnotes))
			refused++;
		else
			taken++;
		free(mine);
		free(text);
		check_free(&c);
	}
	file_mod_dir[0] = 0;
	printf("%d layouts: %d taken, %d refused%s, %d not checked or not read back the same%s\n", taken + refused + failed,
	       taken, refused, strict ? " (a note too, with --strict)" : "", failed,
	       skipped ? "; other .json files left out" : "");
	cJSON_AddNumberToObject(report, "taken", taken);
	cJSON_AddNumberToObject(report, "refused", refused);
	cJSON_AddNumberToObject(report, "failed", failed);
	if (out) {
		char *t = cJSON_Print(report);
		if (!t || !file_write(out, (uint8_t *)t, strlen(t))) {
			fprintf(stderr, APP_EXE ": could not write %s\n", out);
			failed++;
		}
		free(t);
	}
	cJSON_Delete(report);
	if (!nnames) {
		fprintf(stderr, APP_EXE ": no layout to check\n");
		return 1;
	}
	return failed ? 1 : refused ? 3 : 0;
}

/* ---- --format ---- */

int run_format(int argc, char **argv, int from)
{
	int bad = 0;
	for (int i = from; i < argc; i++) {
		char why[256];
		size_t len = 0;
		char *text = layout_read_file(argv[i], &len, why, sizeof why);
		struct layout l;
		if (!text || !layout_parse(text, &l, why, sizeof why)) {
			printf("%s: not written: %s\n", argv[i], why);
			free(text);
			bad++;
			continue;
		}
		char *mine = layout_write(&l);
		layout_free(&l);
		if (!strcmp(mine, text)) {
			printf("%s: already in the editor's layout\n", argv[i]);
		} else if (file_write(argv[i], (uint8_t *)mine, strlen(mine))) {
			printf("%s: written in the editor's layout\n", argv[i]);
		} else {
			printf("%s: could not be written\n", argv[i]);
			bad++;
		}
		free(mine);
		free(text);
	}
	return bad ? 1 : 0;
}

/* ---- --selftest ---- */

static int st_fails;

static void st(bool ok, const char *what)
{
	printf("  %s  %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok)
		st_fails++;
}

static char *read_all(const char *path)
{
	char why[64];
	return layout_read_file(path, NULL, why, sizeof why);
}

int run_selftest(const char *path)
{
	st_fails = 0;
	printf("Self-test on %s\n", path);
	/* every starting layout in every skin: RQ MOD takes it */
	int bad_starters = 0, nstarters = 0;
	for (int s = 0; s < skin_count(); s++) {
		for (int k = 1; k < START_COUNT; k++) {
			char *t = starter_text(k, skin_name(s));
			struct check c;
			check_text(t, strlen(t), "rooms/starter.json", &c);
			nstarters++;
			if (!c.taken) {
				bad_starters++;
				printf("    %s in the %s skin: refused: %s\n", starter_titles[k], skin_name(s),
				       c.nrows ? c.rows[0].text : "?");
			}
			check_free(&c);
			free(t);
		}
	}
	char line[160];
	snprintf(line, sizeof line, "the starting layouts in every skin (%d): RQ MOD takes each%s", nstarters,
	         G.h.red ? "" : " (no game: the props left out)");
	st(!bad_starters, line);

	/* a new room from the hall, written to the copy and opened */
	char *hall = starter_text(START_HALL, "castle");
	st(file_write(path, (uint8_t *)hall, strlen(hall)), "the hall written to the copy");
	st(doc_open_path(path), "the copy opened");
	st(UI.text && !strcmp(UI.text, hall), "opened, its text is the hall's");
	st(!doc_dirty(), "opened, nothing changed");

	/* painting, undo and redo */
	char *before = xstrdup(UI.text);
	st(grid_apply(TOOL_PAINT, SHAPE_BOX, 20, 18, 23, 20, false), "a box of floor painted");
	st(doc_dirty() && strcmp(UI.text, before), "the box changed the text");
	char *painted = xstrdup(UI.text);
	doc_undo();
	st(!strcmp(UI.text, before), "undo: the text before the box");
	doc_redo();
	st(!strcmp(UI.text, painted), "redo: the box again");
	st(grid_apply(TOOL_PAINT, SHAPE_FILL, 21, 19, 21, 19, true), "a fill of solid over the box");
	st(!layout_is_floor(&UI.doc, 21, 19), "the fill made the box solid");
	doc_undo();
	st(layout_is_floor(&UI.doc, 21, 19), "undo: the box's floor again");

	/* a tile, a second patch of it, heights, the markers */
	int castle = skin_find("castle"), carpet = -1;
	for (int k = 0; k < skin_floors(castle); k++)
		if (!strcmp(skin_floor_name(castle, k), "carpet"))
			carpet = k;
	UI.brush_tile = carpet;
	UI.brush = layout_tile_char(&UI.doc, castle, carpet, false);
	st(UI.brush == 'c', "the carpet's character is the hall's c");
	char fresh = layout_tile_char(&UI.doc, castle, carpet, true);
	st(fresh && fresh != 'c' && !strcmp(UI.doc.tile[(unsigned char)fresh], "carpet"), "a second patch takes a new character");
	UI.brush = fresh;
	st(grid_apply(TOOL_PAINT, SHAPE_LINE, 20, 20, 23, 20, false), "a line of the second patch");
	st(strstr(UI.text, "carpet\", ") || strstr(UI.text, "\"carpet\" }"), "tiles names the second patch");
	UI.level = '2';
	st(grid_apply(TOOL_HEIGHT, SHAPE_CELL, 22, 19, 22, 19, false), "a height painted");
	st(strstr(UI.text, "\"levels\"") != NULL, "levels written");
	doc_undo();
	st(strstr(UI.text, "\"levels\"") == NULL, "undo: no levels");
	UI.facing = 'E';
	st(grid_apply(TOOL_START, SHAPE_CELL, 22, 19, 22, 19, false), "the start moved");
	st(strstr(UI.text, "\"start\": [22, 19, \"E\"]") != NULL, "the start written with its facing");
	UI.exit_side = SIDE_W;
	st(grid_apply(TOOL_EXIT, SHAPE_CELL, 20, 19, 20, 19, false), "a west exit placed");
	st(strstr(UI.text, "\"W\": [20, 19]") != NULL, "the exit written");
	st(grid_apply(TOOL_SPOT, SHAPE_CELL, 23, 18, 23, 18, false), "a spot added");
	st(grid_apply(TOOL_SPOT, SHAPE_CELL, 23, 18, 23, 18, true), "the spot removed");
	st(grid_apply(TOOL_WIDE, SHAPE_CELL, 21, 18, 21, 18, false), "a wide spot added");
	st(UI.check.done, "checked after the changes");

	/* saving, reading back, a change on disk */
	st(doc_save(), "saved");
	char *disk = read_all(path);
	st(disk && !strcmp(disk, UI.text), "the file holds the text");
	st(!doc_dirty(), "saved, nothing to save");
	struct layout l;
	char why[128];
	st(disk && layout_parse(disk, &l, why, sizeof why), "the saved file reads");
	char *again = disk ? layout_write(&l) : NULL;
	st(again && !strcmp(again, disk), "written again, the same text");
	layout_free(&l);
	free(again);
	free(disk);
	char *other = starter_text(START_CROSS, "cave");
	SDL_Delay(20);
	st(file_write(path, (uint8_t *)other, strlen(other)), "the file changed on disk");
	st(doc_poll_disk() && UI.modal == MODAL_NONE && !strcmp(UI.text, other), "a change on disk read again (nothing unsaved)");
	st(!strcmp(UI.doc.skin, "cave") && !strstr(UI.text, "carpet"), "the cross in the Cave's skin, its carpet its floor");
	st(grid_apply(TOOL_PAINT, SHAPE_CELL, 30, 30, 30, 30, false), "a cell painted");
	SDL_Delay(20);
	st(file_write(path, (uint8_t *)hall, strlen(hall)), "the file changed on disk again");
	st(doc_poll_disk() && UI.modal == MODAL_CHANGED, "with changes unsaved, the window asks");
	UI.modal = MODAL_NONE;

	/* the skin changed: tiles kept where the skin has them, heights gone on a natural skin */
	st(doc_open_path(path), "opened again");
	UI.level = '3';
	grid_apply(TOOL_HEIGHT, SHAPE_CELL, 25, 27, 25, 27, false);
	doc_set_skin("malgrid");
	st(!strstr(UI.text, "\"bricks\"") && strstr(UI.text, "\"levels\""), "Malgrid: its bricks its floor, the height kept");
	doc_set_skin("forest");
	st(!strstr(UI.text, "\"levels\""), "the Forest: no heights");
	doc_undo();
	doc_undo();
	st(!strcmp(UI.doc.skin, "castle"), "undo: the Castle again");

	/* a cell at the grid's corner: the rows grow to it */
	st(grid_apply(TOOL_PAINT, SHAPE_CELL, 0, 49, 0, 49, false), "the north-west corner painted");
	st(strstr(UI.text, "\"at\": [0, 49]") != NULL, "the rows begin at the corner");
	st(grid_apply(TOOL_PAINT, SHAPE_CELL, 0, 49, 0, 49, true), "the corner solid again");

	/* the props: placed as a click places them (against the wall nearest the point), found, dragged,
	 * painted on a cell, a key the editor does not know and a number it does not change kept, taken
	 * away by a skin that lacks them, a standing one offset, sized and turned, the scatter */
	{
		int ca = skin_find("castle");
		UI.prop_brush = skin_prop_find(ca, "torch");
		int i = grid_prop_place(86.3, 119.6);
		st(i == 0 && strstr(UI.text, "\"props\": [\n    { \"kind\": \"torch\", \"at\": [21, 29], \"face\": \"N\", \"shift\": 0.3 }\n  ]"),
		   "a torch placed by the north wall nearest the point, 0.3 m along it, written a prop a line");
		st(grid_prop_at(86.3, 119.9) == 0 && grid_prop_at(90, 110) < 0, "the torch found at its place, nothing elsewhere");
		st(grid_prop_move(0, 98.02, 117.5) && strstr(UI.text, "{ \"kind\": \"torch\", \"at\": [24, 29], \"face\": \"N\" }"),
		   "the torch dragged along the wall to 24,29, its shift 0 left out");
		st(grid_prop_move(0, 81.5, 105.5) && strstr(UI.text, "\"at\": [20, 26], \"face\": \"W\", \"shift\": -0.5 }"),
		   "dragged to the west wall: 20,26's west face, 0.5 m south of its middle");
		UI.prop_brush = skin_prop_find(ca, "window");
		UI.prop_face = 'N';
		st(grid_apply(TOOL_PROP, SHAPE_CELL, 23, 29, 23, 29, false) && props_count(&UI.doc) == 2
		   && strstr(UI.text, "{ \"kind\": \"window\", \"at\": [23, 29], \"face\": \"N\" }"), "a window painted on a cell's north face");
		st(UI.check.done && UI.check.taken, "RQ MOD takes the torch and the window");
		struct prop p;
		doc_edit_begin();
		cJSON *o = cJSON_GetArrayItem(UI.doc.props, 0);
		cJSON_AddStringToObject(o, "glow", "red");
		cJSON_DeleteItemFromObject(o, "shift");
		cJSON_AddNumberToObject(o, "shift", -0.123456);
		doc_edit_end();
		st(prop_get(&UI.doc, 0, &p) && p.other && p.shift == -0.123456, "a key the editor does not know read, the shift as given");
		p.face = 'N';
		doc_edit_begin();
		prop_put(&UI.doc, &p);
		doc_edit_end();
		st(strstr(UI.text, "\"face\": \"N\", \"shift\": -0.123456, \"glow\": \"red\" }") && !UI.check.taken,
		   "its face written, the shift as given and the unknown key kept after the others (RQ MOD refuses it)");
		doc_undo();
		doc_undo();
		st(!strstr(UI.text, "glow") && UI.check.taken, "undo twice: the torch as it was");
		st(grid_apply(TOOL_PROP, SHAPE_CELL, 23, 29, 23, 29, true) && props_count(&UI.doc) == 1, "the window taken away by its cell");
		doc_set_skin("cave");
		st(!strstr(UI.text, "\"props\"") && strstr(UI.status, "Taken away: 1 prop the Cave skin lacks"),
		   "the Cave: the torch taken away, said");
		doc_undo();
		st(strstr(UI.text, "\"torch\"") && !strcmp(UI.doc.skin, "castle"), "undo: the Castle and its torch");
		UI.prop_sel = 0;
		doc_edit_begin();
		prop_remove(&UI.doc, 0);
		doc_edit_end();
		st(!strstr(UI.text, "\"props\""), "the last prop taken away: no props key");
		doc_set_skin("cave");
		int cave = skin_find("cave");
		UI.prop_brush = skin_prop_find(cave, "rock");
		i = grid_prop_place(98.1, 105.9);
		st(i == 0 && strstr(UI.text, "{ \"kind\": \"rock\", \"at\": [24, 26] }"), "a rock placed near its cell's middle: no offset");
		st(grid_prop_move(0, 99.23, 101.07) && strstr(UI.text, "{ \"kind\": \"rock\", \"at\": [24, 25], \"offset\": [1.25, -0.95] }"),
		   "the rock dragged: 24,25, offset by 0.05 m steps");
		st(prop_get(&UI.doc, 0, &p), "the rock read");
		p.nsize = 2;
		p.across = 1.5;
		p.up = 0.5;
		p.has_turn = true;
		p.turn = -30;
		doc_edit_begin();
		prop_put(&UI.doc, &p);
		doc_edit_end();
		st(strstr(UI.text, "\"offset\": [1.25, -0.95], \"size\": [1.5, 0.5], \"turn\": -30 }") && UI.check.taken,
		   "sized across and up and turned; RQ MOD takes it");
		doc_edit_begin();
		cJSON_Delete(UI.doc.scatter);
		UI.doc.scatter = cJSON_CreateFalse();
		doc_edit_end();
		st(strstr(UI.text, "  ],\n  \"scatter\": false,\n") && UI.check.taken, "the scatter off: \"scatter\": false after the props");
		st(doc_save(), "saved with its props");
		char *saved = read_all(path);
		struct layout back;
		st(saved && layout_parse(saved, &back, why, sizeof why), "read back");
		char *written = saved ? layout_write(&back) : NULL;
		st(written && !strcmp(written, saved), "written again, the same text");
		layout_free(&back);
		free(written);
		free(saved);
		doc_set_skin("forest");
		int forest = skin_find("forest");
		UI.prop_brush = skin_prop_find(forest, "tree");
		st(props_count(&UI.doc) == 1 && grid_prop_place(122, 114) == 1 && strstr(UI.text, "{ \"kind\": \"tree\", \"at\": [30, 28] }"),
		   "the Forest keeps the rock; a tree on the top placed in a solid cell");
		st(UI.check.taken, "RQ MOD takes the tree on the top");
		doc_set_skin("castle");
		st(!strstr(UI.text, "\"props\"") && !strstr(UI.text, "\"scatter\"") && strstr(UI.status, "Taken away: 2 props"),
		   "the Castle: the rock and the tree taken away, and the scatter, which says nothing there");
	}

	/* a natural skin's walls by hand: the corners as the builder drew them; a straight wall's top found
	 * under the mouse and dragged as the mouse drags it, kept within RQ MOD's reach; its foot kept out
	 * of the floor and pushing the points over it; written one a line to the centimetre and put back;
	 * the variation and the draw; a corner a stroke takes off the floor's outline taken away; the
	 * Castle taking the walls' keys away */
	if (G.h.red) {
		doc_set_skin("cave");
		int nc;
		bool stale;
		const struct rq_layout_corner *wc = walls_shown(&UI.doc, &nc, &stale);
		st(wc && nc > 0 && !stale && UI.check.taken, "the Cave: its corners as the builder drew them, RQ MOD taking the room");
		int k = -1;
		for (int i = 0; wc && i < nc && k < 0; i++)
			if (wc[i].kind == 's' && wc[i].deep && !wc[i].drop)
				k = i;
		st(k >= 0, "a straight wall's corner into rock two cells deep");
		if (k >= 0) {
			int x = wc[k].x, z = wc[k].z, gx = -1, gz = -1, gt = -1;
			double ie = wc[k].ie, in = wc[k].in, e0 = 4.0 * x, n0 = 4.0 * z;
			st(grid_wall_at(wc[k].e[2], wc[k].n[2], &gx, &gz, &gt) && gx == x && gz == z && gt == 2,
			   "its top found under the mouse");
			struct hand h;
			doc_edit_begin();
			bool moved = walls_move(&UI.doc, x, z, 2, e0 + 10 * ie, n0 + 10 * in);
			doc_edit_end();
			st(moved && walls_count(&UI.doc) == 1 && walls_get(&UI.doc, 0, &h) && h.x == x && h.z == z && h.into[2] == 2.99,
			   "its top dragged 10 m into the rock: placed by hand 2.99 m in, within RQ MOD's 3");
			st(UI.check.taken, "RQ MOD takes it");
			char want[96];
			snprintf(want, sizeof want, "\"corners\": [\n    { \"at\": [%d, %d], \"into\": [", x, z);
			st(strstr(UI.text, want) != NULL, "written as a corner a line");
			doc_edit_begin();
			walls_move(&UI.doc, x, z, 0, e0 - 10 * ie, n0 - 10 * in);
			doc_edit_end();
			walls_get(&UI.doc, 0, &h);
			st(h.into[0] == -0.6, "its foot dragged 10 m into the floor: 0.6 m in, as far as RQ MOD takes");
			doc_edit_begin();
			walls_move(&UI.doc, x, z, 0, e0 + 2.5 * ie, n0 + 2.5 * in);
			doc_edit_end();
			walls_get(&UI.doc, 0, &h);
			st(h.into[0] == 2.5 && h.into[1] >= 2.5 && h.into[2] >= h.into[1], "its foot dragged 2.5 m into the rock: the middle "
			   "and the top no nearer");
			double into[3] = { 0.2, 1.5, 1 }, along[3] = { 0, 0, 0 };
			doc_edit_begin();
			walls_set(&UI.doc, x, z, into, along, 1);
			doc_edit_end();
			walls_get(&UI.doc, 0, &h);
			st(h.into[0] == 0.2 && h.into[1] == 1.5 && h.into[2] == 1.5, "its middle set 1.5 m in: the top pushed with it");
			doc_edit_begin();
			st(walls_remove(&UI.doc, x, z), "put back");
			doc_edit_end();
			st(!walls_count(&UI.doc) && !strstr(UI.text, "\"corners\""), "put back: no corners left, no key");
		}
		doc_edit_begin();
		walls_set_rough(&UI.doc, 0);
		doc_edit_end();
		wc = walls_shown(&UI.doc, &nc, &stale);
		int bent = 0;
		for (int i = 0; wc && i < nc; i++)
			for (int t = 0; t < 3; t++)
				bent += fabsf(wc[i].into[t]) > 0.001f || fabsf(wc[i].along[t]) > 0.001f;
		st(wc && nc && !bent && strstr(UI.text, "\"rough\": 0,\n") && UI.check.taken,
		   "the variation 0: every corner on its grid corner, \"rough\": 0");
		doc_edit_begin();
		walls_set_rough(&UI.doc, 1);
		doc_edit_end();
		st(!strstr(UI.text, "\"rough\""), "the variation 1, the game's: no key");
		wc = walls_shown(&UI.doc, &nc, &stale);
		float first = wc && nc ? wc[0].into[2] : 0;
		doc_edit_begin();
		walls_set_seed(&UI.doc, 7);
		doc_edit_end();
		wc = walls_shown(&UI.doc, &nc, &stale);
		st(wc && nc && wc[0].into[2] != first && strstr(UI.text, "\"seed\": 7,\n") && UI.check.taken,
		   "another draw (\"seed\": 7): the corners drawn again");
		/* a corner placed by hand, then the floor painted all round it */
		int o = -1;
		for (int i = 0; wc && i < nc && o < 0; i++)
			if (wc[i].kind == 'o')
				o = i;
		if (o >= 0) {
			int x = wc[o].x, z = wc[o].z;
			doc_edit_begin();
			walls_move(&UI.doc, x, z, 0, wc[o].e[0], wc[o].n[0]);
			walls_move(&UI.doc, x, z, 2, wc[o].e[2] + 0.1, wc[o].n[2]);
			doc_edit_end();
			st(walls_count(&UI.doc) == 1, "the floor's outer corner placed by hand");
			UI.brush = '.';
			UI.brush_tile = 0;
			st(grid_apply(TOOL_PAINT, SHAPE_BOX, x - 1, z - 1, x, z, false) && !walls_count(&UI.doc)
			   && strstr(UI.status, "Taken away: 1 corner placed by hand"), "the floor painted round it: taken away, with a word");
			doc_undo();
			st(walls_count(&UI.doc) == 1, "undo: back with its cells");
		}
		doc_set_skin("castle");
		st(!strstr(UI.text, "\"corners\"") && strstr(UI.text, "\"seed\": 7") && strstr(UI.status, "the corners placed by hand")
		   && UI.check.taken, "the Castle: the corners taken away, with a word (the draw kept)");
		doc_edit_begin();
		walls_set_seed(&UI.doc, 0);
		doc_edit_end();
	}

	/* the game's stock rooms as a shadow: read from the game's walk meshes, the same cells in each
	 * built tileset, a natural one's own */
	Uint64 t0 = SDL_GetPerformanceCounter();
	const unsigned char *a = NULL, *b = NULL;
	int ca = skin_find("castle"), mg = skin_find("malgrid");
	st(stock_cells(ca, stock_find("news01"), &a) == 122, "the shadow news01 (room 201): 122 floor cells");
	st(a && a[29 + GRID * 36] && a[23 + GRID * 13] && a[36 + GRID * 24] && a[13 + GRID * 29] && !a[26 + GRID * 40],
	   "news01's exits on its floor (N 29,36, S 23,13, E 36,24, W 13,29)");
	st(stock_cells(ca, stock_find("ew02"), &a) == 166, "the shadow ew02 (room 2): 166 floor cells");
	st(stock_cells(ca, stock_find("news03"), &a) == 210, "the shadow news03 (room 203): 210 floor cells");
	int same = 0, read = 0;
	for (int i = 0; i < STOCK_COUNT; i++) {
		int na = stock_cells(ca, i, &a), nb = stock_cells(mg, i, &b);
		same += na > 0 && na == nb && !memcmp(a, b, GRID * GRID);
	}
	st(same == STOCK_COUNT, "the 10 stock rooms: Malgrid's cells the Castle's");
	for (int s = 0; s < skin_count(); s++)
		for (int i = 0; i < STOCK_COUNT; i++)
			read += stock_cells(s, i, &a) > 0;
	snprintf(line, sizeof line, "the 10 stock rooms of the 13 skins' tilesets read (%d of %d) in %.0f ms", read,
	         STOCK_COUNT * skin_count(), (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / SDL_GetPerformanceFrequency());
	st(read == STOCK_COUNT * skin_count(), line);

	free(before);
	free(painted);
	free(hall);
	free(other);
	printf("%s: %d failed\n", st_fails ? "Self-test FAILED" : "Self-test passed", st_fails);
	return st_fails ? 1 : 0;
}
