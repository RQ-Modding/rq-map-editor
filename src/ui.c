/* The window: the mod and its rooms on the left, the grid in the middle, the tools and the Lua line
 * on the right, RQ MOD's problems at the bottom; the open layout, its undo and redo, saving, a change
 * on disk, a new room; the --do actions of the unattended runs. */
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "system4.h"
#include "system4/file.h"

#include "rb3d.h"
#include "rq_layout.h"
#include "editor.h"

struct ui UI;
const char *const view_keys[VIEW_COUNT] = { "grid", "both", "3d" };
static const char *const view_titles[VIEW_COUNT] = { "Grid", "Grid and 3D", "3D" };

#define MAX_UNDO 300

void ui_status(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(UI.status, sizeof UI.status, fmt, ap);
	va_end(ap);
	UI.status_frame = UI.frame;
}

/* ---- the document ---- */

static void stack_push(char ***stack, int *n, int *cap, char *text)
{
	if (*n == MAX_UNDO) {
		free((*stack)[0]);
		memmove(*stack, *stack + 1, (size_t)(MAX_UNDO - 1) * sizeof **stack);
		(*n)--;
	}
	if (*n == *cap) {
		*cap = *cap ? *cap * 2 : 32;
		*stack = xrealloc(*stack, (size_t)*cap * sizeof **stack);
	}
	(*stack)[(*n)++] = text;
}

static void stack_clear(char **stack, int *n)
{
	for (int i = 0; i < *n; i++)
		free(stack[i]);
	*n = 0;
}

static const char *doc_name(void)
{
	return UI.rel[0] ? UI.rel : "rooms/room.json";
}

/* The room built and checked; the result handed to the 3D view, which loads its room when shown. */
static void doc_check(void)
{
	check_free(&UI.check);
	if (UI.text) {
		struct rb3d_layout_result r;
		check_text_keep(UI.text, strlen(UI.text), doc_name(), &UI.check, &r);
		walls_took(&UI.check, &UI.doc);
		view3d_take(&r);
	} else {
		view3d_take(NULL);
	}
}

/* The room built as RQ MOD builds it (with the game's pictures kept by check_game), written to path for
 * Blender with its markers as empties (the 3D library's rb3d_layout_export): it holds the game's own
 * pictures from the player's copy, for the creator's own use, never for a mod's release. */
static bool doc_export(const char *path, bool print)
{
	char why[1200] = "", shown[1200];
	if (!UI.text) {
		ui_status("No room is open to export");
		return false;
	}
	struct check c;
	struct rb3d_layout_result r;
	check_text_keep(UI.text, strlen(UI.text), doc_name(), &c, &r);
	struct rb3d_room_export ex;
	bool ok = r.taken && rb3d_layout_export(&r, doc_name(), path, APP_NAME " " EDITOR_VERSION, &ex, why, sizeof why);
	if (!r.taken)
		snprintf(why, sizeof why, "RQ MOD does not take this room: %d problem%s to fix first", c.nerrors,
		         c.nerrors == 1 ? "" : "s");
	path_shown(path, shown, sizeof shown);
	if (ok)
		ui_status("Exported %s for Blender (%.0f KB, %d pictures, %d markers as empties): it holds the game's "
		          "pictures from your copy, for your own use, never in a mod's release.", shown, ex.bytes / 1024.0,
		          ex.pictures, ex.markers);
	else
		ui_status("Could not export %s: %s", shown, why);
	if (print) {
		if (ok)
			printf("export %s: %zu bytes, %d pictures (%d missing, %zu bytes of them), %d markers, %.1f ms\n", path,
			       ex.bytes, ex.pictures, ex.missing, ex.picture_bytes, ex.markers, ex.ms);
		else
			printf("export %s: %s\n", path, why);
		fflush(stdout);
	}
	check_free(&c);
	rb3d_layout_result_free(&r);
	return ok;
}

/* "Export for Blender...": the file's name from the room's, where the creator picks. */
static void export_pick(void)
{
	const char *rel = doc_name(), *base = rel;
	for (const char *s = rel; *s; s++)
		if (*s == '/' || *s == '\\')
			base = s + 1;
	char name[300], path[2200];
	size_t k = strlen(base);
	snprintf(name, sizeof name, "%.*s.glb", (int)(k > 5 && !strcasecmp(base + k - 5, ".json") ? k - 5 : k), base);
	if (win_pick_save("Export the room for Blender", name, "glb", path, sizeof path))
		doc_export(path, false);
}

/* The document's text from UI.doc. */
static void doc_write(void)
{
	free(UI.text);
	UI.text = layout_write(&UI.doc);
}

void doc_edit_begin(void)
{
	free(UI.edit_before);
	UI.edit_before = UI.text ? xstrdup(UI.text) : NULL;
}

bool doc_edit_end(void)
{
	doc_write();
	bool changed = UI.edit_before && strcmp(UI.edit_before, UI.text);
	if (changed) {
		stack_push(&UI.undo, &UI.nundo, &UI.cap_undo, UI.edit_before);
		stack_clear(UI.redo, &UI.nredo);
		doc_check();
	} else {
		free(UI.edit_before);
	}
	UI.edit_before = NULL;
	return changed;
}

bool doc_dirty(void)
{
	return UI.text && UI.saved && strcmp(UI.text, UI.saved);
}

/* UI.doc from a text the editor wrote. */
static void doc_load_text(const char *text)
{
	char why[256];
	struct layout l;
	if (!layout_parse(text, &l, why, sizeof why))
		return;
	layout_free(&UI.doc);
	UI.doc = l;
	doc_write();
	doc_check();
}

void doc_undo(void)
{
	if (!UI.nundo || !UI.text)
		return;
	stack_push(&UI.redo, &UI.nredo, &UI.cap_redo, xstrdup(UI.text));
	char *t = UI.undo[--UI.nundo];
	doc_load_text(t);
	free(t);
}

void doc_redo(void)
{
	if (!UI.nredo || !UI.text)
		return;
	stack_push(&UI.undo, &UI.nundo, &UI.cap_undo, xstrdup(UI.text));
	char *t = UI.redo[--UI.nredo];
	doc_load_text(t);
	free(t);
}

void doc_set_skin(const char *skin)
{
	doc_edit_begin();
	int gone = layout_set_skin(&UI.doc, skin);
	bool had_rough = UI.doc.rough != NULL, had_corners = UI.doc.corners != NULL;
	int walls_gone = walls_keep_skin(&UI.doc, skin_find(skin));
	doc_edit_end();
	UI.prop_sel = -1;
	if (UI.prop_brush >= skin_props(skin_find(skin)))
		UI.prop_brush = skin_props(skin_find(skin)) ? 0 : -1;
	if (gone)
		ui_status("Taken away: %d prop%s the %s skin lacks (Undo puts %s back).", gone, gone == 1 ? "" : "s",
		          skin_title(skin_find(skin)), gone == 1 ? "it" : "them");
	if (walls_gone)
		ui_status("Taken away: %s, as the %s skin's walls are straight on the cells' sides (Undo puts %s back).",
		          had_rough && had_corners ? "the walls' variation and the corners placed by hand"
		                                   : had_rough ? "the walls' variation" : "the corners placed by hand",
		          skin_title(skin_find(skin)), walls_gone == 1 ? "it" : "them");
	int s = skin_find(skin);
	if (UI.brush_tile >= skin_floors(s))
		UI.brush_tile = 0;
	if (UI.brush != '#')
		UI.brush = layout_tile_char(&UI.doc, s, UI.brush_tile < 0 ? 0 : UI.brush_tile, false);
	if ((skin_rough(s) && UI.tool == TOOL_HEIGHT) || (!skin_rough(s) && UI.tool == TOOL_WALL))
		UI.tool = TOOL_PAINT;
	UI.wall_x = UI.wall_z = -1;
}

/* The brush back on the skin's floor, as for a new file. */
static void tools_reset(void)
{
	UI.brush = '.';
	UI.brush_tile = 0;
	if ((UI.tool == TOOL_HEIGHT && skin_rough(skin_find(UI.doc.skin)))
	    || (UI.tool == TOOL_WALL && !skin_rough(skin_find(UI.doc.skin))))
		UI.tool = TOOL_PAINT;
	UI.prop_sel = -1;
	UI.wall_x = UI.wall_z = -1;
	int n = skin_props(skin_find(UI.doc.skin));
	if (UI.prop_brush >= n || UI.prop_brush < 0)
		UI.prop_brush = n ? 0 : -1;
}

bool doc_open_path(const char *path)
{
	char why[256];
	size_t len = 0;
	char *raw = layout_read_file(path, &len, why, sizeof why);
	struct layout l;
	if (!raw || !layout_parse(raw, &l, why, sizeof why)) {
		char shown[1600];
		ui_status("%s cannot be opened: %s", path_shown(path, shown, sizeof shown), why);
		free(raw);
		return false;
	}
	layout_free(&UI.doc);
	UI.doc = l;
	snprintf(UI.path, sizeof UI.path, "%s", path);
	doc_write();
	free(UI.saved);
	UI.saved = xstrdup(UI.text);
	stack_clear(UI.undo, &UI.nundo);
	stack_clear(UI.redo, &UI.nredo);
	file_stat(path, &UI.mtime, &UI.size);
	doc_check();
	tools_reset();
	UI.fit_room = true;
	UI.sel_x = UI.sel_z = -1;
	UI.problem = -1;
	if (UI.doc.note[0])
		ui_status("%s", UI.doc.note);
	else if (strcmp(raw, UI.text))
		ui_status("The file is not in the editor's layout: Save writes it so (the same room).");
	else
		UI.status[0] = 0;
	free(raw);
	return true;
}

bool doc_open(int mod, const char *rel)
{
	if (mod < 0 || mod >= NMODS)
		return false;
	char path[1600];
	snprintf(path, sizeof path, "%s/%s", MODS[mod].dir, rel);
	if (!doc_open_path(path))
		return false;
	UI.mod = mod;
	snprintf(UI.rel, sizeof UI.rel, "%s", rel);
	doc_check();   /* again, with the file's name in the messages */
	if (!UI.shot) {
		settings_set("mod", MODS[mod].id);
		settings_set("file", rel);
	}
	return true;
}

bool doc_save(void)
{
	if (!UI.text || !UI.path[0])
		return false;
	char tmp[1700];
	snprintf(tmp, sizeof tmp, "%s.saving", UI.path);
	if (!file_write(tmp, (uint8_t *)UI.text, strlen(UI.text)) || !win_replace(tmp, UI.path)) {
		remove(tmp);
		ui_status("Could not save %s.", doc_name());
		return false;
	}
	free(UI.saved);
	UI.saved = xstrdup(UI.text);
	file_stat(UI.path, &UI.mtime, &UI.size);
	if (UI.mod >= 0)
		rooms_scan(&MODS[UI.mod]);
	ui_status("Saved %s.", doc_name());
	return true;
}

bool doc_poll_disk(void)
{
	long long mt = 0, sz = 0;
	if (!UI.path[0] || !file_stat(UI.path, &mt, &sz) || (mt == UI.mtime && sz == UI.size))
		return false;
	if (!doc_dirty()) {
		char path[1600];
		snprintf(path, sizeof path, "%s", UI.path);
		doc_open_path(path);
		ui_status("%s changed on disk: read again.", doc_name());
	} else {
		UI.modal = MODAL_CHANGED;
	}
	return true;
}

char *lua_line(void)
{
	char stem[128] = "room", out[700];
	const char *b = strrchr(UI.rel, '/');
	snprintf(stem, sizeof stem, "%s", b ? b + 1 : UI.rel[0] ? UI.rel : "room.json");
	size_t k = strlen(stem);
	if (k > 5 && !strcasecmp(stem + k - 5, ".json"))
		stem[k - 5] = 0;
	snprintf(out, sizeof out, "rq.dungeon.room({ id = \"%s:%s\", layout = \"%s\" })",
	         UI.mod >= 0 ? MODS[UI.mod].id : "mymod", stem, doc_name());
	return xstrdup(out);
}

/* ---- what to do once the unsaved question is answered ---- */

static void open_new_dialog(void)
{
	UI.new_name[0] = 0;
	UI.new_why[0] = 0;
	if (UI.new_skin < 0 || UI.new_skin >= skin_count())
		UI.new_skin = 0;
	UI.modal = MODAL_NEW;
}

