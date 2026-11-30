/* The grid: the game's 50 by 50 cells of 4 m from above, north up (z grows up the screen, x to the
 * right, as rq.dungeon.grid counts them), the game's 30 by 30 square outlined; the floor cells in
 * their tiles' colours with their heights and ramps, the markers, the cells an error names. The
 * mouse paints with the tool (left button) or takes away (right button), the wheel zooms about the
 * mouse, the middle button (or Space with the left) moves the view. A stroke is one step of undo. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "system4.h"

#include "rq_layout.h"
#include "editor.h"

/* A floor tile's colour by its place in the skin's list (0: the skin's floor). */
/* A floor tile's colour on the grid: near the tile's own look by its name (a stone floor beige, the
 * carpet red, grass green, snow white), else one of a palette by the tile's place in the skin. */
static const struct { const char *name; unsigned char r, g, b; } TILE_COLOURS[] = {
	{ "stone", 176, 160, 124 }, { "slabs", 142, 148, 168 }, { "bricks", 178, 98, 72 }, { "inlay", 142, 112, 182 },
	{ "carpet", 192, 62, 62 }, { "stairs", 104, 150, 168 },
	{ "plates", 128, 130, 142 }, { "plate", 162, 164, 176 }, { "dark-plate", 92, 94, 106 }, { "flagstone", 172, 150, 118 },
	{ "tiles", 196, 192, 178 }, { "star", 212, 182, 80 }, { "cracked", 150, 140, 128 }, { "chipped", 168, 158, 142 },
	{ "ground", 150, 134, 108 }, { "grey", 132, 132, 132 }, { "grey-1", 160, 160, 160 }, { "grey-2", 104, 104, 104 },
	{ "earth", 140, 100, 64 }, { "stones", 118, 112, 102 },
	{ "sand", 212, 192, 142 }, { "smooth-sand", 228, 214, 170 }, { "dark-sand", 172, 150, 104 }, { "cobbles", 138, 128, 118 },
	{ "snow", 238, 242, 248 }, { "smooth-snow", 214, 224, 236 }, { "drift", 196, 212, 234 },
	{ "grass", 98, 150, 70 }, { "lawn", 124, 178, 82 }, { "clearing", 162, 142, 92 }, { "grassy-earth", 126, 122, 72 },
	{ "gravel", 150, 146, 136 }, { "bed", 88, 120, 142 }, { "trodden", 166, 140, 104 },
};

ImU32 tile_colour(int skin, int k)
{
	const char *name = k >= 0 ? skin_floor_name(skin, k) : NULL;
	for (size_t i = 0; name && i < sizeof TILE_COLOURS / sizeof TILE_COLOURS[0]; i++)
		if (!strcmp(name, TILE_COLOURS[i].name))
			return IM_COL32(TILE_COLOURS[i].r, TILE_COLOURS[i].g, TILE_COLOURS[i].b, 255);
	static const ImU32 c[] = {
		IM_COL32(176, 160, 124, 255), IM_COL32(122, 150, 188, 255), IM_COL32(188, 118, 98, 255),
		IM_COL32(150, 122, 190, 255), IM_COL32(196, 72, 72, 255), IM_COL32(108, 168, 118, 255),
		IM_COL32(208, 178, 82, 255), IM_COL32(88, 168, 178, 255), IM_COL32(168, 128, 88, 255),
		IM_COL32(198, 138, 168, 255), IM_COL32(132, 132, 132, 255), IM_COL32(98, 118, 198, 255),
	};
	if (k < 0)
		return IM_COL32(230, 60, 160, 255);
	return c[k % (int)(sizeof c / sizeof c[0])];
}

static struct {
	V2 a, b;            /* the view */
	float cell;         /* pixels a cell */
	V2 o;               /* the screen point of the grid's north-west corner */
	bool stroke;
	bool erase;
	int x0, z0;         /* where the stroke began */
	int lx, lz;         /* the last cell a freehand stroke painted */
	int tool, shape;
	double props_ms;    /* the props drawn at the last frame */
} g;

double grid_props_ms(void)
{
	return g.props_ms;
}

static V2 cell_min(int x, int z)
{
	return v2(g.o.x + x * g.cell, g.o.y + (GRID - 1 - z) * g.cell);
}

static bool cell_under(V2 p, int *x, int *z)
{
	float fx = (p.x - g.o.x) / g.cell, fz = (p.y - g.o.y) / g.cell;
	if (fx < 0 || fz < 0)
		return false;
	*x = (int)fx;
	*z = GRID - 1 - (int)fz;
	return *x >= 0 && *x < GRID && *z >= 0 && *z < GRID;
}

void grid_center(int x, int z)
{
	/* pan so the cell's middle is the view's middle (applied at the next draw) */
	UI.fit = false;
	UI.pan_x = -((x + 0.5f) - GRID / 2.0f) * UI.zoom;
	UI.pan_y = ((z + 0.5f) - GRID / 2.0f) * UI.zoom;
}

/* ---- the tools on cells ---- */

static bool set_char(char *at, char c)
{
	if (*at == c)
		return false;
	*at = c;
	return true;
}

static bool add_mark(int (*list)[2], int *n, int x, int z)
{
	for (int i = 0; i < *n; i++)
		if (list[i][0] == x && list[i][1] == z)
			return false;
	if (*n >= MAX_MARKS)
		return false;
	list[*n][0] = x;
	list[*n][1] = z;
	(*n)++;
	return true;
}

/* One cell under a tool. */
static void apply_cell(int tool, int x, int z, bool erase)
{
	struct layout *l = &UI.doc;
	int i = x + GRID * z;
	switch (tool) {
	case TOOL_PAINT:
		set_char(&l->cell[i], erase ? '#' : UI.brush);
		break;
	case TOOL_HEIGHT:
		if (l->cell[i] != '#')
			set_char(&l->level[i], erase ? '0' : UI.level);
		break;
	case TOOL_START:
		if (erase) {
			if (l->has_start && l->sx == x && l->sz == z)
				layout_remove_mark(l, x, z);
		} else {
			cJSON_Delete(l->raw[K_START]);
			l->raw[K_START] = NULL;
			l->has_start = true;
			l->sx = x;
			l->sz = z;
			l->facing = UI.facing;
		}
		break;
	case TOOL_EXIT:
		if (erase) {
			for (int s = 0; s < 4; s++)
				if (l->has_exit[s] && l->ex[s] == x && l->ez[s] == z) {
					l->has_exit[s] = false;
					cJSON_Delete(l->raw[K_EXITS]);
					l->raw[K_EXITS] = NULL;
				}
		} else {
			cJSON_Delete(l->raw[K_EXITS]);
			l->raw[K_EXITS] = NULL;
			l->has_exit[UI.exit_side] = true;
			l->ex[UI.exit_side] = x;
			l->ez[UI.exit_side] = z;
		}
		break;
	case TOOL_PROP: {
		if (!props_editable(l))
			break;
		if (erase) {
			cJSON *next;
			for (cJSON *o = (cJSON *)PROPS_FIRST(l); o; o = next) {
				next = o->next;
				struct prop p;
				if (prop_read(o, 0, &p) && p.x == x && p.z == z)
					cJSON_Delete(cJSON_DetachItemViaPointer(l->props, o));
			}
			if (l->props && !l->props->child) {
				cJSON_Delete(l->props);
				l->props = NULL;
			}
			UI.prop_sel = -1;
			break;
		}
		struct prop_kind pk;
		if (UI.prop_brush < 0 || !skin_prop(skin_find(l->skin), UI.prop_brush, &pk))
			break;
		UI.prop_sel = prop_add(l, pk.name, x, z, pk.free ? 0 : UI.prop_face);
		break;
	}
	case TOOL_SPOT:
	case TOOL_WIDE: {
		int (*list)[2] = tool == TOOL_SPOT ? l->spots : l->wide;
		int *n = tool == TOOL_SPOT ? &l->nspots : &l->nwide;
		int key = tool == TOOL_SPOT ? K_SPOTS : K_WIDE;
		if (erase) {
			for (int k = 0; k < *n; k++)
				if (list[k][0] == x && list[k][1] == z) {
					memmove(list[k], list[k + 1], (size_t)(*n - k - 1) * sizeof list[0]);
					(*n)--;
					k--;
				}
		} else {
			cJSON_Delete(l->raw[key]);
			l->raw[key] = NULL;
			if (!add_mark(list, n, x, z) && *n >= MAX_MARKS)
				ui_status("The editor holds %d at most.", MAX_MARKS);
		}
		break;
	}
	case TOOL_WALL:
		break;
	}
}

