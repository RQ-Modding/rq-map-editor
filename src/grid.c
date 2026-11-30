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
} g;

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

	/* a stroke */
	if (hovered && !space && hx >= 0 && !g.stroke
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
	draw_marks(dl);
	draw_problems(dl);
	if (hx >= 0 || g.stroke)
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