static void after(int what)
{
	switch (what) {
	case AFTER_QUIT:
		UI.quit = true;
		break;
	case AFTER_OPEN:
		doc_open(UI.pending_mod, UI.pending_rel);
		break;
	case AFTER_NEW:
		open_new_dialog();
		break;
	case AFTER_MOD:
		UI.mod = UI.pending_mod;
		UI.rel[0] = UI.path[0] = 0;
		free(UI.text);
		free(UI.saved);
		UI.text = UI.saved = NULL;
		check_free(&UI.check);
		if (UI.mod >= 0) {
			rooms_scan(&MODS[UI.mod]);
			if (!UI.shot)
				settings_set("mod", MODS[UI.mod].id);
		}
		break;
	}
}

/* Asks first when there are changes; else does it. */
static void guarded(int what)
{
	if (doc_dirty()) {
		UI.after_modal = what;
		UI.modal = MODAL_UNSAVED;
	} else {
		after(what);
	}
}

/* The open file looked at on disk once a second at most (a still window wakes for it, and draws a
 * frame only when the file changed). Whether it did. */
bool ui_poll_disk(void)
{
	static Uint32 polled;
	if (UI.shot || SDL_GetTicks() - polled < 1000 || UI.modal != MODAL_NONE)
		return false;
	polled = SDL_GetTicks();
	return doc_poll_disk();
}

/* Whether the window moves on its own: the problem's cell pulsing for its first 90 frames. */
bool ui_animating(void)
{
	return (UI.sel_x >= 0 && UI.frame - UI.sel_frame < 90) || view3d_animating();
}

bool ui_wants_quit(void)
{
	guarded(AFTER_QUIT);
	return UI.quit;
}

void ui_title(char *out, size_t n)
{
	if (UI.text)
		snprintf(out, n, "%s%s - %s - " APP_NAME " " EDITOR_VERSION, doc_dirty() ? "* " : "", doc_name(),
		         UI.mod >= 0 ? MODS[UI.mod].name : "?");
	else
		snprintf(out, n, APP_NAME " " EDITOR_VERSION);
}

/* ---- the new room ---- */

static bool create_room(const char *name, int skin, int starter, char *why, size_t n)
{
	if (UI.mod < 0) {
		snprintf(why, n, "Pick a mod first.");
		return false;
	}
	if (!room_name_ok(name)) {
		snprintf(why, n, "A name of letters, digits, - and _ (64 at most).");
		return false;
	}
	char dir[1200], rel[512], path[1800];
	snprintf(dir, sizeof dir, "%s/rooms", MODS[UI.mod].dir);
	snprintf(rel, sizeof rel, "rooms/%s.json", name);
	snprintf(path, sizeof path, "%s/%s", MODS[UI.mod].dir, rel);
	if (file_exists(path)) {
		snprintf(why, n, "%s is there already.", rel);
		return false;
	}
	mkdir_p(dir);
	char *text = starter_text(starter, skin_name(skin));
	bool ok = file_write(path, (uint8_t *)text, strlen(text));
	free(text);
	if (!ok) {
		snprintf(why, n, "Could not write %s.", rel);
		return false;
	}
	rooms_scan(&MODS[UI.mod]);
	doc_open(UI.mod, rel);
	ui_status("Made %s: %s in the %s skin.", rel, starter_titles[starter], skin_title(skin));
	return true;
}

/* ---- the panels ---- */

static void heading(const char *text)
{
	igPushFont(F_BOLD, UI_SIZE);
	igTextColored(colv(C_ACCENT), "%s", text);
	igPopFont();
}

static void left_panel(void)
{
	heading("Mod");
	igSetNextItemWidth(-1);
	const char *preview = UI.mod >= 0 ? MODS[UI.mod].name : NMODS ? "Pick a mod" : "No mod";
	if (igBeginCombo("##mod", preview, 0)) {
		for (int i = 0; i < NMODS; i++) {
			char label[400];
			snprintf(label, sizeof label, "%s%s##m%d", MODS[i].name, MODS[i].outside ? " (outside)" : "", i);
			if (igSelectable_Bool(label, i == UI.mod, 0, v2(0, 0)) && i != UI.mod) {
				UI.pending_mod = i;
				guarded(AFTER_MOD);
			}
		}
		igEndCombo();
	}
	if (UI.mod >= 0)
		igTextColored(colv(C_FAINT), "%s", MODS[UI.mod].id);
	if (igButton("Open a mod folder...", v2(-1, 0))) {
		char dir[1024];
		if (win_pick_folder("Pick a mod's folder (the one with its mod.json)", dir, sizeof dir)) {
			mods_scan(UI.game_dir, dir);
			int m = mod_find(dir);
			if (m < 0)
				ui_status("That folder has no mod.json.");
			else {
				UI.pending_mod = m;
				guarded(AFTER_MOD);
			}
		}
	}
	igSpacing();
	heading("Rooms");
	igBeginDisabled(UI.mod < 0);
	if (igButton("New room...", v2(-1, 0)))
		guarded(AFTER_NEW);
	igEndDisabled();
	igBeginChild_Str("rooms", v2(0, 0), ImGuiChildFlags_Borders, 0);
	if (UI.mod >= 0 && !NROOMS)
		igTextColored(colv(C_DIM), "No layout yet: New room makes one in rooms/.");
	for (int i = 0; i < NROOMS; i++) {
		struct room_file *f = &ROOMS[i];
		char label[700];
		snprintf(label, sizeof label, "%s##r%d", f->rel, i);
		igBeginDisabled(!f->layout);
		if (igSelectable_Bool(label, !strcmp(UI.rel, f->rel), 0, v2(0, 0)) && strcmp(UI.rel, f->rel)) {
			UI.pending_mod = UI.mod;
			snprintf(UI.pending_rel, sizeof UI.pending_rel, "%s", f->rel);
			guarded(AFTER_OPEN);
		}
		igEndDisabled();
		if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
			if (f->layout)
				igSetTooltip("%s, the %s skin", f->rel, f->skin[0] ? f->skin : "?");
			else
				igSetTooltip("%s: %s", f->rel, f->why);
		}
	}
	igEndChild();
}

static const char *const TOOL_TITLES[TOOL_COUNT] = { "Floor and tiles", "Heights", "Start", "Exits", "Spots",
                                                      "Wide spots", "Props", "Rough walls" };
static const char *const SHAPE_TITLES[SHAPE_COUNT] = { "Cell", "Line", "Box", "Fill" };
static const char *const SHAPE_KEYS[SHAPE_COUNT] = { "B", "L", "R", "F" };

ImU32 tile_colour(int skin, int k);   /* grid.c */
ImU32 prop_colour(const char *name, float alpha);

static void swatch(ImU32 c)
{
	V2 p = igGetCursorScreenPos();
	float h = igGetFrameHeight();
	ImDrawList_AddRectFilled(igGetWindowDrawList(), v2(p.x, p.y + 3), v2(p.x + h - 6, p.y + h - 3), c, 3, 0);
	igDummy(v2(h - 2, h));
	igSameLine(0, -1);
}

static void paint_choices(int skin)
{
	igTextColored(colv(C_DIM), "Shape");
	for (int s = 0; s < SHAPE_COUNT; s++) {
		if (s)
			igSameLine(0, -1);
		char label[64];
		snprintf(label, sizeof label, "%s##shape", SHAPE_TITLES[s]);
		bool on = UI.shape == s;
		if (on)
			igPushStyleColor_U32(ImGuiCol_Button, col(C_RAISE));
		if (igButton(label, v2(0, 0)))
			UI.shape = s;
		if (on)
			igPopStyleColor(1);
		igSetItemTooltip("%s (key %s)", SHAPE_TITLES[s], SHAPE_KEYS[s]);
	}
}

/* The game's stock room of the skin's tileset drawn under the grid, to trace or to compare. */
static void shadow_choice(int skin)
{
	char now[64] = "No game room under the grid";
	if (UI.shadow >= 0)
		snprintf(now, sizeof now, "Under it: %s (room %d)", stock_name(UI.shadow), stock_number(UI.shadow));
	igSetNextItemWidth(-1);
	if (igBeginCombo("##shadow", now, 0)) {
		if (igSelectable_Bool("No game room under the grid", UI.shadow < 0, 0, v2(0, 0)))
			UI.shadow = -1;
		for (int i = 0; i < STOCK_COUNT; i++) {
			char label[64];
			snprintf(label, sizeof label, "%s (room %d)", stock_name(i), stock_number(i));
			if (igSelectable_Bool(label, UI.shadow == i, 0, v2(0, 0)))
				UI.shadow = i;
		}
		igEndCombo();
	}
	igSetItemTooltip("One of the game's 10 stock rooms in this skin's tileset, read from your game's files, its "
	                 "floor drawn under the grid to trace or to compare. Never written into the layout.");
	if (UI.shadow >= 0) {
		const unsigned char *cells;
		int n = stock_cells(skin, UI.shadow, &cells);
		if (n < 0)
			igTextColored(colv(C_WARN), "Your game's files have no walk mesh for it.");
		else
			igTextColored(colv(C_FAINT), "%d floor cells, outlined", n);
	}
}

/* ---- the Props tool ---- */

/* The prop chosen changed at once (a face, a box ticked): one step of undo. */
static void prop_change(const struct prop *p)
{
	doc_edit_begin();
	prop_put(&UI.doc, p);
	doc_edit_end();
}

/* The prop chosen changed by a slider: drawn as it moves, one step of undo from its press to its
 * release, then built and checked. */
static void prop_slid(bool changed, const struct prop *p)
{
	if (igIsItemActivated() && !UI.edit_before)
		doc_edit_begin();
	if (changed) {
		bool once = !UI.edit_before;
		if (once)
			doc_edit_begin();
		prop_put(&UI.doc, p);
		doc_write();
		if (once)
			doc_edit_end();
	}
	if (igIsItemDeactivated() && UI.edit_before)
		doc_edit_end();
}

static void prop_take_away(void)
{
	doc_edit_begin();
	prop_remove(&UI.doc, UI.prop_sel);
	doc_edit_end();
	UI.prop_sel = -1;
}

static void prop_kind_tip(const struct prop_kind *k)
{
	if (!igBeginItemTooltip())
		return;
	igPushTextWrapPos(S(320));
	if (!k->free && k->mesh)
		igText("One of the game's meshes, %.1f m along its wall; its shift moves it along the face.", k->width);
	else if (!k->free)
		igText("A square of the wall's picture over %d face%s of its wall.", k->faces, k->faces == 1 ? "" : "s");
	else if (k->top)
		igText("Stands on the top, in a solid cell of the room's square; %.1f m across.", k->width);
	else
		igText("Stands on the floor, %.1f m across.", k->width);
	if (k->light)
		igTextUnformatted("It lights the floor round it.", NULL);
	if (k->scattered)
		igTextUnformatted("The skin also scatters it over the room (Scatter, below).", NULL);
	igPopTextWrapPos();
	igEndTooltip();
}

