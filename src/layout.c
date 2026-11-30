/* A layout: read from its text into the grid of 50 by 50 cells the window paints, and written back
 * in the editor's one layout.
 *
 * The rows are placed as RQ MOD's builder places them (rq_layout.c's read_layout): "at" the first
 * row's first cell, else the middle of the grid. A key the editor cannot read into the grid (a start
 * that is not a cell, levels of another shape) is kept as the file gives it and written back so, so
 * RQ MOD's problem with it stays where it was; a key RQ MOD does not know is kept too, after the
 * others. The editor writes its keys in one order, a row of cells a line, the rows cropped to the
 * floor cells with one solid cell round them. */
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

const char SIDE_CHARS[4] = { 'N', 'S', 'E', 'W' };
const char *const KEY_NAMES[K_COUNT] = {
	"$schema", "skin", "at", "cells", "levels", "tiles", "props", "scatter", "rough", "seed", "corners", "start", "exits",
	"spots", "wide",
};

/* ---- the skins: RQ MOD's, then the mod's skin files ---- */

#define MAX_MOD_SKINS 32
static struct mod_skin {
	char rel[512];             /* skins/crypt.json */
	long long mtime, size;
	struct rq_layout *l;       /* as RQ MOD's builder reads it alone; NULL when it refuses it */
	char why[400];             /* its first error */
	char title[160];           /* "Crypt (skins/crypt.json)" */
	double ms;                 /* what reading it took */
} mod_skins[MAX_MOD_SKINS];
static int nmod_skins, skins_gen;
static char mod_skins_dir[1024];

static int nbuilt(void)
{
	static int n = -1;
	if (n < 0)
		for (n = 0; rq_layout_skin_name(n); n++)
			;
	return n;
}

int skin_count(void)
{
	return nbuilt() + nmod_skins;
}

const char *skin_name(int i)
{
	if (i >= 0 && i < nbuilt())
		return rq_layout_skin_name(i);
	return i >= nbuilt() && i < skin_count() ? mod_skins[i - nbuilt()].rel : NULL;
}

int skin_find(const char *name)
{
	for (int i = 0; name && i < skin_count(); i++)
		if (!strcmp(skin_name(i), name))
			return i;
	return -1;
}

bool skin_own(int i)
{
	return i >= nbuilt() && i < skin_count();
}

const char *skin_refused(int i)
{
	return skin_own(i) && !mod_skins[i - nbuilt()].l ? mod_skins[i - nbuilt()].why : NULL;
}

int skins_generation(void)
{
	return skins_gen;
}

double skin_read_ms(int i)
{
	return skin_own(i) ? mod_skins[i - nbuilt()].ms : 0;
}

const char *skins_mod_dir(void)
{
	return mod_skins_dir;
}

static const struct rq_layout *own_of(int i)
{
	return skin_own(i) ? mod_skins[i - nbuilt()].l : NULL;
}

bool skin_rq(int i, struct rq_layout_skin *s)
{
	if (i >= 0 && i < nbuilt())
		return rq_layout_skin(i, s);
	struct rq_layout_own o;
	const struct rq_layout *l = own_of(i);
	return l && rq_layout_own(l, &o, s);
}

static bool skin_info(int i, struct rq_layout_skin *s)
{
	return skin_rq(i, s);
}

bool skin_prop_rq(int i, int k, struct rq_layout_prop_info *p)
{
	if (i >= 0 && i < nbuilt())
		return rq_layout_skin_prop(i, k, p);
	const struct rq_layout *l = own_of(i);
	return l && rq_layout_own_prop(l, k, p);
}

int skin_base(int i)
{
	struct rq_layout_own o;
	const struct rq_layout *l = own_of(i);
	return i >= 0 && i < nbuilt() ? i : l && rq_layout_own(l, &o, NULL) ? o.base : -1;
}

/* "skins/crypt.json" as "Crypt (skins/crypt.json)". */
static void own_title(const char *rel, char *out, size_t n)
{
	const char *b = strrchr(rel, '/');
	char stem[96];
	snprintf(stem, sizeof stem, "%s", b ? b + 1 : rel);
	size_t k = strlen(stem);
	if (k > 5 && !strcasecmp(stem + k - 5, ".json"))
		stem[k - 5] = 0;
	bool up = true;
	for (char *c = stem; *c; c++) {
		if (*c == '-' || *c == '_') {
			*c = ' ';
			up = true;
			continue;
		}
		if (up && *c >= 'a' && *c <= 'z')
			*c = (char)(*c - 32);
		up = false;
	}
	char path[96];
	snprintf(path, sizeof path, "%s", rel);
	snprintf(out, n, "%s (%s)", stem, path);
}