/* The cells of a line, by Bresenham's steps. */
static void line_cells(int tool, int x0, int z0, int x1, int z1, bool erase)
{
	int dx = abs(x1 - x0), dz = -abs(z1 - z0), sx = x0 < x1 ? 1 : -1, sz = z0 < z1 ? 1 : -1, err = dx + dz;
	for (;;) {
		apply_cell(tool, x0, z0, erase);
		if (x0 == x1 && z0 == z1)
			break;
		int e2 = 2 * err;
		if (e2 >= dz) {
			err += dz;
			x0 += sx;
		}
		if (e2 <= dx) {
			err += dx;
			z0 += sz;
		}
	}
}

/* The cells side by side from (x, z) that are as it is (the paint: the same character; the heights:
 * floor at the same level). */
static void fill_cells(int tool, int x, int z, bool erase)
{
	struct layout *l = &UI.doc;
	int start = x + GRID * z;
	char want_cell = l->cell[start], want_level = l->level[start];
	if (tool == TOOL_HEIGHT && want_cell == '#')
		return;
	unsigned char *seen = xcalloc(GRID * GRID, 1);
	int *queue = xmalloc(GRID * GRID * sizeof *queue);
	int qh = 0, qt = 0;
	seen[start] = 1;
	queue[qt++] = start;
	while (qh < qt) {
		int i = queue[qh++], cx = i % GRID, cz = i / GRID;
		static const int dx[4] = { 1, -1, 0, 0 }, dz[4] = { 0, 0, 1, -1 };
		for (int k = 0; k < 4; k++) {
			int nx = cx + dx[k], nz = cz + dz[k], j = nx + GRID * nz;
			if (nx < 0 || nx >= GRID || nz < 0 || nz >= GRID || seen[j])
				continue;
			bool same = tool == TOOL_HEIGHT ? l->cell[j] != '#' && l->level[j] == want_level : l->cell[j] == want_cell;
			if (!same)
				continue;
			seen[j] = 1;
			queue[qt++] = j;
		}
	}
	for (int k = 0; k < qt; k++)
		apply_cell(tool, queue[k] % GRID, queue[k] / GRID, erase);
	free(queue);
	free(seen);
}

static void shape_cells(int tool, int shape, int x0, int z0, int x1, int z1, bool erase)
{
	if (tool != TOOL_PAINT && tool != TOOL_HEIGHT)
		shape = SHAPE_CELL;
	switch (shape) {
	case SHAPE_CELL:
		apply_cell(tool, x1, z1, erase);
		break;
	case SHAPE_LINE:
		line_cells(tool, x0, z0, x1, z1, erase);
		break;
	case SHAPE_BOX:
		for (int z = z0 < z1 ? z0 : z1; z <= (z0 < z1 ? z1 : z0); z++)
			for (int x = x0 < x1 ? x0 : x1; x <= (x0 < x1 ? x1 : x0); x++)
				apply_cell(tool, x, z, erase);
		break;
	case SHAPE_FILL:
		fill_cells(tool, x1, z1, erase);
		break;
	}
}

/* A cell stroke's end: the corners placed by hand no longer on the floor's outline taken away, with a
 * word, as RQ MOD would refuse them. */
static void walls_after_cells(void)
{
	int gone = walls_keep_outline(&UI.doc);
	if (gone)
		ui_status("Taken away: %d corner%s placed by hand, no longer on the floor's outline (Undo puts %s back).", gone,
		          gone == 1 ? "" : "s", gone == 1 ? "it" : "them");
}

static bool in_grid(int x, int z)
{
	return x >= 0 && x < GRID && z >= 0 && z < GRID;
}

bool grid_apply(int tool, int shape, int x0, int z0, int x1, int z1, bool erase)
{
	if (!UI.text || !in_grid(x0, z0) || !in_grid(x1, z1))
		return false;
	doc_edit_begin();
	shape_cells(tool, shape, x0, z0, x1, z1, erase);
	walls_after_cells();
	return doc_edit_end();
}

/* ---- drawing ---- */

static void text_mid(ImDrawList *dl, V2 a, float size, ImU32 c, const char *t)
{
	ImFont *f = F_BOLD;
	V2 ts = ImFont_CalcTextSizeA(f, size, 1e9f, 0, t, NULL, NULL);
	ImDrawList_AddText_FontPtr(dl, f, size, v2(a.x + (g.cell - ts.x) / 2, a.y + (g.cell - ts.y) / 2), c, t, NULL, 0, NULL);
}

/* An arrow in a cell, pointing toward a side ('N' up). */
static void arrow(ImDrawList *dl, V2 a, char toward, float k, ImU32 c)
{
	float m = g.cell / 2, r = g.cell * k;
	V2 cx = v2(a.x + m, a.y + m);
	V2 p1, p2, p3;
	switch (toward) {
	case 'N': p1 = v2(cx.x, cx.y - r); p2 = v2(cx.x - r * 0.8f, cx.y + r * 0.6f); p3 = v2(cx.x + r * 0.8f, cx.y + r * 0.6f); break;
	case 'S': p1 = v2(cx.x, cx.y + r); p2 = v2(cx.x + r * 0.8f, cx.y - r * 0.6f); p3 = v2(cx.x - r * 0.8f, cx.y - r * 0.6f); break;
	case 'E': p1 = v2(cx.x + r, cx.y); p2 = v2(cx.x - r * 0.6f, cx.y + r * 0.8f); p3 = v2(cx.x - r * 0.6f, cx.y - r * 0.8f); break;
	default:  p1 = v2(cx.x - r, cx.y); p2 = v2(cx.x + r * 0.6f, cx.y - r * 0.8f); p3 = v2(cx.x + r * 0.6f, cx.y + r * 0.8f); break;
	}
	ImDrawList_AddTriangleFilled(dl, p1, p2, p3, c);
}

static char ramp_way(char c)
{
	return c == '^' ? 'N' : c == '>' ? 'E' : c == 'v' ? 'S' : c == '<' ? 'W' : 0;
}

/* ---- the props ---- */

/* A point of the grid in metres (east of its west edge, north of its south edge) on the screen, and
 * back. */
static V2 at_m(double e, double n)
{
	return v2(g.o.x + (float)(e / 4) * g.cell, g.o.y + (float)(GRID - n / 4) * g.cell);
}

static void mouse_m(V2 p, double *e, double *n)
{
	*e = (p.x - g.o.x) / g.cell * 4;
	*n = (GRID - (p.y - g.o.y) / g.cell) * 4;
}

/* A prop's colour on the grid by its name (a torch's flame, a door's wood, a tree's green), else by
 * the word before its dash, else grey. */