static void props_tool(int skin)
{
	struct layout *l = &UI.doc;
	int n = skin_props(skin);
	if (UI.prop_brush >= n || (UI.prop_brush < 0 && n))
		UI.prop_brush = n ? 0 : -1;
	igPushTextWrapPos(0);
	if (!props_editable(l)) {
		igTextColored(colv(C_BAD), "The layout's \"props\" is not a list, which RQ MOD refuses: mend it in the file. The "
		              "editor leaves it as it is.");
		igPopTextWrapPos();
		return;
	}
	if (!n) {
		igTextColored(colv(C_DIM), "The %s skin has no props.", skin >= 0 ? skin_title(skin) : l->skin);
		igPopTextWrapPos();
		return;
	}
	static const char *const groups[3] = { "Against a wall", "Standing on the floor", "On the top" };
	for (int gi = 0; gi < 3; gi++) {
		bool any = false;
		for (int k = 0; k < n; k++) {
			struct prop_kind pk;
			if (!skin_prop(skin, k, &pk) || (!pk.free ? 0 : pk.top ? 2 : 1) != gi)
				continue;
			if (!any)
				igTextColored(colv(C_DIM), "%s", groups[gi]);
			any = true;
			swatch(prop_colour(pk.name, 1));
			char label[96];
			snprintf(label, sizeof label, "%s%s##prop%d", pk.name, pk.scattered ? "  (scattered too)" : "", k);
			if (igSelectable_Bool(label, UI.prop_brush == k, 0, v2(0, 0)))
				UI.prop_brush = k;
			prop_kind_tip(&pk);
		}
	}
	if (skin_scatters(skin)) {
		igSpacing();
		bool on = !cJSON_IsFalse(l->scatter);
		if (igCheckbox("Scatter the skin's props", &on)) {
			doc_edit_begin();
			cJSON_Delete(l->scatter);
			l->scatter = on ? NULL : cJSON_CreateFalse();
			doc_edit_end();
		}
		igSetItemTooltip("RQ MOD scatters the skin's rocks, trees or grass over the room by its own rules, off the "
		                 "markers; untick it for only the props placed here (\"scatter\": false).");
	}
	igSpacing();
	struct prop_kind brush;
	bool on_wall = skin_prop(skin, UI.prop_brush, &brush) && !brush.free;
	igTextColored(colv(C_FAINT), "Left button: the prop %s, or take one and drag it. Right button: take it away.",
	              on_wall ? "against the wall nearest the mouse" : "where the mouse points");
	/* the prop chosen */
	struct prop p;
	if (UI.prop_sel >= 0 && !prop_get(l, UI.prop_sel, &p))
		UI.prop_sel = -1;
	igSpacing();
	igSeparator();
	if (UI.prop_sel < 0) {
		int c = props_count(l);
		igTextColored(colv(C_DIM), "%d prop%s placed. Click one to change it.", c, c == 1 ? "" : "s");
		igPopTextWrapPos();
		return;
	}
	struct prop_kind pk;
	int ki = skin_prop_find(skin, p.kind);
	bool known = ki >= 0 && skin_prop(skin, ki, &pk);
	igPushFont(F_BOLD, UI_SIZE);
	igText("%s on cell %d,%d", p.kind, p.x, p.z);
	igPopFont();
	if (!known)
		igTextColored(colv(C_BAD), "The %s skin has no prop so named.", skin >= 0 ? skin_title(skin) : l->skin);
	igPushID_Str("picked");
	float w = S(150);
	if (p.face) {
		igTextColored(colv(C_DIM), "Against the face");
		static const char fs[4] = { 'N', 'E', 'S', 'W' };
		for (int f = 0; f < 4; f++) {
			char label[8] = { fs[f], 0 };
			if (f)
				igSameLine(0, -1);
			if (igRadioButton_Bool(label, p.face == fs[f]) && p.face != fs[f]) {
				p.face = fs[f];
				prop_change(&p);
			}
		}
		if (known && pk.mesh) {
			float s = (float)p.shift;
			igSetNextItemWidth(w);
			bool ch = igSliderFloat("Shift", &s, -2, 2, "%.2f m", ImGuiSliderFlags_AlwaysClamp);
			if (ch) {
				p.shift = round_to(s, 0.05);
				p.has_shift = p.shift != 0;
			}
			prop_slid(ch, &p);
			igSetItemTooltip("Along its face from the face's middle, -2 to 2 m: east on a north or south face, north on "
			                 "an east or west one.");
		}
	} else {
		float off[2] = { (float)p.east, (float)p.north };
		igSetNextItemWidth(w);
		bool ch = igDragFloat2("Offset", off, 0.05f, -6, 6, "%.2f m", ImGuiSliderFlags_AlwaysClamp);
		if (ch) {
			p.east = round_to(off[0], 0.05);
			p.north = round_to(off[1], 0.05);
			p.has_offset = p.east != 0 || p.north != 0;
		}
		prop_slid(ch, &p);
		igSetItemTooltip("East and north of its cell's middle, -6 to 6 m. Dragging it on the grid sets it too.");
		bool apart = p.nsize == 2;
		if (igCheckbox("Across and up apart", &apart)) {
			if (apart)
				p.nsize = 2;
			else {
				p.up = p.across;
				p.nsize = p.across == 1 ? 0 : 1;
			}
			prop_change(&p);
		}
		if (apart) {
			float sz[2] = { (float)p.across, (float)p.up };
			igSetNextItemWidth(w);
			ch = igDragFloat2("Size", sz, 0.01f, 0.1f, 4, "%.2f", ImGuiSliderFlags_AlwaysClamp);
			if (ch) {
				p.across = round_to(sz[0], 0.05);
				p.up = round_to(sz[1], 0.05);
			}
			prop_slid(ch, &p);
		} else {
			float s = (float)(p.nsize ? p.across : 1);
			igSetNextItemWidth(w);
			ch = igSliderFloat("Size", &s, 0.1f, 4, "%.2f", ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);
			if (ch) {
				p.across = p.up = round_to(s, 0.05);
				p.nsize = p.across == 1 ? 0 : 1;
			}
			prop_slid(ch, &p);
		}
		igSetItemTooltip("Against the game's copy (1), 0.1 to 4.");
		bool by_place = !p.has_turn;
		if (igCheckbox("Turned by its place", &by_place)) {
			p.has_turn = !by_place;
			p.turn = 0;
			prop_change(&p);
		}
		igSetItemTooltip("With no turn of its own RQ MOD turns it by its cell, as it turns the props it scatters.");
		if (!by_place) {
			float t = (float)p.turn;
			igSetNextItemWidth(w);
			ch = igSliderFloat("Turn", &t, -180, 180, "%.0f deg", ImGuiSliderFlags_AlwaysClamp);
			if (ch)
				p.turn = round_to(t, 1);
			prop_slid(ch, &p);
			igSetItemTooltip("Degrees clockwise, seen from above, from the game's copy as it stands.");
		}
	}
	if (p.other)
		igTextColored(colv(C_WARN), "It has keys the editor does not know, kept as they are.");
	if (igButton("Take it away", v2(-1, 0)))
		prop_take_away();
	igSetItemTooltip("Delete");
	igPopID();
	igPopTextWrapPos();
}

/* ---- the Rough walls tool ---- */

static int do_wall_t;   /* the chosen corner's point a --do wallto= drags */

/* A change made by a slider or a field: drawn as it moves, one step of undo from its press to its
 * release, then built and checked. Called after the item, with whether it changed; apply makes the
 * change. */
static void walls_slid(bool changed, void (*apply)(const void *), const void *arg)
{
	if (igIsItemActivated() && !UI.edit_before)
		doc_edit_begin();
	if (changed) {
		bool once = !UI.edit_before;
		if (once)
			doc_edit_begin();
		apply(arg);
		doc_write();
		if (once)
			doc_edit_end();
	}
	if (igIsItemDeactivated() && UI.edit_before)
		doc_edit_end();
}

static void apply_rough(const void *arg)
{
	walls_set_rough(&UI.doc, *(const double *)arg);
}

struct corner_numbers {
	double into[3], along[3];
	int moved;
};

static void apply_corner(const void *arg)
{
	const struct corner_numbers *c = arg;
	walls_set(&UI.doc, UI.wall_x, UI.wall_z, c->into, c->along, c->moved);
}

static void walls_seed_to(int seed)
{
	doc_edit_begin();
	walls_set_seed(&UI.doc, seed);
	doc_edit_end();
}

static void walls_put_back(int x, int z)
{
	doc_edit_begin();
	walls_remove(&UI.doc, x, z);
	doc_edit_end();
}

static const char *corner_kind(const struct rq_layout_corner *c)
{
	if (c->drop)
		return c->kind == 's' ? "a cliff's straight edge" : c->kind == 'o' ? "a cliff round the floor's corner"
		                                                                   : "a cliff in the floor's corner";
	return c->kind == 's' ? "a straight wall" : c->kind == 'o' ? "the floor's outer corner" : "the floor's inner corner";
}

static void walls_tool(int skin)
{
	struct layout *l = &UI.doc;
	igPushTextWrapPos(0);
	if (!skin_rough(skin)) {
		igTextColored(colv(C_DIM), "The %s skin's walls are straight on the cells' sides.",
		              skin >= 0 ? skin_title(skin) : l->skin);
		igPopTextWrapPos();
		return;
	}
	float w = S(150);
	/* how much the walls vary */
	float r = (float)walls_rough(l);
	igSetNextItemWidth(w);
	bool ch = igSliderFloat("Variation", &r, 0, 2, "%.2f", ImGuiSliderFlags_AlwaysClamp);
	double rv = round_to(r, 0.05);
	walls_slid(ch, apply_rough, &rv);
	igSetItemTooltip("How far the walls stray from the cells' sides: 1 the game's (the default), 0 straight on them, "
	                 "2 twice the game's (\"rough\").");
	/* another draw */
	int seed = walls_seed(l);
	igSetNextItemWidth(w);
	if (igInputInt("Draw", &seed, 1, 100, 0)) {
		seed = seed < 0 ? 0 : seed > 999999 ? 999999 : seed;
		if (seed != walls_seed(l))
			walls_seed_to(seed);
	}
	igSetItemTooltip("Another draw of the same cells: the walls, the scattered props and the patches on the floor "
	                 "and the top; 0 the builder's own (\"seed\").");
	if (igButton("Another draw", v2(-1, 0)))
		walls_seed_to(walls_seed(l) % 999999 + 1);
	igSpacing();
	/* the corners */
	int n = walls_count(l), shown;
	bool stale;
	const struct rq_layout_corner *cs = walls_shown(l, &shown, &stale);
	if (!walls_editable(l)) {
		igTextColored(colv(C_BAD), "The layout's \"corners\" is not a list, which RQ MOD refuses: mend it in the file, or "
		              "put them all back.");
	} else if (!cs) {
		igTextColored(colv(C_DIM), "The corners show once RQ MOD builds the room.");
	} else if (stale) {
		igTextColored(colv(C_WARN), "RQ MOD did not build the room at the last change: the corners are as it last drew "
		              "them (the problems below say why; Undo, or put one back).");
	}
	igTextColored(colv(C_DIM), "%d of %d corner%s placed by hand", n, shown, shown == 1 ? "" : "s");
	igBeginDisabled(!l->corners);
	if (igButton("Put them all back", v2(-1, 0))) {
		doc_edit_begin();
		walls_remove_all(l);
		doc_edit_end();
	}
	igEndDisabled();
	igSetItemTooltip("Every corner as the builder draws it (\"corners\" taken away).");
	igSpacing();
	igTextColored(colv(C_FAINT), "Each corner of the floor's outline shows the wall's foot (where the floor ends), its "
	              "middle and its top. Left button: take one and drag it. Right button: the corner back as the builder "
	              "draws it.");
	/* the corner chosen */
	const struct rq_layout_corner *c = UI.wall_x >= 0 ? walls_corner_at(l, UI.wall_x, UI.wall_z) : NULL;
	igSpacing();
	igSeparator();
	if (!c) {
		UI.wall_x = UI.wall_z = -1;
		igTextColored(colv(C_DIM), "Click a corner's point to change it.");
		igPopTextWrapPos();
		return;
	}
	igPushFont(F_BOLD, UI_SIZE);
	igText("Corner %d,%d", c->x, c->z);
	igPopFont();
	igTextColored(colv(C_DIM), "%s, %s; %s", corner_kind(c),
	              c->drop ? (c->deep ? "the drop two cells deep or more" : "the drop one cell wide")
	                      : (c->deep ? "rock two cells deep or more" : "rock one cell wide"),
	              c->given ? "placed by hand" : "as the builder draws it");
	struct corner_numbers cn;
	for (int t = 0; t < 3; t++) {
		cn.into[t] = c->into[t];
		cn.along[t] = c->along[t];
	}
	igPushID_Str("corner");
	float into[3] = { c->into[0], c->into[1], c->into[2] }, along[3] = { c->along[0], c->along[1], c->along[2] };
	igTextColored(colv(C_DIM), c->drop ? "Into the drop: edge, middle, bottom (m)" : "Into the rock: foot, middle, top (m)");
	igSetNextItemWidth(-1);
	ch = igDragFloat3("##into", into, 0.01f, -4, 4, "%.2f", 0);
	cn.moved = 0;
	for (int t = 0; t < 3; t++)
		if (into[t] != c->into[t])
			cn.moved = t;
	for (int t = 0; t < 3; t++)
		cn.into[t] = into[t];
	walls_slid(ch, apply_corner, &cn);
	igSetItemTooltip(c->kind == 's' ? "Across the wall from the corner; under 0 into the floor (%.1f at most)."
	                                : "Along the diagonal from the corner; under 0 into the floor (%.1f at most).",
	                 (double)-c->foot_min);
	igTextColored(colv(C_DIM), "Along the wall (m)");
	igSetNextItemWidth(-1);
	ch = igDragFloat3("##along", along, 0.01f, -4, 4, "%.2f", 0);
	for (int t = 0; t < 3; t++) {
		cn.into[t] = c->into[t];
		if (along[t] != c->along[t])
			cn.moved = t;
		cn.along[t] = along[t];
	}
	walls_slid(ch, apply_corner, &cn);
	igSetItemTooltip("The way into the rock turned a quarter to the left, seen from above.");
	igTextColored(colv(C_FAINT), "Within %.1f m %s of the corner, its foot at most %.1f m into the floor.",
	              (double)(c->kind == 's' ? (c->ie != 0 ? c->reach_e : c->reach_n) : c->reach_e),
	              c->kind == 's' ? "across" : "each way", (double)-c->foot_min);
	igBeginDisabled(!c->given);
	if (igButton("Put it back", v2(-1, 0)))
		walls_put_back(c->x, c->z);
	igEndDisabled();
	igSetItemTooltip("As the builder draws it. Delete");
	igPopID();
	igPopTextWrapPos();
}

