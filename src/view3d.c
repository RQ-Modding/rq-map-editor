/* The 3D view: the room the last check built, drawn as the game draws it, beside the grid or in its
 * place. Rance Browser's room view (rb3d.h) draws it: the room loaded as RQ MOD's engine loads a mod's
 * room (rb3d_view_room_load), its cells and markers over it and Rance's figure on its start
 * (rb3d_view_room_show), from above, slanted, or by the game's camera on a quest's map. The room's
 * pictures come from the builder's calls that keep the game's pictures (check_game), so each is
 * decoded once and a stroke's new room loads with copies of them.
 *
 * The view draws only when something changed (a new room, the camera, its size, a choice), or each
 * frame while Rance moves: a still window still draws nothing. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "system4.h"

#include "rb3d.h"
#include "rq_glb.h"
#include "rq_layout.h"
#include "editor.h"

_Static_assert(GRID == RB3D_ROOM_CELLS, "the editor's grid is the game's");

enum cam { CAM_ABOVE, CAM_SLANT, CAM_MAP, CAM_COUNT, CAM_FREE = -1 };
static const char *const cam_keys[CAM_COUNT] = { "above", "slanted", "map" };
static const char *const cam_titles[CAM_COUNT] = { "From above", "Slanted", "Map camera" };
static const char *const cam_tips[CAM_COUNT] = {
	"Straight down, north up, as the grid shows it.",
	"From the south-west, a little above.",
	"The game's camera on a quest's map, on the party at the start (35 m from it, 52 degrees down).",
};

static struct {
	bool set;
	struct rb3d_view *v;
	bool no_view;
	char why[512];           /* why there is no view */
	int vw, vh;
	struct rb3d_layout_result shown;   /* the room in the view (its glb the view's model) */
	struct rb3d_layout_result next;    /* the newest check's, loaded at the next frame */
	bool has_next;
	bool loaded;             /* shown's room is in the view */
	bool stale;              /* the newest check built no room: shown is an older one */
	char stale_why[512];
	char err[512];           /* the last load's or draw's failure */
	char figure_err[512];
	struct rb3d_list list;
	bool list_read, list_ok;
	double list_ms;
	struct rb3d_draw d;
	int cam;                 /* enum cam, CAM_FREE once the mouse turned it */
	bool cells, marks, walk, rance, moving;
	bool dirty;              /* the next frame draws the view again */
	bool drew;               /* a frame drawn: the texture holds it */
	uint64_t clock;          /* the view's clock, ms: it runs while Rance moves */
	uint64_t tick;
	double new_ms, load_ms, show_ms, draw_ms;
	double mem_before, mem_drawn;   /* MB: before the view was made, after its first room drawn */
	unsigned loads, draws;
	unsigned panel_frame;    /* the frame the panel was last drawn in */
} V;