static const struct { const char *name; unsigned char r, g, b; } PROP_COLOURS[] = {
	{ "torch", 255, 196, 72 }, { "window", 150, 204, 238 }, { "door", 158, 106, 62 }, { "pillar", 206, 206, 216 },
	{ "plant", 92, 176, 84 }, { "poster", 226, 124, 164 }, { "double", 158, 106, 62 }, { "shutter", 136, 138, 150 },
	{ "half", 136, 138, 150 }, { "graffiti", 206, 96, 206 }, { "rock", 156, 150, 144 }, { "tree", 44, 120, 56 },
	{ "burnt", 82, 66, 52 }, { "grass", 128, 196, 84 }, { "flower", 234, 126, 176 }, { "stump", 138, 100, 62 },
	{ "waterweed", 64, 156, 146 }, { "lotus", 116, 186, 124 }, { "pile", 156, 124, 84 }, { "firefly", 250, 242, 124 },
	{ "fence", 176, 136, 84 }, { "cow", 244, 244, 244 }, { "house", 206, 156, 114 }, { "silo", 196, 196, 206 },
	{ "daffodils", 244, 224, 84 },
};

ImU32 prop_colour(const char *name, float alpha)
{
	size_t len = strcspn(name, "-");
	for (size_t i = 0; i < sizeof PROP_COLOURS / sizeof PROP_COLOURS[0]; i++) {
		const char *c = PROP_COLOURS[i].name;
		if (!strcmp(name, c) || (strlen(c) == len && !strncmp(name, c, len)))
			return IM_COL32(PROP_COLOURS[i].r, PROP_COLOURS[i].g, PROP_COLOURS[i].b, (int)(alpha * 255));
	}
	/* a name of a skin file's own: a soft hue of its own, by the name's hash */
	unsigned h = 2166136261u;
	for (const char *s = name; *s; s++)
		h = (h ^ (unsigned char)*s) * 16777619u;
	float hue = (float)(h % 360) / 60.0f, f = hue - (int)hue, v = 0.82f, lo = v * 0.5f;
	float q = v - (v - lo) * f, t = lo + (v - lo) * f, rgb[3];
	switch ((int)hue % 6) {
	case 0: rgb[0] = v, rgb[1] = t, rgb[2] = lo; break;
	case 1: rgb[0] = q, rgb[1] = v, rgb[2] = lo; break;
	case 2: rgb[0] = lo, rgb[1] = v, rgb[2] = t; break;
	case 3: rgb[0] = lo, rgb[1] = q, rgb[2] = v; break;
	case 4: rgb[0] = t, rgb[1] = lo, rgb[2] = v; break;
	default: rgb[0] = v, rgb[1] = lo, rgb[2] = q; break;
	}
	return IM_COL32((int)(rgb[0] * 255), (int)(rgb[1] * 255), (int)(rgb[2] * 255), (int)(alpha * 255));
}

/* One prop: a wall's prop a bar along its face inside its cell, a standing prop a disc of its size
 * (a triangle on the top), with a tick its turn's way when it has one. */
static void draw_prop(ImDrawList *dl, const struct prop *p, const struct prop_kind *k, float alpha, int ring)
{
	double e0, n0, e1, n1;
	prop_place(p, k, &e0, &n0, &e1, &n1);
	ImU32 c = prop_colour(p->kind, alpha), dark = IM_COL32(20, 16, 12, (int)(alpha * 230));
	ImU32 rc = ring == 2 ? col(C_ACCENT_HI) : col_a(C_TEXT, 0.8f);
	if (p->face) {
		float t = fmaxf(S(3), g.cell * 0.2f);
		V2 a = at_m(e0, n0), b = at_m(e1, n1), in;
		switch (p->face) {
		case 'N': in = v2(0, t / 2 + 1); break;
		case 'S': in = v2(0, -t / 2 - 1); break;
		case 'E': in = v2(-t / 2 - 1, 0); break;
		default:  in = v2(t / 2 + 1, 0); break;
		}
		a = v2(a.x + in.x, a.y + in.y);
		b = v2(b.x + in.x, b.y + in.y);
		ImDrawList_AddLine(dl, a, b, dark, t + S(2));
		ImDrawList_AddLine(dl, a, b, c, t);
		if (ring) {
			float m = t / 2 + S(3);
			V2 lo = v2(fminf(a.x, b.x) - m, fminf(a.y, b.y) - m), hi = v2(fmaxf(a.x, b.x) + m, fmaxf(a.y, b.y) + m);
			ImDrawList_AddRect(dl, lo, hi, rc, 0, S(2), 0);
		}
		return;
	}
	V2 m = at_m(e0, n0);
	float r = fmaxf(S(3), (float)(prop_radius(p, k) / 4) * g.cell);
	if (k && k->top) {
		V2 p1 = v2(m.x, m.y - r), p2 = v2(m.x - r * 0.87f, m.y + r * 0.5f), p3 = v2(m.x + r * 0.87f, m.y + r * 0.5f);
		ImDrawList_AddTriangleFilled(dl, p1, p2, p3, c);
		ImDrawList_AddTriangle(dl, p1, p2, p3, dark, S(1.5f));
	} else {
		ImDrawList_AddCircleFilled(dl, m, r, c, 0);
		ImDrawList_AddCircle(dl, m, r, dark, 0, S(1.5f));
	}
	if (p->has_turn) {
		/* clockwise from north, seen from above */
		double a = p->turn * 3.14159265358979 / 180;
		ImDrawList_AddLine(dl, m, v2(m.x + (float)sin(a) * r, m.y - (float)cos(a) * r), dark, S(2));
	}
	if (ring)
		ImDrawList_AddCircle(dl, m, r + S(3), rc, 0, S(2));
}

static void draw_props(ImDrawList *dl, int skin, int hover)
{
	int i = 0;
	for (const cJSON *o = PROPS_FIRST(&UI.doc); o; o = o->next, i++) {
		struct prop p;
		bool ok = prop_read(o, i, &p);
		struct prop_kind k;
		int ki = ok ? skin_prop_find(skin, p.kind) : -1;
		bool known = ki >= 0 && skin_prop(skin, ki, &k);
		if (!ok || !known) {
			/* a prop the skin has not, or one the editor cannot read: its cell marked */
			if (p.has_at) {
				V2 a = cell_min(p.x, p.z);
				ImDrawList_AddRect(dl, v2(a.x + 2, a.y + 2), v2(a.x + g.cell - 2, a.y + g.cell - 2), col(C_BAD), 0, S(2), 0);
				if (g.cell >= 12)
					text_mid(dl, a, g.cell * 0.6f, col(C_BAD), "?");
			}
			continue;
		}
		draw_prop(dl, &p, &k, 0.95f, i == UI.prop_sel ? 2 : i == hover ? 1 : 0);
	}
}

static struct {
	bool drag;          /* a prop held by the left button */
	bool moving;        /* the mouse went 3 px from the press: the prop follows it */
	int index;
	V2 press;
	double ge, gn;      /* a standing prop's place less the mouse's at the press */
	double galong;      /* a wall's prop's middle along its face less the mouse's */
} pd;

/* The face of cell x, z nearest a point (metres). */
static char nearest_face(int x, int z, double e, double n)
{
	double fe = e - 4.0 * x, fn = n - 4.0 * z;
	double d[4] = { 4 - fn, fn, 4 - fe, fe };
	static const char f[4] = { 'N', 'S', 'E', 'W' };
	int best = 0;
	for (int i = 1; i < 4; i++)
		if (d[i] < d[best])
			best = i;
	return f[best];
}

static int clampi(int v, int lo, int hi)
{
	return v < lo ? lo : v > hi ? hi : v;
}