static void tools_panel(void)
{
	int skin = skin_find(UI.doc.skin);
	heading("Skin");
	igSetNextItemWidth(-1);
	if (igBeginCombo("##skin", skin >= 0 ? skin_title(skin) : UI.doc.skin, 0)) {
		for (int i = 0; i < skin_count(); i++) {
			if (skin_own(i) && (i == 0 || !skin_own(i - 1)))
				igSeparatorText("The mod's skins");
			const char *why = skin_refused(i);
			igBeginDisabled(why != NULL);
			if (igSelectable_Bool(skin_title(i), i == skin, 0, v2(0, 0)) && i != skin)
				doc_set_skin(skin_name(i));
			igEndDisabled();
			if (why && igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
				igSetTooltip("RQ MOD refuses it: %s", why);
			else if (skin_own(i) && igIsItemHovered(0))
				igSetTooltip("A skin of the mod's own, on the %s skin's rules", skin_title(skin_base(i)));
		}
		igEndCombo();
	}
	igPushTextWrapPos(0);
	if (skin < 0)
		igTextColored(colv(C_BAD), "RQ MOD has no skin \"%s\", and the mod has no skin file so named.", UI.doc.skin);
	else if (skin_refused(skin))
		igTextColored(colv(C_BAD), "RQ MOD refuses this skin file: %s", skin_refused(skin));
	else if (skin_own(skin))
		igTextColored(colv(C_DIM), "The mod's own, on the %s skin's rules.", skin_title(skin_base(skin)));
	igPopTextWrapPos();
	shadow_choice(skin);
	igSpacing();
	heading("Tool");
	for (int t = 0; t < TOOL_COUNT; t++) {
		bool off = (t == TOOL_HEIGHT && skin_rough(skin)) || (t == TOOL_PROP && !skin_props(skin))
		        || (t == TOOL_WALL && !skin_rough(skin));
		igBeginDisabled(off);
		if (igSelectable_Bool(TOOL_TITLES[t], UI.tool == t, 0, v2(0, 0)))
			UI.tool = t;
		igEndDisabled();
		if (off && igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
			igSetTooltip(t == TOOL_PROP ? "The %s skin has no props."
			             : t == TOOL_WALL ? "The %s skin's walls are straight on the cells' sides."
			                              : "The %s skin's floor is all at 0 m.",
			             skin >= 0 ? skin_title(skin) : UI.doc.skin);
	}
	igSpacing();
	igSeparator();
	switch (UI.tool) {
	case TOOL_PAINT: {
		paint_choices(skin);
		igSpacing();
		igTextColored(colv(C_DIM), "Paint");
		swatch(col(C_PAGE));
		if (igSelectable_Bool("Solid  #", UI.brush == '#', 0, v2(0, 0)))
			UI.brush = '#', UI.brush_tile = -1;
		for (int k = 0; k < skin_floors(skin); k++) {
			char label[160];
			const char *pat = skin_floor_pattern(skin, k);
			char ch = 0;
			for (int c = 33; c < 127 && !ch; c++)
				if (!strcmp(UI.doc.tile[c], skin_floor_name(skin, k)))
					ch = (char)c;
			if (!ch && k == 0 && !UI.doc.tile['.'][0])
				ch = '.';
			snprintf(label, sizeof label, "%s%s%s  %c##tile%d", skin_floor_name(skin, k), k ? "" : " (its floor)",
			         pat && !strcmp(pat, "patches") ? ", patches" : "", ch ? ch : ' ', k);
			swatch(tile_colour(skin, k));
			if (igSelectable_Bool(label, UI.brush != '#' && UI.brush_tile == k, 0, v2(0, 0))) {
				char c = layout_tile_char(&UI.doc, skin, k, false);
				if (c) {
					UI.brush = c;
					UI.brush_tile = k;
				} else {
					ui_status("No character is left for another tile.");
				}
			}
		}
		if (UI.brush != '#' && UI.brush_tile >= 0) {
			const char *pat = skin_floor_pattern(skin, UI.brush_tile);
			if (pat && !strcmp(pat, "patches")) {
				igTextColored(colv(C_FAINT), "Painting with '%c'.", UI.brush);
				if (igButton("A second patch", v2(-1, 0))) {
					char c = layout_tile_char(&UI.doc, skin, UI.brush_tile, true);
					if (c)
						UI.brush = c;
				}
				igSetItemTooltip("A patch's border goes round the cells of its character: two patches that touch "
				                 "take two characters.");
			}
		}
		igSpacing();
		igTextColored(colv(C_FAINT), "Left button: paint. Right: solid.");
		break;
	}
	case TOOL_HEIGHT: {
		paint_choices(skin);
		igSpacing();
		igTextColored(colv(C_DIM), "Height of the floor (m)");
		for (int d = 0; d <= 9; d++) {
			char label[16];
			snprintf(label, sizeof label, "%d##lv", d);
			if (d % 5)
				igSameLine(0, -1);
			bool on = UI.level == '0' + d;
			if (on)
				igPushStyleColor_U32(ImGuiCol_Button, col(C_RAISE));
			if (igButton(label, v2(S(30), 0)))
				UI.level = (char)('0' + d);
			if (on)
				igPopStyleColor(1);
		}
		igTextColored(colv(C_DIM), "A ramp rising to the");
		static const char arrows[4] = { '^', '>', 'v', '<' };
		static const char *const arrow_names[4] = { "N", "E", "S", "W" };
		for (int a = 0; a < 4; a++) {
			char label[16];
			snprintf(label, sizeof label, "%s##ar", arrow_names[a]);
			if (a)
				igSameLine(0, -1);
			bool on = UI.level == arrows[a];
			if (on)
				igPushStyleColor_U32(ImGuiCol_Button, col(C_RAISE));
			if (igButton(label, v2(S(30), 0)))
				UI.level = arrows[a];
			if (on)
				igPopStyleColor(1);
		}
		igSpacing();
		igPushTextWrapPos(0);
		igTextColored(colv(C_FAINT), "A ramp runs from the flat floor behind it to a higher one ahead, 2 m a cell at "
		              "most; floors of two heights side by side are a ledge. Right button: 0 m.");
		igPopTextWrapPos();
		break;
	}
	case TOOL_START: {
		igTextColored(colv(C_DIM), "The party faces");
		for (int f = 0; f < 4; f++) {
			static const char fs[4] = { 'N', 'E', 'S', 'W' };
			char label[16];
			snprintf(label, sizeof label, "%c##face", fs[f]);
			if (f)
				igSameLine(0, -1);
			if (igRadioButton_Bool(label, UI.facing == fs[f]))
				UI.facing = fs[f];
		}
		igTextColored(colv(C_FAINT), "Left button: the start. Right: none.");
		break;
	}
	case TOOL_EXIT: {
		igTextColored(colv(C_DIM), "The exit on the side");
		for (int s = 0; s < 4; s++) {
			char label[16];
			snprintf(label, sizeof label, "%c##side", SIDE_CHARS[s]);
			if (s)
				igSameLine(0, -1);
			if (igRadioButton_Bool(label, UI.exit_side == s))
				UI.exit_side = s;
		}
		igPushTextWrapPos(0);
		igTextColored(colv(C_FAINT), "The party arrives by an exit on the cell beside it toward the room (outlined). "
		              "Right button: no exit there.");
		igPopTextWrapPos();
		break;
	}
	case TOOL_SPOT:
	case TOOL_WIDE:
		igPushTextWrapPos(0);
		igTextColored(colv(C_FAINT), UI.tool == TOOL_SPOT
		              ? "Spots: where a quest's objects stand (the game takes 25). Left button: a spot. Right: none."
		              : "Wide spots: for a large object (the game takes 5). Left button: a wide spot. Right: none.");
		igPopTextWrapPos();
		break;
	case TOOL_PROP:
		props_tool(skin);
		break;
	case TOOL_WALL:
		walls_tool(skin);
		break;
	}
	igSpacing();
	igSeparator();
	heading("The room");
	if (UI.text) {
		int floor = layout_floor_count(&UI.doc);
		if (UI.check.done && UI.check.taken)
			igText("%d floor cells, %d reached from the start", floor, UI.check.reached);
		else
			igText("%d floor cells", floor);
		igText("Spots %d of %d, wide spots %d of %d", UI.doc.nspots, GAME_SPOTS, UI.doc.nwide, GAME_WIDE);
		if (UI.check.done && UI.check.built)
			igTextColored(colv(C_FAINT), "%d walls, a top of %d cells, %d triangles", UI.check.walls, UI.check.top,
			              UI.check.triangles);
		if (UI.doc.props || skin_props(skin)) {
			int np = props_count(&UI.doc);
			igTextColored(colv(C_FAINT), "%d prop%s placed%s", np, np == 1 ? "" : "s",
			              !skin_scatters(skin) ? "" : cJSON_IsFalse(UI.doc.scatter) ? ", none scattered" : ", the skin's scattered");
		}
		bool can = UI.check.done && UI.check.taken;
		igBeginDisabled(!can);
		if (igButton("Export for Blender...##export", v2(-1, 0)))
			export_pick();
		igEndDisabled();
		if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled | ImGuiHoveredFlags_DelayShort))
			igSetTooltip("%s", can
			             ? "The room as RQ MOD builds it, as a .glb with its walk mesh and its markers as empties\n"
			               "(start.N, exit.E, spot01...), to model a room of your own on it in Blender and give it to\n"
			               "rq.dungeon.room's file. It holds the game's own pictures from your copy: for your own\n"
			               "use, never in a mod's release; put pictures of your own in their place."
			             : "RQ MOD does not take this room yet: fix its problems first.");
	}
	igSpacing();
	heading("In the mod's Lua");
	char *line = lua_line();
	igPushFont(F_MONO, MONO_SIZE);
	igPushTextWrapPos(0);
	igTextUnformatted(line, NULL);
	igPopTextWrapPos();
	igPopFont();
	igBeginDisabled(!UI.text);
	if (igButton("Copy the line", v2(-1, 0))) {
		igSetClipboardText(line);
		ui_status("The Lua line is copied.");
	}
	igEndDisabled();
	free(line);
}

static void problems_panel(void)
{
	struct check *c = &UI.check;
	if (!UI.text) {
		igTextColored(colv(C_DIM), "RQ MOD's problems with the room show here.");
		return;
	}
	if (!c->done) {
		igTextColored(colv(C_DIM), "Not checked yet.");
		return;
	}
	igPushFont(F_BOLD, UI_SIZE);
	if (c->taken)
		igTextColored(colv(C_OK), "RQ MOD takes it");
	else
		igTextColored(colv(C_BAD), "RQ MOD refuses it");
	igPopFont();
	igSameLine(0, -1);
	char took[32];
	if (c->ms < 0.05)
		snprintf(took, sizeof took, "under 0.1 ms");
	else
		snprintf(took, sizeof took, "%.1f ms", c->ms);
	igTextColored(colv(C_DIM), "%d error%s, %d note%s  -  checked in %s%s", c->nerrors, c->nerrors == 1 ? "" : "s",
	              c->nnotes, c->nnotes == 1 ? "" : "s", took, G.h.red ? "" : "  -  the game's files not read: props left out");
	igBeginChild_Str("problems", v2(0, 0), 0, 0);
	for (int i = 0; i < c->nrows; i++) {
		struct problem_row *p = &c->rows[i];
		igPushID_Int(i);
		igPushStyleColor_U32(ImGuiCol_Text, col(p->error ? C_BAD : C_DIM));
		char label[48];
		snprintf(label, sizeof label, "%s##p", p->error ? "Error" : "Note");
		if (igSelectable_Bool(label, UI.problem == i, ImGuiSelectableFlags_SpanAllColumns, v2(S(46), 0))) {
			UI.problem = i;
			if (p->x >= 0) {
				UI.sel_x = p->x;
				UI.sel_z = p->z;
				UI.sel_frame = UI.frame;
				grid_center(p->x, p->z);
			}
		}
		igPopStyleColor(1);
		igSameLine(0, -1);
		igPushTextWrapPos(0);
		igTextUnformatted(p->text, NULL);
		igPopTextWrapPos();
		igPopID();
	}
	igEndChild();
}