static void read_mod_skin(struct mod_skin *m, const char *dir)
{
	struct rq_glb_report rep = { 0 };
	Uint64 t0 = SDL_GetPerformanceCounter();
	rb3d_layout_mod_folder(dir);
	m->l = rq_layout_read_skin(m->rel, check_game(), &rep);
	rb3d_layout_mod_folder(NULL);
	m->ms = (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency();
	m->why[0] = 0;
	for (int i = 0; i < rep.nproblems && !m->why[0]; i++)
		if (rep.problems[i].error)
			snprintf(m->why, sizeof m->why, "%s", rep.problems[i].text);
	if (!m->l && !m->why[0])
		snprintf(m->why, sizeof m->why, "RQ MOD's builder refuses it");
	rq_glb_report_free(&rep);
	own_title(m->rel, m->title, sizeof m->title);
}

void skins_scan(const char *dir, int n, const char *const *rels, const long long *mtimes, const long long *sizes)
{
	static struct mod_skin was[MAX_MOD_SKINS];
	bool kept[MAX_MOD_SKINS] = { false };
	int nwas = nmod_skins;
	bool same_dir = dir && !strcmp(dir, mod_skins_dir);
	memcpy(was, mod_skins, sizeof was);
	memset(mod_skins, 0, sizeof mod_skins);
	nmod_skins = 0;
	bool changed = !same_dir || n != nwas;
	for (int i = 0; dir && i < n && nmod_skins < MAX_MOD_SKINS; i++) {
		struct mod_skin *m = &mod_skins[nmod_skins++];
		int k = -1;
		for (int j = 0; same_dir && j < nwas && k < 0; j++)
			if (!kept[j] && !strcmp(was[j].rel, rels[i]) && was[j].mtime == mtimes[i] && was[j].size == sizes[i])
				k = j;
		if (k >= 0) {
			*m = was[k];
			kept[k] = true;
			continue;
		}
		snprintf(m->rel, sizeof m->rel, "%s", rels[i]);
		m->mtime = mtimes[i];
		m->size = sizes[i];
		read_mod_skin(m, dir);
		changed = true;
	}
	for (int j = 0; j < nwas; j++)
		if (!kept[j])
			rq_layout_free(was[j].l);
	snprintf(mod_skins_dir, sizeof mod_skins_dir, "%s", dir ? dir : "");
	if (changed)
		skins_gen++;
}

bool skin_rough(int i)
{
	struct rq_layout_skin s;
	return skin_info(i, &s) && s.rough;
}

int skin_floors(int i)
{
	struct rq_layout_skin s;
	return skin_info(i, &s) ? s.nfloors : 0;
}

int skin_kind(int i)
{
	struct rq_layout_skin s;
	return skin_info(i, &s) ? s.kind : 0;
}

static bool floor_rq(int i, int k, struct rq_layout_tile_info *t)
{
	if (i >= 0 && i < nbuilt())
		return rq_layout_skin_floor(i, k, t);
	const struct rq_layout *l = own_of(i);
	return l && rq_layout_own_floor(l, k, t);
}

const char *skin_floor_name(int i, int k)
{
	struct rq_layout_tile_info t;
	return floor_rq(i, k, &t) ? t.name : NULL;
}

const char *skin_floor_pattern(int i, int k)
{
	struct rq_layout_tile_info t;
	return floor_rq(i, k, &t) ? t.pattern : NULL;
}

/* "malgrid-x-deep" as "Malgrid X Deep". */
const char *skin_title(int i)
{
	static char titles[64][48];
	if (skin_own(i))
		return mod_skins[i - nbuilt()].title;
	const char *name = skin_name(i);
	if (!name || i >= 64)
		return name ? name : "";
	char *t = titles[i];
	if (t[0])
		return t;
	size_t k = 0;
	bool up = true;
	for (const char *c = name; *c && k + 1 < sizeof titles[i]; c++) {
		if (*c == '-') {
			t[k++] = ' ';
			up = true;
			continue;
		}
		t[k++] = up && *c >= 'a' && *c <= 'z' ? (char)(*c - 32) : *c;
		up = false;
	}
	t[k] = 0;
	return t;
}

/* ---- the layout ---- */

void layout_init(struct layout *l, const char *skin)
{
	memset(l, 0, sizeof *l);
	snprintf(l->skin, sizeof l->skin, "%s", skin ? skin : "castle");
	memset(l->cell, '#', sizeof l->cell);
	memset(l->level, '0', sizeof l->level);
}

void layout_free(struct layout *l)
{
	cJSON_Delete(l->props);
	cJSON_Delete(l->scatter);
	cJSON_Delete(l->rough);
	cJSON_Delete(l->seed);
	cJSON_Delete(l->corners);
	cJSON_Delete(l->extra);
	for (int k = 0; k < K_COUNT; k++)
		cJSON_Delete(l->raw[k]);
	memset(l, 0, sizeof *l);
}

bool layout_is_floor(const struct layout *l, int x, int z)
{
	return x >= 0 && x < GRID && z >= 0 && z < GRID && l->cell[x + GRID * z] != '#';
}

int layout_floor_count(const struct layout *l)
{
	int n = 0;
	for (int i = 0; i < GRID * GRID; i++)
		n += l->cell[i] != '#';
	return n;
}

bool layout_uses_levels(const struct layout *l)
{
	for (int i = 0; i < GRID * GRID; i++)
		if (l->cell[i] != '#' && l->level[i] != '0')
			return true;
	return false;
}

int layout_cell_tile(const struct layout *l, int skin, int x, int z)
{
	if (!layout_is_floor(l, x, z))
		return -1;
	unsigned char ch = (unsigned char)l->cell[x + GRID * z];
	if (ch >= 128)
		return -1;
	const char *name = l->tile[ch][0] ? l->tile[ch] : ch == '.' ? skin_floor_name(skin, 0) : NULL;
	if (!name)
		return -1;
	for (int k = 0; k < skin_floors(skin); k++)
		if (!strcmp(skin_floor_name(skin, k), name))
			return k;
	return -1;
}

static bool char_used(const struct layout *l, char ch)
{
	if (l->tile[(unsigned char)ch][0])
		return true;
	for (int i = 0; i < GRID * GRID; i++)
		if (l->cell[i] == ch)
			return true;
	return false;
}

char layout_tile_char(struct layout *l, int skin, int k, bool fresh)
{
	const char *name = skin_floor_name(skin, k);
	if (!name)
		return 0;
	if (!fresh) {
		if (k == 0 && !l->tile['.'][0])
			return '.';
		for (int c = 33; c < 127; c++)
			if (!strcmp(l->tile[c], name))
				return (char)c;
	}
	/* a new character: the name's first letter, its capital, then any letter or digit left */
	char want[2 + 26 * 2 + 10];
	size_t n = 0;
	if (name[0] >= 'a' && name[0] <= 'z') {
		want[n++] = name[0];
		want[n++] = (char)(name[0] - 32);
	}
	for (char c = 'a'; c <= 'z'; c++)
		want[n++] = c;
	for (char c = 'A'; c <= 'Z'; c++)
		want[n++] = c;
	for (char c = '0'; c <= '9'; c++)
		want[n++] = c;
	for (size_t i = 0; i < n; i++) {
		char c = want[i];
		if (c == '.' || c == '#' || char_used(l, c))
			continue;
		snprintf(l->tile[(unsigned char)c], sizeof l->tile[0], "%s", name);
		cJSON_Delete(l->raw[K_TILES]);
		l->raw[K_TILES] = NULL;
		return c;
	}
	return 0;
}

int layout_set_skin(struct layout *l, const char *skin)
{
	int s = skin_find(skin);
	snprintf(l->skin, sizeof l->skin, "%s", skin);
	cJSON_Delete(l->raw[K_SKIN]);
	l->raw[K_SKIN] = NULL;
	for (int c = 0; c < 128; c++) {
		if (!l->tile[c][0])
			continue;
		bool has = false;
		for (int k = 0; k < skin_floors(s); k++)
			has |= !strcmp(skin_floor_name(s, k), l->tile[c]);
		if (has)
			continue;
		l->tile[c][0] = 0;
		if (c != '.')
			for (int i = 0; i < GRID * GRID; i++)
				if (l->cell[i] == (char)c)
					l->cell[i] = '.';
	}
	/* a natural skin's floor is all at 0 m */
	if (skin_rough(s))
		memset(l->level, '0', sizeof l->level);
	/* "scatter" says nothing on a skin that scatters nothing */
	if (!skin_scatters(s)) {
		cJSON_Delete(l->scatter);
		l->scatter = NULL;
	}
	return props_editable(l) ? props_keep_skin(l, s) : 0;
}

int layout_mark_at(const struct layout *l, int x, int z, int *index)
{
	if (index)
		*index = -1;
	if (l->has_start && l->sx == x && l->sz == z)
		return 'S';
	for (int s = 0; s < 4; s++)
		if (l->has_exit[s] && l->ex[s] == x && l->ez[s] == z)
			return s == SIDE_S ? 's' : SIDE_CHARS[s];
	for (int i = 0; i < l->nwide; i++)
		if (l->wide[i][0] == x && l->wide[i][1] == z) {
			if (index)
				*index = i;
			return 'w';
		}
	for (int i = 0; i < l->nspots; i++)
		if (l->spots[i][0] == x && l->spots[i][1] == z) {
			if (index)
				*index = i;
			return 'p';
		}
	return 0;
}

void layout_remove_mark(struct layout *l, int x, int z)
{
	if (l->has_start && l->sx == x && l->sz == z) {
		l->has_start = false;
		cJSON_Delete(l->raw[K_START]);
		l->raw[K_START] = NULL;
	}
	for (int s = 0; s < 4; s++)
		if (l->has_exit[s] && l->ex[s] == x && l->ez[s] == z) {
			l->has_exit[s] = false;
			cJSON_Delete(l->raw[K_EXITS]);
			l->raw[K_EXITS] = NULL;
		}
	for (int i = 0; i < l->nwide; i++)
		if (l->wide[i][0] == x && l->wide[i][1] == z) {
			memmove(l->wide[i], l->wide[i + 1], (size_t)(l->nwide - i - 1) * sizeof l->wide[0]);
			l->nwide--;
			i--;
		}
	for (int i = 0; i < l->nspots; i++)
		if (l->spots[i][0] == x && l->spots[i][1] == z) {
			memmove(l->spots[i], l->spots[i + 1], (size_t)(l->nspots - i - 1) * sizeof l->spots[0]);
			l->nspots--;
			i--;
		}
}

/* ---- reading ---- */

char *layout_read_file(const char *path, size_t *len, char *why, size_t n)
{
	size_t size = 0;
	uint8_t *raw = file_read(path, &size);
	if (!raw) {
		/* libsys4's file_read gives an empty file as no file; RQ MOD reads it and says it is empty */
		FILE *f = file_open_utf8(path, "rb");
		bool empty = f && fseek(f, 0, SEEK_END) == 0 && ftell(f) == 0;
		if (f)
			fclose(f);
		if (!empty) {
			snprintf(why, n, "the file could not be read");
			return NULL;
		}
		raw = xmalloc(1);
		size = 0;
	}
	/* RQ MOD reads a mod's file up to 64 MB and its builder refuses a layout over 1 MB in its own
	 * words, so the editor reads as much and lets the check say it. */
	if (size > LAYOUT_READ_MAX) {
		free(raw);
		snprintf(why, n, "the file is %.1f MB: the most is %u MB", size / 1048576.0, LAYOUT_READ_MAX / 1048576u);
		return NULL;
	}
	size_t skip = size >= 3 && raw[0] == 0xEF && raw[1] == 0xBB && raw[2] == 0xBF ? 3 : 0;
	char *text = xmalloc(size - skip + 1);
	memcpy(text, raw + skip, size - skip);
	text[size - skip] = 0;
	free(raw);
	if (len)
		*len = size - skip;
	return text;
}

static bool json_whole(const cJSON *v, int *out)
{
	if (!cJSON_IsNumber(v) || v->valuedouble != (double)(int)v->valuedouble)
		return false;
	*out = (int)v->valuedouble;
	return true;
}

/* A cell as the builder takes one: [x, z], [x, z, "N"] (with facing), { "x", "z", "facing" }. */
static bool read_cell(const cJSON *v, int *x, int *z, char *facing)
{
	const cJSON *jx = NULL, *jz = NULL, *jf = NULL;
	if (cJSON_IsArray(v)) {
		int n = cJSON_GetArraySize(v);
		if (n != 2 && !(n == 3 && facing))
			return false;
		jx = cJSON_GetArrayItem(v, 0);
		jz = cJSON_GetArrayItem(v, 1);
		jf = n == 3 ? cJSON_GetArrayItem(v, 2) : NULL;
	} else if (cJSON_IsObject(v)) {
		for (const cJSON *k = v->child; k; k = k->next) {
			if (!strcmp(k->string, "x"))
				jx = k;
			else if (!strcmp(k->string, "z"))
				jz = k;
			else if (facing && !strcmp(k->string, "facing"))
				jf = k;
			else
				return false;
		}
	} else {
		return false;
	}
	if (!jx || !jz || !json_whole(jx, x) || !json_whole(jz, z) || *x < 0 || *x >= GRID || *z < 0 || *z >= GRID)
		return false;
	if (facing) {
		*facing = 0;
		if (jf) {
			if (!cJSON_IsString(jf) || strlen(jf->valuestring) != 1 || !strchr("NESW", jf->valuestring[0]))
				return false;
			*facing = jf->valuestring[0];
		}
	}
	return true;
}

static bool read_cells(const cJSON *v, int (*out)[2], int *n)
{
	*n = 0;
	if (!cJSON_IsArray(v) || cJSON_GetArraySize(v) > MAX_MARKS)
		return false;
	for (const cJSON *c = v->child; c; c = c->next) {
		if (!read_cell(c, &out[*n][0], &out[*n][1], NULL))
			return false;
		(*n)++;
	}
	return true;
}

static void keep_raw(struct layout *l, int key, const cJSON *v)
{
	cJSON_Delete(l->raw[key]);
	l->raw[key] = cJSON_Duplicate(v, true);
}

static void add_note(struct layout *l, const char *text)
{
	size_t n = strlen(l->note);
	snprintf(l->note + n, sizeof l->note - n, "%s%s", n ? "; " : "", text);
}

bool layout_parse(const char *text, struct layout *l, char *why, size_t n)
{
	layout_init(l, NULL);
	l->skin[0] = 0;
	const char *end = NULL;
	cJSON *root = cJSON_ParseWithOpts(text, &end, true);
	if (!root) {
		int line = 1, column = 1;
		for (const char *p = text; end && p < end && *p; p++) {
			if (*p == '\n') {
				line++;
				column = 1;
			} else {
				column++;
			}
		}
		snprintf(why, n, "not valid JSON at line %d, column %d", line, column);
		return false;
	}
	if (!cJSON_IsObject(root)) {
		cJSON_Delete(root);
		snprintf(why, n, "a layout is a JSON object: { \"skin\": \"castle\", \"cells\": [...] }");
		return false;
	}
	const cJSON *cells = cJSON_GetObjectItemCaseSensitive(root, "cells");
	int h = cJSON_IsArray(cells) ? cJSON_GetArraySize(cells) : 0, w = 0;
	if (!h || h > GRID) {
		cJSON_Delete(root);
		snprintf(why, n, h ? "its cells have more rows than the grid's %d" : "it has no rows of cells (\"cells\")", GRID);
		return false;
	}
	for (const cJSON *r = cells->child; r; r = r->next) {
		if (!cJSON_IsString(r)) {
			cJSON_Delete(root);
			snprintf(why, n, "a row of its cells is not a text");
			return false;
		}
		int len = (int)strlen(r->valuestring);
		if (len > w)
			w = len;
	}
	if (!w || w > GRID) {
		cJSON_Delete(root);
		snprintf(why, n, w ? "a row of its cells is longer than the grid's %d" : "its rows of cells are empty", GRID);
		return false;
	}
	/* where the rows lie */
	int ax = (GRID - w) / 2, az = GRID - 1 - (GRID - h) / 2;
	const cJSON *at = cJSON_GetObjectItemCaseSensitive(root, "at");
	if (at && !read_cell(at, &ax, &az, NULL)) {
		ax = (GRID - w) / 2;
		az = GRID - 1 - (GRID - h) / 2;
		add_note(l, "\"at\" was not a cell of the grid: the rows are placed in the middle");
	}
	if (ax + w > GRID || az - h + 1 < 0) {
		cJSON_Delete(root);
		snprintf(why, n, "its cells (%d by %d) at cell %d,%d go past the grid", w, h, ax, az);
		return false;
	}
	bool ragged = false;
	int r = 0;
	for (const cJSON *row = cells->child; row; row = row->next, r++) {
		const char *s = row->valuestring;
		int len = (int)strlen(s);
		ragged |= len != w;
		for (int c = 0; c < len; c++)
			l->cell[ax + c + GRID * (az - r)] = s[c];
	}
	if (ragged)
		add_note(l, "its rows were of different lengths: the short ones end in solid cells");

	/* the other keys */
	for (const cJSON *k = root->child; k; k = k->next) {
		int key = -1;
		for (int i = 0; i < K_COUNT; i++)
			if (!strcmp(k->string, KEY_NAMES[i]))
				key = i;
		bool twice = false;
		for (const cJSON *p = root->child; p != k; p = p->next)
			twice |= !strcmp(p->string, k->string);
		if (twice) {
			char t[160];
			snprintf(t, sizeof t, "the key \"%.40s\" was given twice: the first is kept", k->string);
			add_note(l, t);
			continue;
		}
		switch (key) {
		case K_SCHEMA:
		case K_AT:
		case K_CELLS:
			break;
		case K_SKIN:
			if (cJSON_IsString(k) && strlen(k->valuestring) < sizeof l->skin)
				snprintf(l->skin, sizeof l->skin, "%s", k->valuestring);
			else
				keep_raw(l, K_SKIN, k);
			break;
		case K_LEVELS: {
			bool ok = cJSON_IsArray(k) && cJSON_GetArraySize(k) == h;
			int rr = 0;
			for (const cJSON *row = ok ? k->child : NULL; row && ok; row = row->next, rr++) {
				ok = cJSON_IsString(row) && (int)strlen(row->valuestring) <= w;
				for (int c = 0; ok && row->valuestring[c]; c++) {
					char ch = row->valuestring[c];
					int i = ax + c + GRID * (az - rr);
					if (l->cell[i] == '#')
						ok = ch == '#';
					else
						ok = (ch >= '0' && ch <= '9') || strchr("^>v<", ch);
					if (ok && l->cell[i] != '#')
						l->level[i] = ch;
				}
			}
			if (!ok) {
				memset(l->level, '0', sizeof l->level);
				keep_raw(l, K_LEVELS, k);
			}
			break;
		}
		case K_TILES: {
			bool ok = cJSON_IsObject(k);
			for (const cJSON *t = ok ? k->child : NULL; t; t = t->next) {
				const unsigned char *ch = (const unsigned char *)t->string;
				if (!ch[0] || ch[1] || ch[0] <= ' ' || ch[0] >= 127 || ch[0] == '#' || !cJSON_IsString(t)
				    || strlen(t->valuestring) >= sizeof l->tile[0]) {
					ok = false;
					continue;
				}
				snprintf(l->tile[ch[0]], sizeof l->tile[0], "%s", t->valuestring);
			}
			if (!ok)
				keep_raw(l, K_TILES, k);
			break;
		}
		case K_PROPS:
			cJSON_Delete(l->props);
			l->props = cJSON_Duplicate(k, true);
			break;
		case K_SCATTER:
			cJSON_Delete(l->scatter);
			l->scatter = cJSON_Duplicate(k, true);
			break;
		case K_ROUGH:
			cJSON_Delete(l->rough);
			l->rough = cJSON_Duplicate(k, true);
			break;
		case K_SEED:
			cJSON_Delete(l->seed);
			l->seed = cJSON_Duplicate(k, true);
			break;
		case K_CORNERS:
			cJSON_Delete(l->corners);
			l->corners = cJSON_Duplicate(k, true);
			break;
		case K_START:
			l->has_start = read_cell(k, &l->sx, &l->sz, &l->facing);
			if (!l->has_start)
				keep_raw(l, K_START, k);
			break;
		case K_EXITS: {
			bool ok = cJSON_IsObject(k);
			for (const cJSON *e = ok ? k->child : NULL; e && ok; e = e->next) {
				int s = -1;
				for (int i = 0; i < 4; i++)
					if (e->string[0] == SIDE_CHARS[i] && !e->string[1])
						s = i;
				ok = s >= 0 && !l->has_exit[s] && read_cell(e, &l->ex[s], &l->ez[s], NULL);
				if (ok)
					l->has_exit[s] = true;
			}
			if (!ok) {
				memset(l->has_exit, 0, sizeof l->has_exit);
				keep_raw(l, K_EXITS, k);
			}
			break;
		}
		case K_SPOTS:
			if (!read_cells(k, l->spots, &l->nspots)) {
				l->nspots = 0;
				keep_raw(l, K_SPOTS, k);
			}
			break;
		case K_WIDE:
			if (!read_cells(k, l->wide, &l->nwide)) {
				l->nwide = 0;
				keep_raw(l, K_WIDE, k);
			}
			break;
		default:
			if (!l->extra)
				l->extra = cJSON_CreateObject();
			cJSON_AddItemToObject(l->extra, k->string, cJSON_Duplicate(k, true));
			break;
		}
	}
	cJSON_Delete(root);
	return true;
}

/* ---- writing ---- */

struct buf {
	char *s;
	size_t n, cap;
};

static void put(struct buf *b, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	int need = vsnprintf(NULL, 0, fmt, ap);
	va_end(ap);
	if (need < 0)
		return;
	if (b->n + (size_t)need + 1 > b->cap) {
		b->cap = (b->n + (size_t)need + 1) * 2;
		b->s = xrealloc(b->s, b->cap);
	}
	va_start(ap, fmt);
	vsnprintf(b->s + b->n, b->cap - b->n, fmt, ap);
	va_end(ap);
	b->n += (size_t)need;
}

/* A text as JSON writes it (malloc'd). */
static char *quoted(const char *s)
{
	cJSON *j = cJSON_CreateString(s);
	char *out = cJSON_PrintUnformatted(j);
	cJSON_Delete(j);
	return out;
}

static void put_quoted(struct buf *b, const char *s)
{
	char *q = quoted(s);
	put(b, "%s", q);
	free(q);
}

static void put_value(struct buf *b, const cJSON *v)
{
	char *t = cJSON_PrintUnformatted(v);
	put(b, "%s", t ? t : "null");
	free(t);
}

/* A value with a space after each comma and inside an object's braces ({ "kind": "torch", "at":
 * [24, 27] }), its numbers and texts as cJSON prints them. */
static void put_spaced(struct buf *b, const cJSON *v)
{
	if (cJSON_IsObject(v)) {
		if (!v->child) {
			put(b, "{}");
			return;
		}
		put(b, "{ ");
		for (const cJSON *k = v->child; k; k = k->next) {
			put(b, "%s", k == v->child ? "" : ", ");
			put_quoted(b, k->string);
			put(b, ": ");
			put_spaced(b, k);
		}
		put(b, " }");
	} else if (cJSON_IsArray(v)) {
		put(b, "[");
		for (const cJSON *k = v->child; k; k = k->next) {
			put(b, "%s", k == v->child ? "" : ", ");
			put_spaced(b, k);
		}
		put(b, "]");
	} else {
		put_value(b, v);
	}
}

/* A list of cells, eight a line. */
static void put_cells(struct buf *b, int (*c)[2], int n)
{
	if (n <= 8) {
		put(b, "[");
		for (int i = 0; i < n; i++)
			put(b, "%s[%d, %d]", i ? ", " : "", c[i][0], c[i][1]);
		put(b, "]");
		return;
	}
	put(b, "[\n    ");
	for (int i = 0; i < n; i++)
		put(b, "%s[%d, %d]", i ? (i % 8 ? ", " : ",\n    ") : "", c[i][0], c[i][1]);
	put(b, "\n  ]");
}

char *layout_write(const struct layout *l)
{
	struct buf b = { 0 };
	bool first = true;
#define KEY(name) do { put(&b, "%s\n  ", first ? "{" : ","); put_quoted(&b, name); put(&b, ": "); first = false; } while (0)

	/* the rows: the floor cells with one solid cell round them */
	int x0 = GRID, x1 = -1, z0 = GRID, z1 = -1;
	for (int z = 0; z < GRID; z++)
		for (int x = 0; x < GRID; x++)
			if (l->cell[x + GRID * z] != '#') {
				if (x < x0) x0 = x;
				if (x > x1) x1 = x;
				if (z < z0) z0 = z;
				if (z > z1) z1 = z;
			}
	if (x1 < 0) {
		x0 = x1 = GRID / 2 - 1;
		z0 = z1 = GRID / 2;
	} else {
		x0 = x0 > 0 ? x0 - 1 : 0;
		z0 = z0 > 0 ? z0 - 1 : 0;
		x1 = x1 < GRID - 1 ? x1 + 1 : GRID - 1;
		z1 = z1 < GRID - 1 ? z1 + 1 : GRID - 1;
	}
	int w = x1 - x0 + 1;
	char *row = xmalloc((size_t)w + 1);

	KEY(KEY_NAMES[K_SCHEMA]);
	put_quoted(&b, ROOM_SCHEMA);
	if (l->raw[K_SKIN]) {
		KEY(KEY_NAMES[K_SKIN]);
		put_value(&b, l->raw[K_SKIN]);
	} else if (l->skin[0]) {
		KEY(KEY_NAMES[K_SKIN]);
		put_quoted(&b, l->skin);
	}
	KEY(KEY_NAMES[K_AT]);
	put(&b, "[%d, %d]", x0, z1);
	KEY(KEY_NAMES[K_CELLS]);
	put(&b, "[");
	for (int z = z1; z >= z0; z--) {
		memcpy(row, l->cell + x0 + GRID * z, (size_t)w);
		row[w] = 0;
		put(&b, "%s\n    ", z == z1 ? "" : ",");
		put_quoted(&b, row);
	}
	put(&b, "\n  ]");
	if (l->raw[K_LEVELS] || layout_uses_levels(l)) {
		KEY(KEY_NAMES[K_LEVELS]);
		if (l->raw[K_LEVELS]) {
			put_value(&b, l->raw[K_LEVELS]);
		} else {
			put(&b, "[");
			for (int z = z1; z >= z0; z--) {
				for (int x = x0; x <= x1; x++)
					row[x - x0] = l->cell[x + GRID * z] == '#' ? '#' : l->level[x + GRID * z];
				row[w] = 0;
				put(&b, "%s\n    ", z == z1 ? "" : ",");
				put_quoted(&b, row);
			}
			put(&b, "\n  ]");
		}
	}
	free(row);

	/* the tiles the cells use, in the order the rows show them, and '.' when the file named it */
	if (l->raw[K_TILES]) {
		KEY(KEY_NAMES[K_TILES]);
		put_value(&b, l->raw[K_TILES]);
	} else {
		bool seen[128] = { 0 };
		int nt = 0;
		char order[128];
		if (l->tile['.'][0])
			order[nt++] = '.', seen['.'] = true;
		for (int z = z1; z >= z0; z--)
			for (int x = x0; x <= x1; x++) {
				unsigned char ch = (unsigned char)l->cell[x + GRID * z];
				if (ch < 128 && !seen[ch] && l->tile[ch][0]) {
					seen[ch] = true;
					order[nt++] = (char)ch;
				}
			}
		if (nt) {
			KEY(KEY_NAMES[K_TILES]);
			put(&b, "{ ");
			for (int i = 0; i < nt; i++) {
				char key[2] = { order[i], 0 };
				put(&b, "%s", i ? ", " : "");
				put_quoted(&b, key);
				put(&b, ": ");
				put_quoted(&b, l->tile[(unsigned char)order[i]]);
			}
			put(&b, " }");
		}
	}
	if (l->props) {
		KEY(KEY_NAMES[K_PROPS]);
		if (cJSON_IsArray(l->props) && cJSON_GetArraySize(l->props)) {
			put(&b, "[");
			for (const cJSON *p = l->props->child; p; p = p->next) {
				put(&b, "%s\n    ", p == l->props->child ? "" : ",");
				put_spaced(&b, p);
			}
			put(&b, "\n  ]");
		} else {
			put_value(&b, l->props);
		}
	}
	if (l->scatter) {
		KEY(KEY_NAMES[K_SCATTER]);
		put_value(&b, l->scatter);
	}
	if (l->rough) {
		KEY(KEY_NAMES[K_ROUGH]);
		put_value(&b, l->rough);
	}
	if (l->seed) {
		KEY(KEY_NAMES[K_SEED]);
		put_value(&b, l->seed);
	}
	if (l->corners) {
		/* one corner a line, as the props */
		KEY(KEY_NAMES[K_CORNERS]);
		if (cJSON_IsArray(l->corners) && cJSON_GetArraySize(l->corners)) {
			put(&b, "[");
			for (const cJSON *c = l->corners->child; c; c = c->next) {
				put(&b, "%s\n    ", c == l->corners->child ? "" : ",");
				put_spaced(&b, c);
			}
			put(&b, "\n  ]");
		} else {
			put_value(&b, l->corners);
		}
	}
	if (l->raw[K_START]) {
		KEY(KEY_NAMES[K_START]);
		put_value(&b, l->raw[K_START]);
	} else if (l->has_start) {
		KEY(KEY_NAMES[K_START]);
		if (l->facing)
			put(&b, "[%d, %d, \"%c\"]", l->sx, l->sz, l->facing);
		else
			put(&b, "[%d, %d]", l->sx, l->sz);
	}
	if (l->raw[K_EXITS]) {
		KEY(KEY_NAMES[K_EXITS]);
		put_value(&b, l->raw[K_EXITS]);
	} else if (l->has_exit[0] || l->has_exit[1] || l->has_exit[2] || l->has_exit[3]) {
		KEY(KEY_NAMES[K_EXITS]);
		put(&b, "{ ");
		bool any = false;
		for (int s = 0; s < 4; s++) {
			if (!l->has_exit[s])
				continue;
			put(&b, "%s\"%c\": [%d, %d]", any ? ", " : "", SIDE_CHARS[s], l->ex[s], l->ez[s]);
			any = true;
		}
		put(&b, " }");
	}
	if (l->raw[K_SPOTS]) {
		KEY(KEY_NAMES[K_SPOTS]);
		put_value(&b, l->raw[K_SPOTS]);
	} else if (l->nspots) {
		KEY(KEY_NAMES[K_SPOTS]);
		put_cells(&b, (int (*)[2])l->spots, l->nspots);
	}
	if (l->raw[K_WIDE]) {
		KEY(KEY_NAMES[K_WIDE]);
		put_value(&b, l->raw[K_WIDE]);
	} else if (l->nwide) {
		KEY(KEY_NAMES[K_WIDE]);
		put_cells(&b, (int (*)[2])l->wide, l->nwide);
	}
	for (const cJSON *k = l->extra ? l->extra->child : NULL; k; k = k->next) {
		KEY(k->string);
		put_value(&b, k);
	}
	put(&b, "\n}\n");
#undef KEY
	return b.s;
}