/* How far a point is from a cell's side (metres). */
static double face_dist(int x, int z, char face, double e, double n)
{
	bool along_east = face == 'N' || face == 'S';
	double line = face == 'N' ? 4.0 * z + 4 : face == 'S' ? 4.0 * z : face == 'E' ? 4.0 * x + 4 : 4.0 * x;
	double across = along_east ? n - line : e - line;
	double along = along_east ? e - (4.0 * x + 2) : n - (4.0 * z + 2);
	double out = fabs(along) > 2 ? fabs(along) - 2 : 0;
	return sqrt(across * across + out * out);
}

/* A wall's prop at a point: against the wall nearest it, a floor cell's side whose neighbour is solid,
 * of the cells round the point (else the cell under it and its nearest side), a mesh's shift along
 * the face. */
static void wall_at(struct prop *p, const struct prop_kind *k, double e, double n, double galong)
{
	int cx = clampi((int)floor(e / 4), 0, GRID - 1), cz = clampi((int)floor(n / 4), 0, GRID - 1);
	p->x = cx;
	p->z = cz;
	p->face = nearest_face(cx, cz, e, n);
	static const int dx[4] = { 0, 0, 1, -1 }, dz[4] = { 1, -1, 0, 0 };
	static const char sides[4] = { 'N', 'S', 'E', 'W' };
	double best = 1e9;
	for (int z = cz - 1; z <= cz + 1; z++)
		for (int x = cx - 1; x <= cx + 1; x++) {
			if (!in_grid(x, z) || !layout_is_floor(&UI.doc, x, z))
				continue;
			for (int s = 0; s < 4; s++) {
				if (in_grid(x + dx[s], z + dz[s]) && layout_is_floor(&UI.doc, x + dx[s], z + dz[s]))
					continue;
				double d = face_dist(x, z, sides[s], e, n);
				if (d < best - 1e-9) {
					best = d;
					p->x = x;
					p->z = z;
					p->face = sides[s];
				}
			}
		}
	if (k->mesh) {
		double along = (p->face == 'N' || p->face == 'S' ? e - (4.0 * p->x + 2) : n - (4.0 * p->z + 2)) + galong;
		along = round_to(along < -2 ? -2 : along > 2 ? 2 : along, 0.05);
		p->has_shift = along != 0;
		p->shift = along;
	}
}

/* A standing prop at a point: the cell under it, its offset from the cell's middle (none near it). */
static void stand_at(struct prop *p, double e, double n)
{
	p->x = clampi((int)floor(e / 4), 0, GRID - 1);
	p->z = clampi((int)floor(n / 4), 0, GRID - 1);
	double oe = round_to(e - (4.0 * p->x + 2), 0.05), on = round_to(n - (4.0 * p->z + 2), 0.05);
	if (fabs(oe) < 0.25 && fabs(on) < 0.25)
		oe = on = 0;
	p->has_offset = oe != 0 || on != 0;
	p->east = oe;
	p->north = on;
}

static void text_again(void)
{
	free(UI.text);
	UI.text = layout_write(&UI.doc);
}

/* The brush's prop added at a point (metres) as a click adds it: a standing one there, a wall's one
 * against the face nearest it. Its index, or -1. */
static int place_brush(struct layout *l, int skin, double e, double n)
{
	struct prop_kind k;
	if (UI.prop_brush < 0 || !skin_prop(skin, UI.prop_brush, &k))
		return -1;
	struct prop p = { 0 };
	snprintf(p.kind, sizeof p.kind, "%s", k.name);
	p.across = p.up = 1;
	if (k.free)
		stand_at(&p, e, n);
	else
		wall_at(&p, &k, e, n, 0);
	p.index = prop_add(l, p.kind, p.x, p.z, p.face);
	return p.index >= 0 && prop_put(l, &p) ? p.index : -1;
}

/* A prop moved as a drag moves it: a standing one's place to the point, a wall's one against the face
 * nearest it with its middle there. */
static bool move_to(struct layout *l, int skin, int i, double e, double n)
{
	struct prop p;
	struct prop_kind k;
	if (!prop_get(l, i, &p))
		return false;
	int ki = skin_prop_find(skin, p.kind);
	if (!p.face)
		stand_at(&p, e, n);
	else if (ki >= 0 && skin_prop(skin, ki, &k))
		wall_at(&p, &k, e, n, 0);
	else
		return false;
	return prop_put(l, &p);
}

int grid_prop_place(double e, double n)
{
	struct layout *l = &UI.doc;
	if (!UI.text || !props_editable(l))
		return -1;
	doc_edit_begin();
	int i = place_brush(l, skin_find(l->skin), e, n);
	doc_edit_end();
	return i;
}

bool grid_prop_move(int i, double e, double n)
{
	struct layout *l = &UI.doc;
	if (!UI.text || !props_editable(l))
		return false;
	doc_edit_begin();
	bool ok = move_to(l, skin_find(l->skin), i, e, n);
	doc_edit_end();
	return ok;
}

int grid_prop_at(double e, double n)
{
	return prop_hit(&UI.doc, skin_find(UI.doc.skin), e, n, 0.4);
}

/* The Props tool on the mouse: the left button takes the prop under it (or places the brush's) and
 * drags it, the right button takes the prop under it away. A press to a release is one step of undo. */
static void prop_mouse(bool hovered, bool space, V2 mouse, int hx, int hz, int *hover)
{
	struct layout *l = &UI.doc;
	int skin = skin_find(l->skin);
	double e, n;
	mouse_m(mouse, &e, &n);
	double reach = fmax(0.4, S(7) / g.cell * 4);
	*hover = -1;
	if (!props_editable(l))
		return;
	if (hovered && !pd.drag)
		*hover = prop_hit(l, skin, e, n, reach);
	if (hovered && !space && !pd.drag && igIsMouseClicked_Bool(ImGuiMouseButton_Left, false)) {
		int hit = *hover;
		doc_edit_begin();
		struct prop_kind k;
		if (hit < 0 && hx >= 0) {
			hit = place_brush(l, skin, e, n);
			text_again();
		}
		if (hit >= 0) {
			UI.prop_sel = hit;
			pd.drag = true;
			pd.moving = false;
			pd.index = hit;
			pd.press = mouse;
			struct prop p;
			prop_get(l, hit, &p);
			int ki = skin_prop_find(skin, p.kind);
			bool known = ki >= 0 && skin_prop(skin, ki, &k);
			double e0, n0, e1, n1;
			prop_place(&p, known ? &k : NULL, &e0, &n0, &e1, &n1);
			pd.ge = e0 - e;
			pd.gn = n0 - n;
			pd.galong = p.face == 'N' || p.face == 'S' ? (e0 + e1) / 2 - e : (n0 + n1) / 2 - n;
		} else {
			UI.prop_sel = -1;
			doc_edit_end();
		}
	} else if (pd.drag) {
		bool down = igIsMouseDown_Nil(ImGuiMouseButton_Left);
		if (down && !pd.moving && (fabsf(mouse.x - pd.press.x) >= 3 || fabsf(mouse.y - pd.press.y) >= 3))
			pd.moving = true;
		struct prop p;
		struct prop_kind k;
		if (down && pd.moving && prop_get(l, pd.index, &p)) {
			int ki = skin_prop_find(skin, p.kind);
			if (!p.face)
				stand_at(&p, e + pd.ge, n + pd.gn);
			else if (ki >= 0 && skin_prop(skin, ki, &k))
				wall_at(&p, &k, e, n, pd.galong);
			if (prop_put(l, &p))
				text_again();
		}
		if (!down) {
			pd.drag = false;
			doc_edit_end();
		}
	}
	if (hovered && !pd.drag && igIsMouseClicked_Bool(ImGuiMouseButton_Right, false) && *hover >= 0) {
		doc_edit_begin();
		prop_remove(l, *hover);
		doc_edit_end();
		UI.prop_sel = -1;
		*hover = -1;
	}
}