/* ---- Play in the game (game.c) ---- */

/* Why Play cannot go now, or "". */
static const char *game_blocked(char *why, size_t n)
{
	why[0] = 0;
	if (UI.mod < 0 || !UI.text) {
		snprintf(why, n, "Open a room first");
		return why;
	}
	if (!UI.rel[0] || !UI.path[0]) {
		snprintf(why, n, "Save the room in the mod's folder first");
		return why;
	}
	if (UI.check.done && UI.check.nerrors) {
		snprintf(why, n, "RQ MOD does not take this room: %d problem%s to fix first (below)", UI.check.nerrors,
		         UI.check.nerrors == 1 ? "" : "s");
		return why;
	}
	int st = game_state();
	const char *pm;
	int ps = game_play_state(&pm, NULL, NULL);
	if (st != GAME_READY) {
		char pill[300], tip[900];
		int c;
		game_pill(pill, sizeof pill, &c, tip, sizeof tip);
		snprintf(why, n, "%s%s%s", pill, tip[0] ? ". " : "", tip);
	} else if (game_paused()) {
		snprintf(why, n, "The game is paused (rqmod-ctl pause): Play waits for rqmod-ctl resume");
	} else if (ps == PLAY_STARTING) {
		snprintf(why, n, "The play starts in the game: wait for its map");
	} else if (ps == PLAY_STOPPING) {
		snprintf(why, n, "The play stops: wait for the hub");
	} else if (ps == PLAY_PLAYING && pm && strcmp(pm, MODS[UI.mod].id)) {
		snprintf(why, n, "A play of %s runs in the game: Stop it first", pm);
	}
	return why;
}

/* Play: the room saved first (what plays is what is on disk), then sent; the party on the start, or
 * on cell x,z (x < 0: none) facing the start's way. */
static bool game_go(int x, int z, char f)
{
	char why[1200];
	if (game_blocked(why, sizeof why)[0]) {
		ui_status("Play: %s", why);
		return false;
	}
	if (doc_dirty() && !doc_save())
		return false;
	if (!game_play(x, z, f ? f : UI.doc.facing, why, sizeof why)) {
		ui_status("Play: %s", why);
		return false;
	}
	return true;
}

/* F6: from the cell under the mouse, on the grid or in the 3D view. */
static void game_go_here(void)
{
	if (UI.hover_x < 0) {
		ui_status("Play from a cell: put the mouse on a floor cell, on the grid or in the 3D view, then F6");
		return;
	}
	game_go(UI.hover_x, UI.hover_z, 0);
}

static bool game_can_stop(void)
{
	return game_state() == GAME_READY && game_play_state(NULL, NULL, NULL) == PLAY_PLAYING;
}

/* The game's state: a dot and a few words, w wide at most. */
static void game_pill_draw(float w)
{
	char text[300], tip[900];
	int c = C_FAINT;
	game_pill(text, sizeof text, &c, tip, sizeof tip);
	if (w < S(60))
		return;
	float h = igGetFrameHeight();
	char cut[300];
	snprintf(cut, sizeof cut, "%s", text);
	V2 ts = igCalcTextSize(cut, NULL, false, -1);
	while (ts.x + S(30) > w && strlen(cut) > 4) {
		/* a character less at a time (whole UTF-8 characters), an ellipsis at the end */
		char *e = strstr(cut, "\xE2\x80\xA6");
		if (e && e[3] == 0)
			*e = 0;
		size_t k = strlen(cut);
		do
			k--;
		while (k > 0 && ((unsigned char)cut[k] & 0xC0) == 0x80);
		snprintf(cut + k, sizeof cut - k, "\xE2\x80\xA6");
		ts = igCalcTextSize(cut, NULL, false, -1);
	}
	float pw = ts.x + S(30);
	V2 p = igGetCursorScreenPos();
	igInvisibleButton("##gamepill", v2(pw, h), 0);
	bool cutoff = strcmp(cut, text) != 0;
	if ((tip[0] || cutoff) && igIsItemHovered(ImGuiHoveredFlags_DelayShort))
		igSetTooltip("%s%s%s", cutoff ? text : "", cutoff && tip[0] ? "\n" : "", tip);
	ImDrawList *dl = igGetWindowDrawList();
	ImDrawList_AddRectFilled(dl, p, v2(p.x + pw, p.y + h), col_a(c, c == C_FAINT ? 0.06f : 0.13f), h / 2, 0);
	ImDrawList_AddRect(dl, p, v2(p.x + pw, p.y + h), col_a(c, c == C_FAINT ? 0.35f : 0.55f), h / 2, S(1), 0);
	ImDrawList_AddCircleFilled(dl, v2(p.x + S(13), p.y + h / 2), S(3.5f), col(c), 12);
	ImDrawList_AddText_Vec2(dl, v2(p.x + S(22), p.y + (h - ts.y) / 2), col(c == C_FAINT || c == C_OK ? C_DIM : c),
	                        cut, NULL);
}

/* Play and Stop for the game running, and its pill, up to x = right in the window. */
static void game_buttons(float right)
{
	igSameLine(0, S(20));
	char why[1200];
	bool blocked = game_blocked(why, sizeof why)[0] != 0;
	const char *pm;
	bool again = game_play_state(&pm, NULL, NULL) == PLAY_PLAYING && pm && UI.mod >= 0 && !strcmp(pm, MODS[UI.mod].id);
	igBeginDisabled(blocked);
	if (igButton(again ? "\xE2\x96\xB6  Play again##gameplay" : "\xE2\x96\xB6  Play##gameplay", v2(0, 0)))
		game_go(-1, -1, 0);
	igEndDisabled();
	if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled | ImGuiHoveredFlags_DelayShort))
		igSetTooltip("%s", blocked ? why : again
		             ? "Saves the room, builds it again in the game and walks the party into it anew, on its start (F5).\n"
		               "F6 with the mouse on a floor cell: the party there."
		             : "Saves the room and plays it in the game, which must show the hub with a save loaded: a quest of "
		               "RQ MOD's own on the room, each exit leading back into it, no random fights, the party on its "
		               "start (F5). The quest leaves nothing in the save and writes no save.\n"
		               "F6 with the mouse on a floor cell: the party there.");
	igSameLine(0, S(6));
	bool can_stop = game_can_stop();
	igBeginDisabled(!can_stop);
	if (igButton("\xE2\x96\xA0  Stop##gamestop", v2(0, 0)))
		game_stop();
	igEndDisabled();
	if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled | ImGuiHoveredFlags_DelayShort))
		igSetTooltip("%s", can_stop ? "Ends the play as with the escape device: its result screen, then the hub (Shift+F5)"
		                            : "No play runs in the game");
	igSameLine(0, S(12));
	game_pill_draw(right - igGetCursorPosX());
}

static void top_bar(void)
{
	igPushFont(F_BOLD, UI_SIZE);
	igText("%s", UI.text ? doc_name() : APP_NAME);
	igPopFont();
	if (UI.text && doc_dirty()) {
		igSameLine(0, -1);
		igTextColored(colv(C_ACCENT), "(changed)");
	}
	igSameLine(0, S(20));
	igBeginDisabled(!UI.text || !doc_dirty());
	if (igButton("Save", v2(0, 0)))
		doc_save();
	igEndDisabled();
	igSetItemTooltip("Ctrl+S");
	igSameLine(0, -1);
	igBeginDisabled(!UI.nundo);
	if (igButton("Undo", v2(0, 0)))
		doc_undo();
	igEndDisabled();
	igSetItemTooltip("Ctrl+Z");
	igSameLine(0, -1);
	igBeginDisabled(!UI.nredo);
	if (igButton("Redo", v2(0, 0)))
		doc_redo();
	igEndDisabled();
	igSetItemTooltip("Ctrl+Y");
	igSameLine(0, -1);
	if (igButton("Fit", v2(0, 0)))
		UI.fit = true;
	igSetItemTooltip("The whole grid in the view (Home)");
	/* what the middle shows */
	igSameLine(0, S(20));
	for (int i = 0; i < VIEW_COUNT; i++) {
		if (i)
			igSameLine(0, S(2));
		bool lit = UI.view == i;
		if (lit)
			igPushStyleColor_U32(ImGuiCol_Button, col(C_RAISE));
		if (igButton(view_titles[i], v2(0, 0))) {
			UI.view = i;
			if (!UI.shot)
				settings_set("view", view_keys[i]);
		}
		if (lit)
			igPopStyleColor(1);
	}
	igSetItemTooltip("F2: the grid, the grid and the room in 3D, the room in 3D");
	/* the look, at the right; Play, Stop and the game's pill before it */
	float w = S(130);
	game_buttons(igGetWindowWidth() - w - S(24));
	igSameLine(igGetWindowWidth() - w - S(12), -1);
	igSetNextItemWidth(w);
	if (igBeginCombo("##look", look_names[LOOK], 0)) {
		for (int i = 0; i < LOOK_COUNT; i++)
			if (igSelectable_Bool(look_names[i], i == LOOK, 0, v2(0, 0))) {
				look_apply(i);
				if (!UI.shot)
					settings_set("look", look_keys[i]);
			}
		igEndCombo();
	}
	/* the status, or the cell under the mouse */
	char line[600] = "";
	if (UI.hover_x >= 0) {
		int skin = skin_find(UI.doc.skin);
		int i = UI.hover_x + GRID * UI.hover_z;
		bool floor = UI.doc.cell[i] != '#';
		int t = layout_cell_tile(&UI.doc, skin, UI.hover_x, UI.hover_z);
		char lv[48] = "";
		if (floor) {
			char c = UI.doc.level[i];
			if (c >= '0' && c <= '9')
				snprintf(lv, sizeof lv, ", %c m", c);
			else
				snprintf(lv, sizeof lv, ", a ramp rising %s", c == '^' ? "north" : c == '>' ? "east" : c == 'v' ? "south" : "west");
		}
		snprintf(line, sizeof line, "Cell %d,%d: %s%s%s%s%s", UI.hover_x, UI.hover_z,
		         floor ? "floor" : "solid", floor ? " (" : "", floor ? (t >= 0 ? skin_floor_name(skin, t) : "no tile") : "",
		         floor ? ")" : "", lv);
		int idx;
		int m = layout_mark_at(&UI.doc, UI.hover_x, UI.hover_z, &idx);
		size_t k = strlen(line);
		if (m == 'S')
			snprintf(line + k, sizeof line - k, ", the start");
		else if (m == 'p')
			snprintf(line + k, sizeof line - k, ", spot %d", idx + 1);
		else if (m == 'w')
			snprintf(line + k, sizeof line - k, ", wide spot %d", idx + 1);
		else if (m)
			snprintf(line + k, sizeof line - k, ", the %c exit", m == 's' ? 'S' : m);
		char on[240];
		if (props_on_cell(&UI.doc, UI.hover_x, UI.hover_z, on, sizeof on)) {
			k = strlen(line);
			snprintf(line + k, sizeof line - k, ", %s", on);
		}
		if (UI.hover_x >= SQUARE_LO && UI.hover_x <= SQUARE_HI && UI.hover_z >= SQUARE_LO && UI.hover_z <= SQUARE_HI)
			;
		else {
			k = strlen(line);
			snprintf(line + k, sizeof line - k, " (outside the game's 30 by 30 square)");
		}
	}
	char copied[80], why[900];
	if (frame_copied(copied, sizeof copied, why, sizeof why)) {
		igTextColored(colv(C_WARN), "%s", copied);
		if (igIsItemHovered(ImGuiHoveredFlags_DelayShort))
			igSetTooltip("%s", why);
		igSameLine(0, S(16));
	}
	igTextColored(colv(C_DIM), "%s", line[0] ? line : UI.status[0] ? UI.status : " ");
}

/* ---- the dialogs ---- */