static double ms_since(Uint64 t0)
{
	return (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency();
}

static void set_camera(int cam)
{
	struct rb3d_draw d;
	rb3d_draw_default(&d, RB3D_MAP);
	V.cam = cam;
	V.d.yaw = cam == CAM_ABOVE ? 0 : d.yaw;
	V.d.pitch = cam == CAM_ABOVE ? -90 : d.pitch;
	V.d.zoom = d.zoom;
	V.d.pan_x = V.d.pan_y = 0;
	V.d.fov = d.fov;
	V.dirty = true;
}

static void init(void)
{
	if (V.set)
		return;
	V.set = true;
	rb3d_draw_default(&V.d, RB3D_MAP);
	V.marks = true;
	V.rance = true;
	set_camera(CAM_SLANT);
}

static bool on(const char *s, bool dflt)
{
	return !s ? dflt : !strcmp(s, "1") || !strcmp(s, "on") || !strcmp(s, "true");
}

void view3d_load_settings(void)
{
	init();
	const char *v = settings_get("view");
	for (int i = 0; v && i < VIEW_COUNT; i++)
		if (!strcmp(v, view_keys[i]))
			UI.view = i;
	const char *c = settings_get("camera");
	for (int i = 0; c && i < CAM_COUNT; i++)
		if (!strcmp(c, cam_keys[i]))
			set_camera(i);
	V.cells = on(settings_get("view_cells"), V.cells);
	V.marks = on(settings_get("view_marks"), V.marks);
	V.walk = on(settings_get("view_walk"), V.walk);
	V.rance = on(settings_get("view_rance"), V.rance);
	V.moving = on(settings_get("view_moving"), V.moving);
}

static void save_choice(const char *key, bool v)
{
	if (!UI.shot)
		settings_set(key, v ? "1" : "0");
}

/* ---- the room ---- */

void view3d_take(struct rb3d_layout_result *r)
{
	init();
	if (V.has_next)
		rb3d_layout_result_free(&V.next);
	V.has_next = false;
	if (!r)
		return;
	V.next = *r;
	V.has_next = true;
	V.dirty = true;
}

/* Rance's figure needs the game's model list (read once, when the figure is first shown). */
static const struct rb3d_list *figure_list(void)
{
	if (!V.list_read && G.h.red) {
		Uint64 t0 = SDL_GetPerformanceCounter();
		V.list_ok = rb3d_list_read(G.h.red, G.dir, NULL, 0, &V.list);
		V.list_ms = ms_since(t0);
		V.list_read = true;
	}
	return V.list_ok ? &V.list : NULL;
}

/* The cells, the markers and Rance on the room shown. */
static void show(void)
{
	if (!V.loaded)
		return;
	char ferr[512] = "";
	Uint64 t0 = SDL_GetPerformanceCounter();
	const struct rb3d_list *l = V.rance ? figure_list() : NULL;
	if (!rb3d_view_room_show(V.v, V.shown.glb, rq_layout_marks(V.shown.layout), l, V.rance, ferr, sizeof ferr))
		snprintf(V.figure_err, sizeof V.figure_err, "%s", ferr);
	else if (V.rance && !l)
		snprintf(V.figure_err, sizeof V.figure_err, "Rance's figure: the game's model list could not be read.");
	else
		V.figure_err[0] = 0;
	V.show_ms = ms_since(t0);
	V.dirty = true;
}

/* The newest check's room into the view; the room shown before let go once the view holds the new
 * one. A check that built no room leaves the last one, said so. */
static void load_next(void)
{
	if (!V.has_next)
		return;
	V.has_next = false;
	if (!V.next.glb) {
		const char *why = "it was not built";
		for (int i = 0; i < V.next.nproblems; i++)
			if (V.next.problems[i].error) {
				why = V.next.problems[i].text;
				break;
			}
		V.stale = V.loaded;
		snprintf(V.stale_why, sizeof V.stale_why, "%s", why);
		if (!V.loaded)
			snprintf(V.err, sizeof V.err, "No room to show: %s", why);
		rb3d_layout_result_free(&V.next);
		return;
	}
	char err[512] = "";
	Uint64 t0 = SDL_GetPerformanceCounter();
	bool ok = rb3d_view_room_load(V.v, V.next.glb, err, sizeof err);
	V.load_ms = ms_since(t0);
	V.loads++;
	rb3d_layout_result_free(&V.shown);
	V.shown = V.next;
	memset(&V.next, 0, sizeof V.next);
	V.loaded = ok;
	V.stale = false;
	V.drew = false;
	snprintf(V.err, sizeof V.err, "%s", ok ? "" : err[0] ? err : "The room did not load.");
	show();
}

static bool ensure_view(int w, int h)
{
	if (V.v)
		return true;
	if (V.no_view)
		return false;
	if (!G.f.red) {
		V.no_view = true;
		snprintf(V.why, sizeof V.why, "the game's 3D files (ReignData.red) were not found.");
		return false;
	}
	V.mem_before = win_memory_mb();
	Uint64 t0 = SDL_GetPerformanceCounter();
	V.v = rb3d_view_new(G.f.red, w, h, V.why, sizeof V.why);
	V.new_ms = ms_since(t0);
	if (!V.v) {
		V.no_view = true;
		return false;
	}
	V.vw = w;
	V.vh = h;
	V.dirty = true;
	return true;
}

/* ---- the controls ---- */

static float row_left;
static bool row_first;

static void flow_begin(void)
{
	row_first = true;
	row_left = igGetContentRegionAvail().x;
}

/* The next item of width w on the row, else on the next row. */
static void flow(float w)
{
	float sp = igGetStyle()->ItemSpacing.x;
	if (!row_first && w + sp <= row_left) {
		igSameLine(0, -1);
		row_left -= w + sp;
	} else {
		row_left = igGetContentRegionAvail().x - w;
	}
	row_first = false;
}

static float button_w(const char *label)
{
	ImVec2_c t = igCalcTextSize(label, NULL, true, -1);
	return t.x + 2 * igGetStyle()->FramePadding.x;
}

static float check_w(const char *label)
{
	ImVec2_c t = igCalcTextSize(label, NULL, true, -1);
	return igGetFrameHeight() + igGetStyle()->ItemInnerSpacing.x + t.x;
}

static void toggle(const char *label, bool *v, const char *key, const char *tip)
{
	flow(check_w(label));
	if (igCheckbox(label, v)) {
		save_choice(key, *v);
		if (v == &V.rance)
			show();
		V.dirty = true;
	}
	igSetItemTooltip("%s", tip);
}

static void controls(void)
{
	flow_begin();
	for (int c = 0; c < CAM_COUNT; c++) {
		flow(button_w(cam_titles[c]));
		bool lit = V.cam == c;
		if (lit)
			igPushStyleColor_U32(ImGuiCol_Button, col(C_RAISE));
		if (igButton(cam_titles[c], v2(0, 0))) {
			set_camera(c);
			if (!UI.shot)
				settings_set("camera", cam_keys[c]);
		}
		if (lit)
			igPopStyleColor(1);
		igSetItemTooltip("%s", cam_tips[c]);
	}
	toggle("Cells", &V.cells, "view_cells", "The floor cells tinted: green where the start reaches, orange where not.");
	toggle("Markers", &V.marks, "view_marks", "The start's arrow, the exits' letters, the spots' numbers.");
	toggle("Walk mesh", &V.walk, "view_walk", "The walk mesh's edges, where the party can walk.");
	toggle("Rance", &V.rance, "view_rance", "Rance's figure on the start, at the size the game draws the party.");
	toggle("Moving", &V.moving, "view_moving", "Rance plays the idle motion (the view draws each frame).");
}

/* ---- the view ---- */

static void mouse(float w, float h)
{
	ImGuiIO *io = igGetIO_Nil();
	if (igIsItemActive() && (io->MouseDelta.x != 0 || io->MouseDelta.y != 0)) {
		float dx = io->MouseDelta.x, dy = io->MouseDelta.y;
		if (igIsMouseDown_Nil(ImGuiMouseButton_Left)) {
			V.cam = CAM_FREE;
			V.d.yaw = fmodf(V.d.yaw - dx * 0.4f, 360.0f);
			V.d.pitch -= dy * 0.4f;
			if (V.d.pitch > 89)
				V.d.pitch = 89;
			if (V.d.pitch < -90)
				V.d.pitch = -90;
			V.dirty = true;
		} else if (igIsMouseDown_Nil(ImGuiMouseButton_Right) || igIsMouseDown_Nil(ImGuiMouseButton_Middle)) {
			if (V.cam == CAM_MAP)
				V.cam = CAM_FREE;
			/* a pixel's move in the box's radii at the camera's distance, so the room follows the mouse */
			float hf = V.d.fov * 3.14159265f / 180, vf = 2 * atanf(tanf(hf / 2) * h / w);
			float k = 1.05f / (V.d.zoom * sinf(fminf(hf, vf) / 2));
			float per = 2 * k * tanf(hf / 2) / w;
			V.d.pan_x -= dx * per;
			V.d.pan_y += dy * per;
			V.dirty = true;
		}
	}
	if (igIsItemHovered(0) && io->MouseWheel != 0) {
		if (V.cam == CAM_MAP)
			V.cam = CAM_FREE;
		V.d.zoom *= powf(1.15f, io->MouseWheel);
		if (V.d.zoom < 0.1f)
			V.d.zoom = 0.1f;
		if (V.d.zoom > 50)
			V.d.zoom = 50;
		V.dirty = true;
	}
	if (igIsItemHovered(0) && igIsMouseDoubleClicked_Nil(ImGuiMouseButton_Left))
		set_camera(V.cam == CAM_FREE ? CAM_SLANT : V.cam);
}

static void draw_frame(void)
{
	struct rb3d_draw d = V.d;
	d.cells = V.cells;
	d.marks = V.marks;
	d.walk = V.walk;
	d.map_camera = V.cam == CAM_MAP;
	d.back = RB3D_BACK_BLACK;
	uint64_t now = SDL_GetTicks64();
	if (V.moving) {
		uint64_t dt = now - V.tick;
		V.clock += dt > 250 ? 250 : dt;   /* a pause of the window does not jump ahead */
	}
	V.tick = now;
	char err[512] = "";
	Uint64 t0 = SDL_GetPerformanceCounter();
	bool ok = rb3d_view_draw(V.v, V.clock, &d, err, sizeof err);
	V.draw_ms = ms_since(t0);
	V.draws++;
	V.dirty = false;
	if (ok) {
		V.drew = true;
		if (!V.mem_drawn)
			V.mem_drawn = win_memory_mb();
	} else {
		/* the view dropped the room */
		V.loaded = V.drew = false;
		snprintf(V.err, sizeof V.err, "%s", err[0] ? err : "The room could not be drawn.");
	}
}

/* A ring on the view where a cell's middle is (the cell under the mouse on the grid). */
static void ring_at(ImDrawList *dl, V2 a, float w, float h, int x, int z)
{
	float u, t;
	if (!rb3d_view_cell_at(V.v, x, z, &u, &t) || u < 0 || u > 1 || t < 0 || t > 1)
		return;
	V2 p = v2(a.x + u * w, a.y + t * h);
	ImDrawList_AddCircle(dl, p, S(7), IM_COL32(0, 0, 0, 200), 0, S(3.5f));
	ImDrawList_AddCircle(dl, p, S(7), col(C_ACCENT_HI), 0, S(2));
}

void view3d_panel(void)
{
	init();
	V.panel_frame = UI.frame;
	UI.look_x = UI.look_z = -1;
	controls();
	V2 av = igGetContentRegionAvail();
	float line = igGetTextLineHeightWithSpacing();
	float w = floorf(av.x), h = floorf(av.y - line);
	if (w < 16 || h < 16)
		return;
	if (!ensure_view((int)w, (int)h)) {
		igPushTextWrapPos(0);
		igTextColored(colv(C_BAD), "No 3D view: %s", V.why);
		igPopTextWrapPos();
		return;
	}
	if ((int)w != V.vw || (int)h != V.vh) {
		char err[512] = "";
		if (rb3d_view_resize(V.v, (int)w, (int)h, err, sizeof err)) {
			V.vw = (int)w;
			V.vh = (int)h;
			V.dirty = true;
		} else {
			snprintf(V.err, sizeof V.err, "%s", err);
		}
	}
	load_next();

	V2 a = igGetCursorScreenPos(), b = v2(a.x + w, a.y + h);
	igInvisibleButton("##view3d", v2(w, h), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight
	                  | ImGuiButtonFlags_MouseButtonMiddle);
	bool hovered = igIsItemHovered(0);
	int grid_x = UI.hover_x, grid_z = UI.hover_z;   /* the grid's, drawn before */
	if (V.loaded)
		mouse(w, h);
	if (V.loaded && (V.dirty || V.moving))
		draw_frame();
	ImDrawList *dl = igGetWindowDrawList();
	ImDrawList_PushClipRect(dl, a, b, true);
	ImDrawList_AddRectFilled(dl, a, b, IM_COL32(0, 0, 0, 255), 0, 0);
	if (V.loaded && V.drew) {
		int tw, th;
		unsigned tex = rb3d_view_texture(V.v, &tw, &th);
		if (tex)
			ImDrawList_AddImage(dl, texref(tex), a, b, v2(0, 0), v2(1, 1), 0xffffffff);
		int x, z;
		ImGuiIO *io = igGetIO_Nil();
		if (hovered && !igIsItemActive()
		    && rb3d_view_pick_cell(V.v, (io->MousePos.x - a.x) / w, (io->MousePos.y - a.y) / h, &x, &z)) {
			UI.look_x = UI.hover_x = x;
			UI.look_z = UI.hover_z = z;
		} else if (grid_x >= 0) {
			ring_at(dl, a, w, h, grid_x, grid_z);
		}
	} else {
		const char *t = V.err[0] ? V.err : "The room shows here once it is built.";
		/* wrapped to the view: a refusal's words are long */
		ImDrawList_AddText_FontPtr(dl, igGetFont(), igGetFontSize(), v2(a.x + S(10), a.y + S(10)), col(C_DIM), t, NULL,
		                           w - S(20), NULL);
	}
	ImDrawList_PopClipRect(dl);
	ImDrawList_AddRect(dl, v2(a.x - 1, a.y - 1), v2(b.x + 1, b.y + 1), col(C_BORDER), 0, 1, 0);

	/* the line under the view, short (the view may be narrow), the rest in its tip */
	const char *help = "Left drag: turn. Right drag: move. Wheel: closer. Double-click: back.";
	if (V.stale)
		igTextColored(colv(C_WARN), "Not built: the last room built is shown.");
	else if (V.figure_err[0] && V.rance)
		igTextColored(colv(C_WARN), "Rance's figure did not load.");
	else if (V.loaded)
		igTextColored(colv(C_FAINT), "Loaded in %.1f ms, drawn in %.1f ms", V.load_ms + V.show_ms, V.draw_ms);
	else
		igTextColored(colv(C_FAINT), "%s", help);
	if (igIsItemHovered(0)) {
		if (V.stale)
			igSetTooltip("RQ MOD could not build the layout as it is now:\n%s", V.stale_why);
		else if (V.figure_err[0] && V.rance)
			igSetTooltip("%s", V.figure_err);
		else if (V.loaded)
			igSetTooltip("%s\nThe game's pictures kept for the next rooms: %.1f MB", help,
			             rb3d_layout_game_kept_bytes(check_game()) / 1048576.0);
	}
}

bool view3d_animating(void)
{
	return V.moving && V.loaded && V.rance && UI.frame - V.panel_frame <= 1;
}

/* ---- --do ---- */

static bool take_bool(const char *val, bool *v, const char *key, bool *ok)
{
	if (strcmp(val, "on") && strcmp(val, "off"))
		return *ok = false, true;
	*v = !strcmp(val, "on");
	if (v == &V.rance)
		show();
	V.dirty = true;
	(void)key;
	return *ok = true, true;
}

bool view3d_do(const char *key, const char *val, bool *ok)
{
	init();
	if (!strcmp(key, "view")) {
		for (int i = 0; i < VIEW_COUNT; i++)
			if (!strcmp(val, view_keys[i]))
				return UI.view = i, *ok = true, true;
		return *ok = false, true;
	}
	if (!strcmp(key, "camera")) {
		for (int i = 0; i < CAM_COUNT; i++)
			if (!strcmp(val, cam_keys[i]))
				return set_camera(i), *ok = true, true;
		return *ok = false, true;
	}
	if (!strcmp(key, "cells"))
		return take_bool(val, &V.cells, key, ok);
	if (!strcmp(key, "marks"))
		return take_bool(val, &V.marks, key, ok);
	if (!strcmp(key, "walk"))
		return take_bool(val, &V.walk, key, ok);
	if (!strcmp(key, "rance"))
		return take_bool(val, &V.rance, key, ok);
	if (!strcmp(key, "moving"))
		return take_bool(val, &V.moving, key, ok);
	if (!strcmp(key, "turn")) {
		float yaw, pitch;
		if (sscanf(val, "%f,%f", &yaw, &pitch) != 2 || pitch < -90 || pitch > 89)
			return *ok = false, true;
		V.cam = CAM_FREE;
		V.d.yaw = yaw;
		V.d.pitch = pitch;
		V.dirty = true;
		return *ok = true, true;
	}
	if (!strcmp(key, "zoom3d")) {
		float z = (float)atof(val);
		if (z < 0.1f || z > 50)
			return *ok = false, true;
		if (V.cam == CAM_MAP)
			V.cam = CAM_FREE;
		V.d.zoom = z;
		V.dirty = true;
		return *ok = true, true;
	}
	if (!strcmp(key, "print3d")) {
		/* what the view shows, after the frame that loaded it (--do frame before this) */
		printf("3d: %s; loads %u, draws %u; loaded in %.2f ms (the room %.2f, the cells, markers and Rance %.2f), "
		       "drawn in %.2f ms; the view made in %.1f ms; the game's pictures kept %.2f MB; the model list read in "
		       "%.1f ms; memory %.0f MB (%.0f MB before the view, %.0f MB at its first room)%s%s%s%s\n",
		       V.loaded ? "a room" : V.v ? "no room" : V.no_view ? "no view" : "not shown", V.loads, V.draws,
		       V.load_ms + V.show_ms, V.load_ms, V.show_ms, V.draw_ms, V.new_ms,
		       rb3d_layout_game_kept_bytes(check_game()) / 1048576.0, V.list_ms, win_memory_mb(), V.mem_before,
		       V.mem_drawn,
		       V.stale ? "; stale: " : "", V.stale ? V.stale_why : "",
		       V.err[0] ? "; error: " : V.figure_err[0] ? "; figure: " : "",
		       V.err[0] ? V.err : V.figure_err);
		fflush(stdout);
		return *ok = true, true;
	}
	return false;
}