/* Where the brush's prop would go under the mouse, faint. */
static void draw_prop_ghost(ImDrawList *dl, V2 mouse)
{
	int skin = skin_find(UI.doc.skin);
	struct prop_kind k;
	if (UI.prop_brush < 0 || !skin_prop(skin, UI.prop_brush, &k))
		return;
	double e, n;
	mouse_m(mouse, &e, &n);
	struct prop p = { 0 };
	snprintf(p.kind, sizeof p.kind, "%s", k.name);
	p.across = p.up = 1;
	if (k.free)
		stand_at(&p, e, n);
	else
		wall_at(&p, &k, e, n, 0);
	draw_prop(dl, &p, &k, 0.45f, 0);
}

/* ---- the Rough walls tool: a natural skin's corners as handles ---- */

/* A corner's point under the mouse: the grid's corner x,z and its point t (0 foot, 1 middle, 2 top). */
struct wall_handle {
	int x, z, t;
};

static struct {
	bool drag, moving;
	struct wall_handle h;   /* the handle taken */
	V2 press;
	double ge, gn;          /* the point from the mouse when taken (m) */
	double ms;              /* the handles drawn at the last frame */
} wd;

double grid_walls_ms(void)
{
	return wd.ms;
}

/* The handle nearest a point of the grid (m) within reach (m); where points stand together, the foot
 * before the middle before the top. */
static bool wall_hit(double e, double n, double reach, struct wall_handle *out)
{
	int nc;
	const struct rq_layout_corner *c = walls_shown(&UI.doc, &nc, NULL);
	double best = reach * reach;
	bool found = false;
	for (int i = 0; i < nc; i++)
		for (int t = 0; t < 3; t++) {
			double de = c[i].e[t] - e, dn = c[i].n[t] - n, d = de * de + dn * dn;
			if (d < best) {
				best = d;
				out->x = c[i].x;
				out->z = c[i].z;
				out->t = t;
				found = true;
			}
		}
	return found;
}

bool grid_wall_at(double e, double n, int *x, int *z, int *t)
{
	struct wall_handle h;
	if (!wall_hit(e, n, 0.8, &h))
		return false;
	*x = h.x;
	*z = h.z;
	*t = h.t;
	return true;
}

/* The left button takes a handle and drags it (one step of undo from the press to the release), the
 * right puts its corner back to the builder's draw. */
static void walls_mouse(bool hovered, bool space, V2 mouse, struct wall_handle *hover)
{
	struct layout *l = &UI.doc;
	double e, n;
	mouse_m(mouse, &e, &n);
	double reach = fmax(0.3, S(8) / g.cell * 4);
	struct wall_handle h = { -1, -1, -1 };
	bool on = hovered && !wd.drag && walls_editable(l) && wall_hit(e, n, reach, &h);
	*hover = on ? h : (struct wall_handle){ -1, -1, -1 };
	const struct rq_layout_corner *hc = on || wd.drag ? walls_corner_at(l, on ? h.x : wd.h.x, on ? h.z : wd.h.z) : NULL;
	if (hc && !space) {
		int t = on ? h.t : wd.h.t;
		igSetTooltip("Corner %d,%d, its %s: %.2f m into %s, %.2f m along the wall%s", hc->x, hc->z,
		             hc->drop ? (const char *const[]){ "edge", "middle", "bottom" }[t] : WALL_POINTS[t], hc->into[t],
		             hc->drop ? "the drop" : "the rock", hc->along[t], hc->given ? " (placed by hand)" : "");
	}
	if (hovered && !space && !wd.drag && igIsMouseClicked_Bool(ImGuiMouseButton_Left, false)) {
		const struct rq_layout_corner *c = on ? walls_corner_at(l, h.x, h.z) : NULL;
		if (c) {
			UI.wall_x = h.x;
			UI.wall_z = h.z;
			wd.drag = true;
			wd.moving = false;
			wd.h = h;
			wd.press = mouse;
			wd.ge = c->e[h.t] - e;
			wd.gn = c->n[h.t] - n;
			doc_edit_begin();
		} else {
			UI.wall_x = UI.wall_z = -1;
		}
	} else if (wd.drag) {
		bool down = igIsMouseDown_Nil(ImGuiMouseButton_Left);
		if (down && !wd.moving && (fabsf(mouse.x - wd.press.x) >= 3 || fabsf(mouse.y - wd.press.y) >= 3))
			wd.moving = true;
		if (down && wd.moving && walls_move(l, wd.h.x, wd.h.z, wd.h.t, e + wd.ge, n + wd.gn))
			text_again();
		if (!down) {
			wd.drag = false;
			doc_edit_end();
		}
	}
	if (on && igIsMouseClicked_Bool(ImGuiMouseButton_Right, false)) {
		if (walls_find(l, h.x, h.z) >= 0) {
			doc_edit_begin();
			walls_remove(l, h.x, h.z);
			doc_edit_end();
		} else {
			ui_status("The corner %d,%d is as the builder draws it.", h.x, h.z);
		}
	}
}

/* The corners: along each wall a line through its feet (where the floor ends), one through its
 * middles and one through its tops (where the top begins); at each corner its three points, the ones
 * the layout places filled, the chosen corner's ringed. Faded when the last check did not build the
 * room. */
static void draw_walls(ImDrawList *dl, const struct wall_handle *hover)
{
	int nc;
	bool stale;
	const struct rq_layout_corner *c = walls_shown(&UI.doc, &nc, &stale);
	if (!c)
		return;
	float a = stale ? 0.45f : 1;
	static int16_t at[(GRID + 1) * (GRID + 1)];
	memset(at, 0xff, sizeof at);
	for (int i = 0; i < nc; i++)
		at[c[i].x + (GRID + 1) * c[i].z] = (int16_t)i;
	const struct layout *l = &UI.doc;
	ImU32 foot = col_a(C_ACCENT_HI, a), mid = col_a(C_TEXT, 0.35f * a), top = col_a(C_TEXT, 0.75f * a);
	float wf = S(2.2f), wm = S(1), wt = S(1.5f);
	/* the walls: an edge of the grid between a floor cell and a solid one, from corner i to corner j */
	for (int i = 0; i < nc; i++) {
		int x = c[i].x, z = c[i].z;
		int j[2] = { -1, -1 };
		if (x < GRID && layout_is_floor(l, x, z) != layout_is_floor(l, x, z - 1))
			j[0] = at[x + 1 + (GRID + 1) * z];
		if (z < GRID && layout_is_floor(l, x, z) != layout_is_floor(l, x - 1, z))
			j[1] = at[x + (GRID + 1) * (z + 1)];
		for (int k = 0; k < 2; k++) {
			if (j[k] < 0)
				continue;
			const struct rq_layout_corner *o = &c[j[k]];
			ImDrawList_AddLine(dl, at_m(c[i].e[2], c[i].n[2]), at_m(o->e[2], o->n[2]), top, wt);
			ImDrawList_AddLine(dl, at_m(c[i].e[1], c[i].n[1]), at_m(o->e[1], o->n[1]), mid, wm);
			ImDrawList_AddLine(dl, at_m(c[i].e[0], c[i].n[0]), at_m(o->e[0], o->n[0]), foot, wf);
		}
	}
	if (g.cell < S(9))
		return;
	float r = g.cell * 0.11f;
	r = r < S(2.5f) ? S(2.5f) : r > S(5) ? S(5) : r;
	ImU32 ring = col_a(C_TEXT, 0.85f * a), hole = col_a(C_CHILD, a);
	ImU32 given = col_a(C_ACCENT, a), given_ring = col_a(C_ACCENT_HI, a);
	for (int i = 0; i < nc; i++) {
		const struct rq_layout_corner *k = &c[i];
		V2 p[3];
		for (int t = 0; t < 3; t++)
			p[t] = at_m(k->e[t], k->n[t]);
		bool chosen = k->x == UI.wall_x && k->z == UI.wall_z;
		ImDrawList_AddLine(dl, p[0], p[1], mid, wm);
		ImDrawList_AddLine(dl, p[1], p[2], mid, wm);
		if (chosen) {
			/* the grid's corner it stands for, and a ring round its points */
			V2 g0 = at_m(4.0 * k->x, 4.0 * k->z);
			ImDrawList_AddLine(dl, g0, p[0], col_a(C_SEL_BAR, a), S(1));
			ImDrawList_AddCircleFilled(dl, g0, S(2.5f), col_a(C_SEL_BAR, a), 0);
		}
		/* the top first, so a foot over it is the one taken */
		for (int t = 2; t >= 0; t--) {
			float rr = t == 0 ? r : r * 0.8f;
			ImDrawList_AddCircleFilled(dl, p[t], rr, k->given ? given : hole, 0);
			ImDrawList_AddCircle(dl, p[t], rr, k->given ? given_ring : ring, 0, S(1.2f));
			if (chosen)
				ImDrawList_AddCircle(dl, p[t], rr + S(2.5f), col_a(C_SEL_BAR, a), 0, S(1.5f));
			if (hover->x == k->x && hover->z == k->z && hover->t == t)
				ImDrawList_AddCircle(dl, p[t], rr + S(3.5f), col(C_ACCENT_HI), 0, S(2));
		}
	}
}