static void modal_unsaved(void)
{
	igTextUnformatted("Save the changes first?", NULL);
	igTextColored(colv(C_DIM), "%s has changes that are not saved.", doc_name());
	igSpacing();
	if (igButton("Save", v2(S(110), 0))) {
		igCloseCurrentPopup();
		UI.modal = MODAL_NONE;
		if (doc_save())
			after(UI.after_modal);
	}
	igSameLine(0, -1);
	if (igButton("Don't save", v2(S(110), 0))) {
		igCloseCurrentPopup();
		UI.modal = MODAL_NONE;
		free(UI.saved);
		UI.saved = UI.text ? xstrdup(UI.text) : NULL;
		after(UI.after_modal);
	}
	igSameLine(0, -1);
	if (igButton("Cancel", v2(S(110), 0)) || igIsKeyPressed_Bool(ImGuiKey_Escape, false)) {
		igCloseCurrentPopup();
		UI.modal = MODAL_NONE;
	}
}

static void modal_changed(void)
{
	igTextUnformatted("The file changed on disk.", NULL);
	igTextColored(colv(C_DIM), "%s was changed by another program, and the window has changes of its own.", doc_name());
	igSpacing();
	if (igButton("Read it again", v2(S(150), 0))) {
		igCloseCurrentPopup();
		UI.modal = MODAL_NONE;
		char path[1600];
		snprintf(path, sizeof path, "%s", UI.path);
		doc_open_path(path);
	}
	igSetItemTooltip("The window's changes are lost.");
	igSameLine(0, -1);
	if (igButton("Keep mine", v2(S(150), 0)) || igIsKeyPressed_Bool(ImGuiKey_Escape, false)) {
		igCloseCurrentPopup();
		UI.modal = MODAL_NONE;
		file_stat(UI.path, &UI.mtime, &UI.size);
	}
	igSetItemTooltip("Saving writes the window's room over the file.");
}

static void modal_new(void)
{
	igTextColored(colv(C_DIM), "In %s's rooms folder.", UI.mod >= 0 ? MODS[UI.mod].name : "?");
	igSetNextItemWidth(S(260));
	if (igIsWindowAppearing())
		igSetKeyboardFocusHere(0);
	igInputTextWithHint("##name", "Its name: crypt", UI.new_name, sizeof UI.new_name, 0, NULL, NULL);
	igSetNextItemWidth(S(260));
	if (igBeginCombo("Skin", skin_title(UI.new_skin), 0)) {
		for (int i = 0; i < skin_count(); i++)
			if (igSelectable_Bool(skin_title(i), i == UI.new_skin, 0, v2(0, 0)))
				UI.new_skin = i;
		igEndCombo();
	}
	igTextColored(colv(C_DIM), "Start from");
	for (int k = 0; k < START_COUNT; k++) {
		if (k)
			igSameLine(0, -1);
		if (igRadioButton_Bool(starter_titles[k], UI.new_starter == k))
			UI.new_starter = k;
	}
	if (UI.new_why[0])
		igTextColored(colv(C_BAD), "%s", UI.new_why);
	igSpacing();
	if (igButton("Make it", v2(S(120), 0)) || igIsKeyPressed_Bool(ImGuiKey_Enter, false)) {
		if (create_room(UI.new_name, UI.new_skin, UI.new_starter, UI.new_why, sizeof UI.new_why)) {
			igCloseCurrentPopup();
			UI.modal = MODAL_NONE;
		}
	}
	igSameLine(0, -1);
	if (igButton("Cancel", v2(S(120), 0)) || igIsKeyPressed_Bool(ImGuiKey_Escape, false)) {
		igCloseCurrentPopup();
		UI.modal = MODAL_NONE;
	}
}