/* The game's stock room chosen as a shadow: its floor tinted where the layout is solid, its outline
 * over everything. */
static void draw_shadow(ImDrawList *dl, int skin)
{
	const unsigned char *sh;
	if (UI.shadow < 0 || stock_cells(skin, UI.shadow, &sh) < 0)
		return;
	ImU32 fill = col_a(C_ACCENT, 0.22f), edge = col_a(C_ACCENT_HI, 0.95f);
	float t = g.cell >= 12 ? S(2) : S(1.5f);
	for (int z = 0; z < GRID; z++)
		for (int x = 0; x < GRID; x++) {
			if (!sh[x + GRID * z])
				continue;
			V2 a = cell_min(x, z), b = v2(a.x + g.cell, a.y + g.cell);
			if (b.x < g.a.x || a.x > g.b.x || b.y < g.a.y || a.y > g.b.y)
				continue;
			if (UI.doc.cell[x + GRID * z] == '#')
				ImDrawList_AddRectFilled(dl, a, b, fill, 0, 0);
			/* an edge where the next cell is not the room's floor (north is up: z + 1) */
			if (z == GRID - 1 || !sh[x + GRID * (z + 1)])
				ImDrawList_AddLine(dl, a, v2(b.x, a.y), edge, t);
			if (z == 0 || !sh[x + GRID * (z - 1)])
				ImDrawList_AddLine(dl, v2(a.x, b.y), b, edge, t);
			if (x == 0 || !sh[x - 1 + GRID * z])
				ImDrawList_AddLine(dl, a, v2(a.x, b.y), edge, t);
			if (x == GRID - 1 || !sh[x + 1 + GRID * z])
				ImDrawList_AddLine(dl, v2(b.x, a.y), b, edge, t);
		}
}

static void draw_cells(ImDrawList *dl, int skin)
{
	const struct layout *l = &UI.doc;
	ImU32 solid = col(C_PAGE), solid_in = col_a(C_RAISE, 0.55f);
	for (int z = 0; z < GRID; z++) {
		for (int x = 0; x < GRID; x++) {
			V2 a = cell_min(x, z), b = v2(a.x + g.cell, a.y + g.cell);
			if (b.x < g.a.x || a.x > g.b.x || b.y < g.a.y || a.y > g.b.y)
				continue;
			int i = x + GRID * z;
			bool in = x >= SQUARE_LO && x <= SQUARE_HI && z >= SQUARE_LO && z <= SQUARE_HI;
			if (l->cell[i] == '#') {
				ImDrawList_AddRectFilled(dl, a, b, in ? solid_in : solid, 0, 0);
				continue;
			}
			int t = layout_cell_tile(l, skin, x, z);
			if (t < 0 && l->cell[i] == '.' && skin_floors(skin) == 0)
				t = 0;   /* a skin RQ MOD refuses or has not: its floor plain, not marked unknown */
			ImU32 c = tile_colour(skin, t);
			char lv = l->level[i];
			if (lv >= '1' && lv <= '9') {
				/* higher floors lighter */
				float k = (float)(lv - '0') / 9.0f * 0.45f;
				ImVec4_c v = igColorConvertU32ToFloat4(c);
				v.x += (1 - v.x) * k;
				v.y += (1 - v.y) * k;
				v.z += (1 - v.z) * k;
				c = igColorConvertFloat4ToU32(v);
			}
			ImDrawList_AddRectFilled(dl, a, b, c, 0, 0);
			if (g.cell >= 13) {
				char ch[2] = { l->cell[i], 0 };
				char way = ramp_way(lv);
				if (way)
					arrow(dl, a, way, 0.32f, IM_COL32(30, 24, 16, 200));
				else if (lv != '0') {
					char d[2] = { lv, 0 };
					text_mid(dl, a, g.cell * 0.62f, IM_COL32(30, 24, 16, 230), d);
				} else if (ch[0] != '.' && g.cell >= 18) {
					ImDrawList_AddText_FontPtr(dl, F_MONO, g.cell * 0.42f, v2(a.x + 2, a.y + 1), IM_COL32(30, 24, 16, 170),
					                           ch, NULL, 0, NULL);
				}
			} else if (ramp_way(lv)) {
				arrow(dl, a, ramp_way(lv), 0.3f, IM_COL32(30, 24, 16, 200));
			}
		}
	}
	/* two patches of one tile side by side: the border between them, as the skin draws one */
	if (g.cell >= 7) {
		ImU32 edge = IM_COL32(30, 24, 16, 200);
		for (int z = 0; z < GRID; z++)
			for (int x = 0; x < GRID; x++) {
				int i = x + GRID * z;
				if (l->cell[i] == '#')
					continue;
				int t = layout_cell_tile(l, skin, x, z);
				V2 a = cell_min(x, z);
				if (x + 1 < GRID && l->cell[i + 1] != '#' && l->cell[i + 1] != l->cell[i]
				    && layout_cell_tile(l, skin, x + 1, z) == t)
					ImDrawList_AddLine(dl, v2(a.x + g.cell, a.y), v2(a.x + g.cell, a.y + g.cell), edge, S(2));
				if (z + 1 < GRID && l->cell[i + GRID] != '#' && l->cell[i + GRID] != l->cell[i]
				    && layout_cell_tile(l, skin, x, z + 1) == t)
					ImDrawList_AddLine(dl, a, v2(a.x + g.cell, a.y), edge, S(2));
			}
	}
	/* the lines between cells, stronger every 10 */
	if (g.cell >= 7) {
		ImU32 thin = col_a(C_TEXT, 0.07f), thick = col_a(C_TEXT, 0.18f);
		for (int k = 0; k <= GRID; k++) {
			V2 p = cell_min(k, GRID - 1), q = cell_min(0, GRID - 1 - k);
			ImDrawList_AddLine(dl, v2(p.x, g.o.y), v2(p.x, g.o.y + GRID * g.cell), k % 10 ? thin : thick, 1);
			ImDrawList_AddLine(dl, v2(g.o.x, q.y + g.cell), v2(g.o.x + GRID * g.cell, q.y + g.cell),
			                   (GRID - k) % 10 ? thin : thick, 1);
		}
	}
	/* the game's square */
	V2 sa = cell_min(SQUARE_LO, SQUARE_HI), sb = cell_min(SQUARE_HI, SQUARE_LO);
	ImDrawList_AddRect(dl, sa, v2(sb.x + g.cell, sb.y + g.cell), col_a(C_ACCENT, 0.8f), 0, S(1.5f), 0);
}

static void draw_marks(ImDrawList *dl)
{
	const struct layout *l = &UI.doc;
	ImU32 exit_c = IM_COL32(90, 200, 230, 255), start_c = IM_COL32(120, 210, 110, 255), spot_c = IM_COL32(240, 190, 80, 255);
	ImU32 ink = IM_COL32(16, 20, 18, 255);
	for (int s = 0; s < 4; s++) {
		if (!l->has_exit[s])
			continue;
		static const int dx[4] = { 0, 0, -1, 1 }, dz[4] = { -1, 1, 0, 0 };
		V2 a = cell_min(l->ex[s], l->ez[s]);
		ImDrawList_AddRectFilled(dl, v2(a.x + 1, a.y + 1), v2(a.x + g.cell - 1, a.y + g.cell - 1), col_a(C_PAGE, 0.35f), 0, 0);
		arrow(dl, a, SIDE_CHARS[s], 0.42f, exit_c);
		int ax = l->ex[s] + dx[s], az = l->ez[s] + dz[s];
		if (in_grid(ax, az)) {
			V2 b = cell_min(ax, az);
			ImDrawList_AddRect(dl, v2(b.x + 2, b.y + 2), v2(b.x + g.cell - 2, b.y + g.cell - 2), exit_c, 0, S(1.5f), 0);
		}
		if (g.cell >= 22) {
			char t[2] = { SIDE_CHARS[s], 0 };
			ImDrawList_AddText_FontPtr(dl, F_BOLD, g.cell * 0.4f, v2(a.x + 2, a.y + 1), ink, t, NULL, 0, NULL);
		}
	}
	for (int i = 0; i < l->nwide; i++) {
		V2 a = cell_min(l->wide[i][0], l->wide[i][1]);
		V2 c = v2(a.x + g.cell / 2, a.y + g.cell / 2);
		ImDrawList_AddCircle(dl, c, g.cell * 0.42f, spot_c, 0, S(2.5f));
		if (g.cell >= 16) {
			char t[8];
			snprintf(t, sizeof t, "W%d", i + 1);
			text_mid(dl, a, g.cell * 0.38f, spot_c, t);
		}
	}
	for (int i = 0; i < l->nspots; i++) {
		V2 a = cell_min(l->spots[i][0], l->spots[i][1]);
		V2 c = v2(a.x + g.cell / 2, a.y + g.cell / 2);
		ImDrawList_AddCircleFilled(dl, c, g.cell * 0.3f, spot_c, 0);
		if (g.cell >= 16) {
			char t[8];
			snprintf(t, sizeof t, "%d", i + 1);
			text_mid(dl, a, g.cell * 0.36f, ink, t);
		}
	}
	if (l->has_start) {
		V2 a = cell_min(l->sx, l->sz);
		V2 c = v2(a.x + g.cell / 2, a.y + g.cell / 2);
		ImDrawList_AddCircleFilled(dl, c, g.cell * 0.44f, start_c, 0);
		arrow(dl, a, l->facing ? l->facing : 'S', 0.3f, ink);
	}
}

static void draw_problems(ImDrawList *dl)
{
	ImU32 bad = col(C_BAD);
	for (int z = 0; z < GRID; z++)
		for (int x = 0; x < GRID; x++)
			if (UI.check.bad[x + GRID * z]) {
				V2 a = cell_min(x, z);
				ImDrawList_AddRect(dl, a, v2(a.x + g.cell, a.y + g.cell), bad, 0, S(2.5f), 0);
			}
	if (UI.sel_x >= 0) {
		float t = (float)(UI.frame - UI.sel_frame);
		float k = t < 90 ? 0.5f + 0.5f * sinf(t * 0.25f) : 1;
		V2 a = cell_min(UI.sel_x, UI.sel_z);
		float m = S(3);
		ImDrawList_AddRect(dl, v2(a.x - m, a.y - m), v2(a.x + g.cell + m, a.y + g.cell + m), col_a(C_ACCENT_HI, 0.4f + 0.6f * k),
		                   2, S(3), 0);
	}
}

/* The cells a line or a box from the stroke's start would take, outlined. */
static void draw_preview(ImDrawList *dl, int x1, int z1)
{
	ImU32 c = g.erase ? col_a(C_BAD, 0.9f) : col_a(C_TEXT, 0.9f);
	if (!g.stroke || (g.shape != SHAPE_LINE && g.shape != SHAPE_BOX)) {
		if (x1 >= 0) {
			V2 a = cell_min(x1, z1);
			ImDrawList_AddRect(dl, a, v2(a.x + g.cell, a.y + g.cell), c, 0, S(2), 0);
		}
		return;
	}
	if (g.shape == SHAPE_BOX) {
		int xa = g.x0 < x1 ? g.x0 : x1, xb = g.x0 < x1 ? x1 : g.x0, za = g.z0 < z1 ? g.z0 : z1, zb = g.z0 < z1 ? z1 : g.z0;
		V2 a = cell_min(xa, zb), b = cell_min(xb, za);
		ImDrawList_AddRectFilled(dl, a, v2(b.x + g.cell, b.y + g.cell), col_a(g.erase ? C_BAD : C_TEXT, 0.18f), 0, 0);
		ImDrawList_AddRect(dl, a, v2(b.x + g.cell, b.y + g.cell), c, 0, S(2), 0);
		return;
	}
	int x0 = g.x0, z0 = g.z0;
	int dx = abs(x1 - x0), dz = -abs(z1 - z0), sx = x0 < x1 ? 1 : -1, sz = z0 < z1 ? 1 : -1, err = dx + dz;
	for (;;) {
		V2 a = cell_min(x0, z0);
		ImDrawList_AddRectFilled(dl, a, v2(a.x + g.cell, a.y + g.cell), col_a(g.erase ? C_BAD : C_TEXT, 0.3f), 0, 0);
		if (x0 == x1 && z0 == z1)
			break;
		int e2 = 2 * err;
		if (e2 >= dz) {
			err += dz;
			x0 += sx;
		}
		if (e2 <= dx) {
			err += dx;
			z0 += sz;
		}
	}
}

static void draw_axes(ImDrawList *dl)
{
	if (g.cell * 5 < S(22))
		return;
	ImU32 c = col_a(C_TEXT, 0.55f);
	float fs = S(12);
	for (int k = 0; k < GRID; k += 5) {
		char t[8];
		snprintf(t, sizeof t, "%d", k);
		V2 a = cell_min(k, GRID - 1);
		float y = a.y - fs - S(2);
		if (y < g.a.y)
			y = g.a.y + S(1);
		ImDrawList_AddText_FontPtr(dl, F_UI, fs, v2(a.x + S(2), y), c, t, NULL, 0, NULL);
		V2 b = cell_min(0, k);
		float x = b.x - S(20);
		if (x < g.a.x)
			x = g.a.x + S(1);
		ImDrawList_AddText_FontPtr(dl, F_UI, fs, v2(x, b.y + (g.cell - fs) / 2), c, t, NULL, 0, NULL);
	}
}