static void modals(void)
{
	static const char *const titles[] = { "", "Unsaved changes", "A new room", "Changed on disk", "About" };
	if (UI.modal == MODAL_NONE)
		return;
	const char *title = titles[UI.modal];
	if (!igIsPopupOpen_Str(title, 0))
		igOpenPopup_Str(title, 0);
	ImGuiIO *io = igGetIO_Nil();
	igSetNextWindowPos(v2(io->DisplaySize.x / 2, io->DisplaySize.y / 2), ImGuiCond_Appearing, v2(0.5f, 0.5f));
	if (igBeginPopupModal(title, NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
		switch (UI.modal) {
		case MODAL_UNSAVED: modal_unsaved(); break;
		case MODAL_CHANGED: modal_changed(); break;
		case MODAL_NEW: modal_new(); break;
		case MODAL_ABOUT:
			igText(APP_NAME " " EDITOR_VERSION "%s%s", EDITOR_BUILD_NOTE[0] ? ", " : "", EDITOR_BUILD_NOTE);
			if (igButton("Close", v2(S(100), 0))) {
				igCloseCurrentPopup();
				UI.modal = MODAL_NONE;
			}
			break;
		}
		igEndPopup();
	}
}

/* ---- the keys ---- */

static void keys(void)
{
	ImGuiIO *io = igGetIO_Nil();
	if (UI.modal != MODAL_NONE || io->WantTextInput)
		return;
	if (igIsKeyChordPressed_Nil(ImGuiMod_Ctrl | ImGuiKey_S) && doc_dirty())
		doc_save();
	if (igIsKeyChordPressed_Nil(ImGuiMod_Ctrl | ImGuiKey_Z))
		doc_undo();
	if (igIsKeyChordPressed_Nil(ImGuiMod_Ctrl | ImGuiKey_Y) || igIsKeyChordPressed_Nil(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z))
		doc_redo();
	if (igIsKeyChordPressed_Nil(ImGuiMod_Ctrl | ImGuiKey_N) && UI.mod >= 0)
		guarded(AFTER_NEW);
	if (io->KeyCtrl || io->KeyAlt)
		return;
	if (UI.tool == TOOL_PROP && UI.prop_sel >= 0 && UI.text && !UI.edit_before) {
		if (igIsKeyPressed_Bool(ImGuiKey_Delete, false))
			prop_take_away();
		else if (igIsKeyPressed_Bool(ImGuiKey_Escape, false))
			UI.prop_sel = -1;
	}
	if (UI.tool == TOOL_WALL && UI.wall_x >= 0 && UI.text && !UI.edit_before) {
		if (igIsKeyPressed_Bool(ImGuiKey_Delete, false))
			walls_put_back(UI.wall_x, UI.wall_z);
		else if (igIsKeyPressed_Bool(ImGuiKey_Escape, false))
			UI.wall_x = UI.wall_z = -1;
	}
	if (igIsKeyPressed_Bool(ImGuiKey_F5, false)) {
		if (io->KeyShift) {
			if (game_can_stop())
				game_stop();
		} else {
			game_go(-1, -1, 0);
		}
	}
	if (igIsKeyPressed_Bool(ImGuiKey_F6, false) && !io->KeyShift)
		game_go_here();
	if (igIsKeyPressed_Bool(ImGuiKey_B, false))
		UI.shape = SHAPE_CELL;
	if (igIsKeyPressed_Bool(ImGuiKey_L, false))
		UI.shape = SHAPE_LINE;
	if (igIsKeyPressed_Bool(ImGuiKey_R, false))
		UI.shape = SHAPE_BOX;
	if (igIsKeyPressed_Bool(ImGuiKey_F, false))
		UI.shape = SHAPE_FILL;
	if (igIsKeyPressed_Bool(ImGuiKey_Home, false))
		UI.fit = true;
	if (igIsKeyPressed_Bool(ImGuiKey_F2, false)) {
		UI.view = (UI.view + 1) % VIEW_COUNT;
		if (!UI.shot)
			settings_set("view", view_keys[UI.view]);
	}
}

/* ---- the frame ---- */

void ui_init(const char *game_dir, const char *mod_dir, const char *mod, const char *file)
{
	memset(&UI.doc, 0, sizeof UI.doc);
	snprintf(UI.game_dir, sizeof UI.game_dir, "%s", game_dir);
	UI.mod = -1;
	UI.tool = TOOL_PAINT;
	UI.shape = SHAPE_CELL;
	UI.brush = '.';
	UI.level = '1';
	UI.facing = 'N';
	UI.exit_side = SIDE_N;
	UI.prop_sel = -1;
	UI.prop_face = 'N';
	UI.wall_x = UI.wall_z = -1;
	UI.zoom = 14;
	UI.fit = true;
	UI.hover_x = UI.hover_z = UI.sel_x = UI.sel_z = -1;
	UI.look_x = UI.look_z = -1;
	UI.view = VIEW_BOTH;
	UI.shadow = -1;
	if (!UI.shot)
		view3d_load_settings();
	UI.problem = -1;
	UI.new_skin = 0;
	UI.new_starter = START_HALL;
	if (UI.shot)
		game_enable(false);
	mods_scan(game_dir, mod_dir);
	int m = mod ? mod_find(mod) : mod_dir ? mod_find(mod_dir) : -1;
	if (m < 0 && !mod && !mod_dir && !UI.shot)
		m = mod_find(settings_get("mod"));
	if (m < 0 && NMODS == 1)
		m = 0;
	if (m >= 0) {
		UI.mod = m;
		rooms_scan(&MODS[m]);
		const char *f = file ? file : (!UI.shot && m == mod_find(settings_get("mod"))) ? settings_get("file") : NULL;
		if (f && room_find(f) >= 0)
			doc_open(m, f);
		else if (file)
			ui_status("%s is not a layout of %s.", file, MODS[m].name);
	} else if (mod) {
		ui_status("No mod %s in this game's mods folder.", mod);
	}
}

void ui_frame(void)
{
	ImGuiIO *io = igGetIO_Nil();
	ui_poll_disk();
	game_frame(UI.mod >= 0 ? MODS[UI.mod].id : NULL, UI.mod >= 0 ? MODS[UI.mod].dir : NULL, UI.rel);
	keys();
	igSetNextWindowPos(v2(0, 0), 0, v2(0, 0));
	igSetNextWindowSize(io->DisplaySize, 0);
	igBegin("##main", NULL, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings
	        | ImGuiWindowFlags_NoBringToFrontOnFocus);
	top_bar();
	V2 avail = igGetContentRegionAvail();
	float left = S(250), right = S(300), bottom = S(170), gap = S(8);
	igBeginChild_Str("left", v2(left, avail.y), 0, 0);
	left_panel();
	igEndChild();
	igSameLine(0, gap);
	igBeginGroup();
	float mid = avail.x - left - right - 2 * gap, top = avail.y - bottom - gap;
	int view = UI.text ? UI.view : VIEW_GRID;
	float gw = view == VIEW_BOTH ? floorf((mid - gap) / 2) : mid;
	const int flags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
	if (view != VIEW_3D) {
		igBeginChild_Str("grid", v2(gw, top), ImGuiChildFlags_Borders, flags);
		if (UI.text)
			grid_draw();
		else {
			UI.hover_x = UI.hover_z = -1;
			igTextColored(colv(C_DIM), UI.mod < 0 ? "Pick a mod on the left, or open a mod's folder."
			                                      : "Open a room on the left, or make a new one.");
		}
		igEndChild();
	} else {
		UI.hover_x = UI.hover_z = -1;
	}
	if (view != VIEW_GRID) {
		if (view == VIEW_BOTH)
			igSameLine(0, gap);
		igBeginChild_Str("view3d", v2(view == VIEW_BOTH ? mid - gw - gap : mid, top), ImGuiChildFlags_Borders, flags);
		view3d_panel();
		igEndChild();
	} else {
		UI.look_x = UI.look_z = -1;
	}
	igBeginChild_Str("problems_box", v2(mid, bottom), ImGuiChildFlags_Borders, 0);
	problems_panel();
	igEndChild();
	igEndGroup();
	igSameLine(0, gap);
	igBeginChild_Str("right", v2(right, avail.y), 0, 0);
	if (UI.text)
		tools_panel();
	igEndChild();
	modals();
	igEnd();
}

/* ---- the --do actions ---- */

static bool two_cells(const char *s, int *x0, int *z0, int *x1, int *z1)
{
	int n = sscanf(s, "%d,%d:%d,%d", x0, z0, x1, z1);
	if (n == 2) {
		*x1 = *x0;
		*z1 = *z0;
	}
	return n == 2 || n == 4;
}

static const char *const game_state_names[] = { "looking", "off", "silent", "old", "notloaded", "otherdir", "ready" };
static const char *const play_state_names[] = { "idle", "starting", "playing", "stopping" };

/* --do gamewait=STATE: whether the game is there yet. */
static bool game_is(const char *what)
{
	int st = game_state();
	int ps = game_play_state(NULL, NULL, NULL);
	if (!strncmp(what, "version=", 8))
		return !strcmp(game_version(), what + 8);
	if (!strcmp(what, "refused"))
		return game_refused()[0] != 0;
	for (int i = 0; i < (int)(sizeof play_state_names / sizeof play_state_names[0]); i++)
		if (!strcmp(what, play_state_names[i]))
			return st == GAME_READY && !game_paused() && game_play_known() && ps == i;
	for (int i = 0; i < (int)(sizeof game_state_names / sizeof game_state_names[0]); i++)
		if (!strcmp(what, game_state_names[i]))
			return st == i;
	return false;
}

/* The game's --do actions (game, pipe=, gameplay[=X,Z[,F]], gamestop, gamewait=, printgame): whether key
 * is one; *ok whether it did something. */
static bool game_do(const char *key, const char *val, bool *ok)
{
	*ok = true;
	if (!strcmp(key, "game")) {   /* the game asked for: a shot does not ask it otherwise */
		game_enable(true);
	} else if (!strcmp(key, "pipe")) {   /* pipe=NAME: another pipe than rqmod's */
		pipe_set_name(val);
		game_enable(true);
	} else if (!strcmp(key, "gameplay")) {   /* Play; =X,Z[,F]: from that cell (F6) */
		/* While the editor looks for the game (10 s at most), the action waits. */
		static Uint32 looking_until;
		static bool looking;
		game_enable(true);
		if (game_state() == GAME_LOOKING) {
			if (!looking) {
				looking = true;
				looking_until = SDL_GetTicks() + 10000;
			}
			if (SDL_GetTicks() < looking_until) {
				UI.do_again = true;
				return true;
			}
		}
		looking = false;
		int x = -1, z = -1;
		char f = 0;
		if (val[0]) {
			char fc[2] = "";
			int n = sscanf(val, "%d,%d,%1[NESW]", &x, &z, fc);
			if (n < 2 || x < 0 || x >= GRID || z < 0 || z >= GRID)
				return *ok = false, true;
			f = fc[0];
		}
		char why[1200];
		if (game_blocked(why, sizeof why)[0]) {
			printf("gameplay: %s\n", why);
			fflush(stdout);
			return *ok = false, true;
		}
		*ok = game_go(x, z, f);
	} else if (!strcmp(key, "gamestop")) {
		if (!game_can_stop())
			return *ok = false, true;
		game_stop();
	} else if (!strcmp(key, "gamewait")) {   /* gamewait=STATE[:SECS]: the next actions wait for it */
		static char waiting_for[300];
		static Uint32 until;
		game_enable(true);
		char what[300];
		snprintf(what, sizeof what, "%s", val);
		double secs = 15;
		char *colon = strrchr(what, ':');
		if (colon && colon[1] && strspn(colon + 1, "0123456789.") == strlen(colon + 1)) {
			secs = atof(colon + 1);
			*colon = 0;
		}
		if (strcmp(waiting_for, val)) {
			snprintf(waiting_for, sizeof waiting_for, "%s", val);
			until = SDL_GetTicks() + (Uint32)(secs * 1000);
		}
		if (game_is(what)) {
			waiting_for[0] = 0;
			return true;
		}
		if ((int)(SDL_GetTicks() - until) > 0) {
			waiting_for[0] = 0;
			printf("gamewait %s: not in %g s (the game: %s, its play: %s)\n", what, secs,
			       game_state_names[game_state()], play_state_names[game_play_state(NULL, NULL, NULL)]);
			fflush(stdout);
			return *ok = false, true;
		}
		UI.do_again = true;
	} else if (!strcmp(key, "printgame")) {   /* the game as the editor sees it, on stdout */
		char pill[300], tip[900], why[1200];
		int c;
		game_pill(pill, sizeof pill, &c, tip, sizeof tip);
		game_blocked(why, sizeof why);
		const char *pm, *pf;
		int q;
		int ps = game_play_state(&pm, &pf, &q);
		printf("game %s version=%s play=%s mod=%s file=%s quest=%d paused=%d\npill %s\nplaybutton %s\nrefused %s\n",
		       game_state_names[game_state()], game_version()[0] ? game_version() : "-", play_state_names[ps],
		       pm ? pm : "-", pf ? pf : "-", q, game_paused() ? 1 : 0, pill, why[0] ? why : "ok",
		       game_refused()[0] ? game_refused() : "-");
		fflush(stdout);
	} else {
		return false;
	}
	return true;
}

bool ui_do(const char *a)
{
	const char *eq = strchr(a, '=');
	char key[32] = "";
	const char *val = eq ? eq + 1 : "";
	snprintf(key, sizeof key, "%.*s", eq ? (int)(eq - a) : (int)strlen(a), a);
	int skin = skin_find(UI.doc.skin);
	bool ok;
	if (view3d_do(key, val, &ok))
		return ok;
	if (game_do(key, val, &ok))
		return ok;
	if (!strcmp(key, "shadow")) {
		if (!strcmp(val, "none"))
			return UI.shadow = -1, true;
		int i = stock_find(val);
		return i >= 0 ? (UI.shadow = i, true) : false;
	}
	if (!strcmp(key, "printshadow")) {
		/* the shadow's floor cells, a row a line from the north (z 49) as a layout's rows run */
		const unsigned char *cells;
		int n = stock_cells(skin, UI.shadow, &cells);
		printf("shadow %s in %s: %d floor cells\n", UI.shadow >= 0 ? stock_name(UI.shadow) : "none",
		       skin >= 0 ? skin_name(skin) : "?", n);
		for (int z = GRID - 1; cells && z >= 0; z--) {
			char row[GRID + 1];
			for (int x = 0; x < GRID; x++)
				row[x] = cells[x + GRID * z] ? '.' : '#';
			row[GRID] = 0;
			printf("%2d %s\n", z, row);
		}
		fflush(stdout);
		return n >= 0;
	}
	if (!strcmp(key, "tool")) {
		static const char *const t[TOOL_COUNT] = { "paint", "height", "start", "exit", "spot", "wide", "prop", "wall" };
		for (int i = 0; i < TOOL_COUNT; i++)
			if (!strcmp(val, t[i]))
				return UI.tool = i, true;
		return false;
	}
	if (!strcmp(key, "shape")) {
		static const char *const s[SHAPE_COUNT] = { "cell", "line", "box", "fill" };
		for (int i = 0; i < SHAPE_COUNT; i++)
			if (!strcmp(val, s[i]))
				return UI.shape = i, true;
		return false;
	}
	if (!strcmp(key, "brush")) {
		if (!strcmp(val, "solid"))
			return UI.brush = '#', UI.brush_tile = -1, true;
		for (int k = 0; k < skin_floors(skin); k++)
			if (!strcmp(val, skin_floor_name(skin, k)) || (k == 0 && !strcmp(val, "floor"))) {
				char c = layout_tile_char(&UI.doc, skin, k, false);
				if (!c)
					return false;
				UI.brush = c;
				UI.brush_tile = k;
				return true;
			}
		return false;
	}
	if (!strcmp(key, "newpatch")) {
		char c = UI.brush_tile >= 0 ? layout_tile_char(&UI.doc, skin, UI.brush_tile, true) : 0;
		return c ? (UI.brush = c, true) : false;
	}
	if (!strcmp(key, "level") && strlen(val) == 1 && ((val[0] >= '0' && val[0] <= '9') || strchr("^>v<", val[0])))
		return UI.level = val[0], true;
	if (!strcmp(key, "facing") && strlen(val) == 1 && strchr("NESW", val[0]))
		return UI.facing = val[0], true;
	if (!strcmp(key, "side") && strlen(val) == 1) {
		for (int s = 0; s < 4; s++)
			if (val[0] == SIDE_CHARS[s])
				return UI.exit_side = s, true;
		return false;
	}
	if (!strcmp(key, "paint") || !strcmp(key, "erase")) {
		int x0, z0, x1, z1;
		if (!UI.text || !two_cells(val, &x0, &z0, &x1, &z1))
			return false;
		grid_apply(UI.tool, UI.shape, x0, z0, x1, z1, !strcmp(key, "erase"));
		return true;
	}
	/* the props: the brush, a prop placed, picked or dragged at a point in metres, the prop picked
	 * changed, taken away, the skin's scatter */
	if (!strcmp(key, "prop")) {
		int k = skin_prop_find(skin, val);
		return k >= 0 ? (UI.prop_brush = k, true) : false;
	}
	if (!strcmp(key, "brushface"))
		return strlen(val) == 1 && strchr("NESW", val[0]) ? (UI.prop_face = val[0], true) : false;
	if (!strcmp(key, "select")) {
		struct prop p;
		if (!strcmp(val, "none"))
			return UI.prop_sel = -1, true;
		int i = atoi(val) - 1;
		return prop_get(&UI.doc, i, &p) ? (UI.prop_sel = i, true) : false;
	}
	if (!strcmp(key, "place") || !strcmp(key, "pick") || !strcmp(key, "dragto")) {
		double e, n;
		if (!UI.text || sscanf(val, "%lf,%lf", &e, &n) != 2)
			return false;
		if (!strcmp(key, "dragto"))
			return UI.prop_sel >= 0 && grid_prop_move(UI.prop_sel, e, n);
		int i = !strcmp(key, "place") ? grid_prop_place(e, n) : grid_prop_at(e, n);
		UI.prop_sel = i;
		return i >= 0;
	}
	if (!strcmp(key, "propface") || !strcmp(key, "propshift") || !strcmp(key, "propoffset") || !strcmp(key, "propsize")
	    || !strcmp(key, "propturn") || !strcmp(key, "propmove")) {
		struct prop p;
		double a, b;
		int x, z, c;
		if (!UI.text || UI.prop_sel < 0 || !prop_get(&UI.doc, UI.prop_sel, &p))
			return false;
		if (!strcmp(key, "propface")) {
			if (!p.face || strlen(val) != 1 || !strchr("NESW", val[0]))
				return false;
			p.face = val[0];
		} else if (!strcmp(key, "propshift")) {
			if (!p.face || sscanf(val, "%lf", &a) != 1)
				return false;
			p.shift = a;
			p.has_shift = a != 0;
		} else if (!strcmp(key, "propoffset")) {
			if (p.face || sscanf(val, "%lf,%lf", &a, &b) != 2)
				return false;
			p.east = a;
			p.north = b;
			p.has_offset = a != 0 || b != 0;
		} else if (!strcmp(key, "propsize")) {
			if (p.face || (c = sscanf(val, "%lf,%lf", &a, &b)) < 1)
				return false;
			p.across = a;
			p.up = c == 2 ? b : a;
			p.nsize = c == 2 ? 2 : a == 1 ? 0 : 1;
		} else if (!strcmp(key, "propturn")) {
			if (p.face)
				return false;
			if (!strcmp(val, "place"))
				p.has_turn = false, p.turn = 0;
			else if (sscanf(val, "%lf", &a) == 1)
				p.has_turn = true, p.turn = a;
			else
				return false;
		} else {
			if (sscanf(val, "%d,%d", &x, &z) != 2 || x < 0 || x >= GRID || z < 0 || z >= GRID)
				return false;
			p.x = x;
			p.z = z;
		}
		prop_change(&p);
		return true;
	}
	if (!strcmp(key, "delete")) {
		struct prop p;
		if (!UI.text || !prop_get(&UI.doc, UI.prop_sel, &p))
			return false;
		prop_take_away();
		return true;
	}
	if (!strcmp(key, "scatter")) {
		if (!UI.text || (strcmp(val, "on") && strcmp(val, "off")))
			return false;
		doc_edit_begin();
		cJSON_Delete(UI.doc.scatter);
		UI.doc.scatter = !strcmp(val, "on") ? NULL : cJSON_CreateFalse();
		doc_edit_end();
		return true;
	}
	if (!strcmp(key, "printskins")) {
		/* the Skin list: RQ MOD's skins, then the mod's skin files, each with its floor tiles and props */
		int own = 0;
		for (int i = 0; i < skin_count(); i++)
			own += skin_own(i);
		printf("%d skins, %d of the mod's\n", skin_count(), own);
		for (int i = 0; i < skin_count(); i++) {
			const char *why = skin_refused(i);
			if (why) {
				printf("  %s: refused: %s\n", skin_name(i), why);
				continue;
			}
			printf("  %s: %s, %d floor tile%s (", skin_name(i), skin_title(i), skin_floors(i),
			       skin_floors(i) == 1 ? "" : "s");
			for (int k = 0; k < skin_floors(i); k++)
				printf("%s%s %s", k ? ", " : "", skin_floor_name(i, k), skin_floor_pattern(i, k));
			printf("), %d prop%s", skin_props(i), skin_props(i) == 1 ? "" : "s");
			if (skin_own(i))
				printf(", the mod's, read in %.2f ms", skin_read_ms(i));
			printf("\n");
		}
		fflush(stdout);
		return true;
	}
	if (!strcmp(key, "printkinds")) {
		/* the skin's props as RQ MOD's builder gives them */
		printf("skin %s: %d prop%s\n", skin >= 0 ? skin_name(skin) : "?", skin_props(skin), skin_props(skin) == 1 ? "" : "s");
		struct prop_kind k;
		for (int i = 0; skin_prop(skin, i, &k); i++)
			printf("  %s: %s, %.2f m%s%s%s\n", k.name,
			       !k.free ? (k.mesh ? "against a wall, a mesh" : k.faces == 2 ? "against a wall, two faces" : "against a wall, a tile")
			               : k.top ? "on the top" : "standing", k.width, k.light ? ", lights" : "",
			       k.scattered ? ", scattered" : "", i == UI.prop_brush ? " (the brush)" : "");
		fflush(stdout);
		return skin_props(skin) > 0;
	}
	if (!strcmp(key, "printprops")) {
		/* each prop as the editor reads it, with its place on the grid in metres */
		Uint64 t0 = SDL_GetPerformanceCounter();
		for (int i = 0; i < 20; i++)
			grid_prop_at(100, 100);
		double hit = (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency() / 20;
		printf("props: %d, scatter %s, picked %d; drawn on the grid in %.3f ms, the prop under the mouse found in %.3f ms, "
		       "checked in %.1f ms\n", props_count(&UI.doc), cJSON_IsFalse(UI.doc.scatter) ? "off" : "on", UI.prop_sel + 1,
		       grid_props_ms(), hit, UI.check.ms);
		int i = 0;
		for (const cJSON *o = PROPS_FIRST(&UI.doc); o; o = o->next, i++) {
			struct prop p;
			struct prop_kind k;
			bool ok = prop_read(o, i, &p);
			int ki = skin_prop_find(skin, p.kind);
			bool known = ki >= 0 && skin_prop(skin, ki, &k);
			double e0, n0, e1, n1;
			prop_place(&p, known ? &k : NULL, &e0, &n0, &e1, &n1);
			printf("  %d %s at %d,%d", i + 1, p.kind[0] ? p.kind : "?", p.x, p.z);
			if (p.face)
				printf(" face %c", p.face);
			if (p.has_shift)
				printf(" shift %g", p.shift);
			if (p.has_offset)
				printf(" offset %g,%g", p.east, p.north);
			if (p.nsize)
				printf(" size %g,%g", p.across, p.up);
			if (p.has_turn)
				printf(" turn %g", p.turn);
			if (p.face)
				printf(" from %.2f,%.2f to %.2f,%.2f", e0, n0, e1, n1);
			else
				printf(" stands at %.2f,%.2f", e0, n0);
			printf("%s%s\n", ok ? "" : " (not read)", known ? "" : " (not the skin's)");
		}
		fflush(stdout);
		return true;
	}
	/* the rough walls: the variation, the draw, a corner's point taken at a point in metres and dragged,
	 * its numbers set as the panel sets them, a corner put back, the corners printed */
	if (!strcmp(key, "rough")) {
		double v;
		if (!UI.text || sscanf(val, "%lf", &v) != 1 || v < 0 || v > 2)
			return false;
		doc_edit_begin();
		walls_set_rough(&UI.doc, v);
		doc_edit_end();
		return true;
	}
	if (!strcmp(key, "seed") || !strcmp(key, "anotherdraw")) {
		int v = walls_seed(&UI.doc) % 999999 + 1;
		if (!UI.text || (!strcmp(key, "seed") && (sscanf(val, "%d", &v) != 1 || v < 0 || v > 999999)))
			return false;
		walls_seed_to(v);
		return true;
	}
	if (!strcmp(key, "corner")) {
		int x, z;
		if (!strcmp(val, "none"))
			return UI.wall_x = UI.wall_z = -1, true;
		if (sscanf(val, "%d,%d", &x, &z) != 2 || !walls_corner_at(&UI.doc, x, z))
			return false;
		UI.wall_x = x;
		UI.wall_z = z;
		return true;
	}
	if (!strcmp(key, "wallpoint")) {
		for (int t = 0; t < 3; t++)
			if (!strcmp(val, WALL_POINTS[t]))
				return do_wall_t = t, true;
		return false;
	}
	if (!strcmp(key, "grab")) {
		double e, n;
		int x, z, t;
		if (!UI.text || sscanf(val, "%lf,%lf", &e, &n) != 2 || !grid_wall_at(e, n, &x, &z, &t))
			return false;
		UI.wall_x = x;
		UI.wall_z = z;
		do_wall_t = t;
		return true;
	}
	if (!strcmp(key, "wallto")) {
		double e, n;
		if (!UI.text || UI.wall_x < 0 || sscanf(val, "%lf,%lf", &e, &n) != 2)
			return false;
		doc_edit_begin();
		bool moved = walls_move(&UI.doc, UI.wall_x, UI.wall_z, do_wall_t, e, n);
		doc_edit_end();
		return moved;
	}
	if (!strcmp(key, "wallinto") || !strcmp(key, "wallalong")) {
		double v[3];
		const struct rq_layout_corner *c = UI.text && UI.wall_x >= 0 ? walls_corner_at(&UI.doc, UI.wall_x, UI.wall_z) : NULL;
		if (!c || sscanf(val, "%lf,%lf,%lf", &v[0], &v[1], &v[2]) != 3)
			return false;
		struct corner_numbers cn = { .moved = 0 };
		for (int t = 0; t < 3; t++) {
			cn.into[t] = c->into[t];
			cn.along[t] = c->along[t];
		}
		double *to = !strcmp(key, "wallinto") ? cn.into : cn.along;
		for (int t = 0; t < 3; t++) {
			if (v[t] != to[t])
				cn.moved = t;
			to[t] = v[t];
		}
		doc_edit_begin();
		apply_corner(&cn);
		return doc_edit_end();
	}
	if (!strcmp(key, "wallback")) {
		if (!UI.text || UI.wall_x < 0 || walls_find(&UI.doc, UI.wall_x, UI.wall_z) < 0)
			return false;
		walls_put_back(UI.wall_x, UI.wall_z);
		return true;
	}
	if (!strcmp(key, "wallsback")) {
		if (!UI.text || !UI.doc.corners)
			return false;
		doc_edit_begin();
		walls_remove_all(&UI.doc);
		doc_edit_end();
		return true;
	}
	if (!strcmp(key, "printwalls")) {
		/* the corners as the tool shows them, with what they cost; "given": the layout's own alone */
		bool only = !strcmp(val, "given");
		int n;
		bool stale;
		const struct rq_layout_corner *c = walls_shown(&UI.doc, &n, &stale);
		Uint64 t0 = SDL_GetPerformanceCounter();
		int x, z, t;
		for (int i = 0; i < 20; i++)
			grid_wall_at(100, 100, &x, &z, &t);
		double hit = (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency() / 20;
		printf("walls: rough %g, seed %d, %d of %d corners placed by hand%s, chosen %d,%d (%s); found by the builder in "
		       "%.3f ms at the check, the handles drawn in %.3f ms, the handle under the mouse found in %.4f ms\n",
		       walls_rough(&UI.doc), walls_seed(&UI.doc), walls_count(&UI.doc), n, stale ? " (not built: as last drawn)" : "",
		       UI.wall_x, UI.wall_z, WALL_POINTS[do_wall_t], UI.check.corners_ms, grid_walls_ms(), hit);
		for (int i = 0; c && i < n; i++) {
			const struct rq_layout_corner *k = &c[i];
			if (only && !k->given && !(k->x == UI.wall_x && k->z == UI.wall_z))
				continue;
			printf("  %d,%d %c%s%s%s into %.2f,%.2f,%.2f along %.2f,%.2f,%.2f at %.2f,%.2f %.2f,%.2f %.2f,%.2f "
			       "reach %.1f,%.1f foot %.1f\n", k->x, k->z, k->kind, k->drop ? " drop" : "", k->deep ? " deep" : "",
			       k->given ? " given" : "", k->into[0], k->into[1], k->into[2], k->along[0], k->along[1], k->along[2],
			       k->e[0], k->n[0], k->e[1], k->n[1], k->e[2], k->n[2], k->reach_e, k->reach_n, k->foot_min);
		}
		fflush(stdout);
		return c != NULL;
	}
	if (!strcmp(key, "skin"))
		return skin_find(val) >= 0 && UI.text ? (doc_set_skin(val), true) : false;
	if (!strcmp(key, "undo"))
		return doc_undo(), true;
	if (!strcmp(key, "redo"))
		return doc_redo(), true;
	if (!strcmp(key, "save"))
		return doc_save();
	if (!strcmp(key, "export"))   /* export=FILE.glb: the room for Blender, a line on stdout */
		return val[0] && doc_export(val, true);
	if (!strcmp(key, "open"))
		return UI.mod >= 0 && doc_open(UI.mod, val);
	if (!strcmp(key, "new")) {
		char name[128] = "", sk[64] = "castle", st[32] = "hall";
		sscanf(val, "%127[^:]:%63[^:]:%31s", name, sk, st);
		int s = skin_find(sk), k = -1;
		for (int i = 0; i < START_COUNT; i++)
			if (!strcmp(st, starter_names[i]))
				k = i;
		char why[256];
		return s >= 0 && k >= 0 && create_room(name, s, k, why, sizeof why);
	}
	if (!strcmp(key, "problem")) {
		int n = atoi(val) - 1;
		if (n < 0 || n >= UI.check.nrows)
			return false;
		UI.problem = n;
		if (UI.check.rows[n].x >= 0) {
			UI.sel_x = UI.check.rows[n].x;
			UI.sel_z = UI.check.rows[n].z;
			UI.sel_frame = UI.frame;
			if (UI.zoom < 20)
				UI.zoom = 20;
			grid_center(UI.sel_x, UI.sel_z);
		}
		return true;
	}
	if (!strcmp(key, "zoom")) {
		float z = (float)atof(val);
		if (z < 4 || z > 64)
			return false;
		UI.zoom = z;
		UI.fit = false;
		return true;
	}
	if (!strcmp(key, "center")) {
		int x, z;
		if (sscanf(val, "%d,%d", &x, &z) != 2)
			return false;
		grid_center(x, z);
		return true;
	}
	if (!strcmp(key, "hover")) {
		int x, z;
		if (sscanf(val, "%d,%d", &x, &z) != 2)
			return false;
		UI.hover_x = x;
		UI.hover_z = z;
		return true;
	}
	if (!strcmp(key, "modal")) {
		if (!strcmp(val, "unsaved"))
			return UI.after_modal = AFTER_NONE, UI.modal = MODAL_UNSAVED, true;
		if (!strcmp(val, "new"))
			return open_new_dialog(), true;
		if (!strcmp(val, "changed"))
			return UI.modal = MODAL_CHANGED, true;
		if (!strcmp(val, "about"))
			return UI.modal = MODAL_ABOUT, true;
		return false;
	}
	if (!strcmp(key, "newname"))
		return snprintf(UI.new_name, sizeof UI.new_name, "%s", val), true;
	if (!strcmp(key, "print")) {
		fputs(UI.text ? UI.text : "(no room)\n", stdout);
		fflush(stdout);
		return true;
	}
	if (!strcmp(key, "printproblems")) {
		printf("%s: %d errors, %d notes\n", UI.check.taken ? "taken" : "refused", UI.check.nerrors, UI.check.nnotes);
		for (int i = 0; i < UI.check.nrows; i++)
			printf("  %s (%d,%d): %s\n", UI.check.rows[i].error ? "error" : "note", UI.check.rows[i].x,
			       UI.check.rows[i].z, UI.check.rows[i].text);
		fflush(stdout);
		return true;
	}
	if (!strcmp(key, "printlua")) {
		char *l = lua_line();
		printf("%s\n", l);
		free(l);
		fflush(stdout);
		return true;
	}
	return false;
}