void grid_draw(void)
{
	ImGuiIO *io = igGetIO_Nil();
	g.a = igGetCursorScreenPos();
	V2 size = igGetContentRegionAvail();
	if (size.x < 10 || size.y < 10)
		return;
	g.b = v2(g.a.x + size.x, g.a.y + size.y);
	if (UI.fit_room) {
		/* the room's floor and markers with 3 cells round them, 16 cells across at least */
		int x0 = GRID, z0 = GRID, x1 = -1, z1 = -1;
		for (int z = 0; z < GRID; z++)
			for (int x = 0; x < GRID; x++)
				if (layout_is_floor(&UI.doc, x, z) || layout_mark_at(&UI.doc, x, z, NULL)) {
					if (x < x0) x0 = x;
					if (x > x1) x1 = x;
					if (z < z0) z0 = z;
					if (z > z1) z1 = z;
				}
		UI.fit_room = false;
		if (x1 < 0) {
			UI.fit = true;
		} else {
			UI.fit = false;
			float span = (float)((x1 - x0 > z1 - z0 ? x1 - x0 : z1 - z0) + 1 + 6);
			if (span < 16)
				span = 16;
			float k = (size.x < size.y ? size.x : size.y) - S(48);
			UI.zoom = k / span / CORE.scale;
			if (UI.zoom > 40)
				UI.zoom = 40;
			UI.pan_x = -((x0 + x1 + 1) / 2.0f - GRID / 2.0f) * UI.zoom;
			UI.pan_y = ((z0 + z1 + 1) / 2.0f - GRID / 2.0f) * UI.zoom;
		}
	}
	if (UI.fit) {
		float k = (size.x < size.y ? size.x : size.y) - S(48);
		UI.zoom = k / GRID / CORE.scale;
		UI.pan_x = UI.pan_y = 0;
		UI.fit = false;
	}
	if (UI.zoom < 4)
		UI.zoom = 4;
	if (UI.zoom > 64)
		UI.zoom = 64;
	g.cell = UI.zoom * CORE.scale;
	V2 mid = v2((g.a.x + g.b.x) / 2 + UI.pan_x * CORE.scale, (g.a.y + g.b.y) / 2 + UI.pan_y * CORE.scale);
	g.o = v2(mid.x - GRID * g.cell / 2, mid.y - GRID * g.cell / 2);

	igInvisibleButton("##grid", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight
	                  | ImGuiButtonFlags_MouseButtonMiddle);
	bool hovered = igIsItemHovered(0);
	V2 mouse = igGetMousePos();
	int hx = -1, hz = -1;
	if (hovered || g.stroke)
		cell_under(mouse, &hx, &hz);
	if (!UI.shot || hx >= 0) {
		UI.hover_x = hx;
		UI.hover_z = hz;
	}

	/* the view: the wheel zooms about the mouse, the middle button (or Space and the left) moves it */
	bool space = igIsKeyDown_Nil(ImGuiKey_Space);
	if (hovered && io->MouseWheel != 0) {
		float old = UI.zoom, nz = old * powf(1.15f, io->MouseWheel);
		if (nz < 4) nz = 4;
		if (nz > 64) nz = 64;
		/* the point under the mouse stays */
		float mx = (mouse.x - mid.x) / CORE.scale, my = (mouse.y - mid.y) / CORE.scale;
		UI.pan_x -= mx * (nz / old - 1);
		UI.pan_y -= my * (nz / old - 1);
		UI.zoom = nz;
	}
	if ((igIsItemActive() && igIsMouseDown_Nil(ImGuiMouseButton_Middle)) || (igIsItemActive() && space && !g.stroke)) {
		UI.pan_x += io->MouseDelta.x / CORE.scale;
		UI.pan_y += io->MouseDelta.y / CORE.scale;
	}

	/* the props: taken, placed and dragged by the mouse; else a stroke */
	int prop_hover = -1;
	struct wall_handle wall_hover = { -1, -1, -1 };
	bool props = UI.tool == TOOL_PROP && !g.stroke;
	bool walls = UI.tool == TOOL_WALL && !g.stroke;
	if (props)
		prop_mouse(hovered, space, mouse, hx, hz, &prop_hover);
	else if (walls)
		walls_mouse(hovered, space, mouse, &wall_hover);
	else if (hovered && !space && hx >= 0 && !g.stroke
	    && (igIsMouseClicked_Bool(ImGuiMouseButton_Left, false) || igIsMouseClicked_Bool(ImGuiMouseButton_Right, false))) {
		g.stroke = true;
		g.erase = igIsMouseClicked_Bool(ImGuiMouseButton_Right, false);
		g.tool = UI.tool;
		g.shape = UI.tool == TOOL_PAINT || UI.tool == TOOL_HEIGHT ? UI.shape : SHAPE_CELL;
		g.x0 = g.lx = hx;
		g.z0 = g.lz = hz;
		doc_edit_begin();
		if (g.shape == SHAPE_CELL || g.shape == SHAPE_FILL) {
			shape_cells(g.tool, g.shape, hx, hz, hx, hz, g.erase);
			free(UI.text);
			UI.text = layout_write(&UI.doc);
		}
	} else if (g.stroke) {
		bool down = igIsMouseDown_Nil(g.erase ? ImGuiMouseButton_Right : ImGuiMouseButton_Left);
		if (g.shape == SHAPE_CELL && hx >= 0 && (hx != g.lx || hz != g.lz) && down) {
			line_cells(g.tool, g.lx, g.lz, hx, hz, g.erase);
			g.lx = hx;
			g.lz = hz;
			free(UI.text);
			UI.text = layout_write(&UI.doc);
		}
		if (!down) {
			if ((g.shape == SHAPE_LINE || g.shape == SHAPE_BOX) && hx >= 0)
				shape_cells(g.tool, g.shape, g.x0, g.z0, hx, hz, g.erase);
			g.stroke = false;
			walls_after_cells();
			if (doc_edit_end())
				UI.sel_x = UI.sel_z = -1;
		}
	}

	ImDrawList *dl = igGetWindowDrawList();
	ImDrawList_PushClipRect(dl, g.a, g.b, true);
	ImDrawList_AddRectFilled(dl, g.a, g.b, col(C_CHILD), 0, 0);
	int skin = skin_find(UI.doc.skin);
	draw_cells(dl, skin);
	draw_shadow(dl, skin);
	Uint64 t0 = SDL_GetPerformanceCounter();
	draw_props(dl, skin, prop_hover);
	g.props_ms = (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency();
	draw_marks(dl);
	draw_problems(dl);
	if (UI.tool == TOOL_WALL) {
		t0 = SDL_GetPerformanceCounter();
		draw_walls(dl, &wall_hover);
		wd.ms = (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency();
	}
	if (walls) {
		/* the handles are the tool's cursor */
	} else if (props) {
		if (hx >= 0 && hovered && prop_hover < 0 && !pd.drag && !space)
			draw_prop_ghost(dl, mouse);
	} else if (hx >= 0 || g.stroke)
		draw_preview(dl, hx, hz);
	else if (UI.look_x >= 0) {
		/* the cell under the mouse in the 3D view */
		V2 a = cell_min(UI.look_x, UI.look_z);
		ImDrawList_AddRect(dl, v2(a.x - 1, a.y - 1), v2(a.x + g.cell + 1, a.y + g.cell + 1), IM_COL32(0, 0, 0, 200), 0, S(4), 0);
		ImDrawList_AddRect(dl, a, v2(a.x + g.cell, a.y + g.cell), col(C_ACCENT_HI), 0, S(2), 0);
	}
	draw_axes(dl);
	ImDrawList_PopClipRect(dl);
}
