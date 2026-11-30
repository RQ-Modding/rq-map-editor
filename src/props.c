/* A layout's props as the editor edits them: each an object of the layout's "props" (kept as cJSON,
 * so a key the editor does not know and every number it does not change are written back as they
 * were), read into a struct prop and written back by prop_put; the skin's props from RQ MOD's
 * builder (rq_layout_skin_prop). Places are in metres on the grid, east from its west edge and north
 * from its south edge: cell x, z spans 4x to 4x + 4 east and 4z to 4z + 4 north. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "system4.h"

#include "rq_layout.h"
#include "editor.h"

/* ---- the skin's props ---- */

/* The skins' props read once from the builder's tables, which never change: the grid draws and the
 * mouse looks up every prop each frame. */
#define MAX_SKINS 64
#define MAX_KINDS 32
static struct {
	bool read;
	int n;
	struct prop_kind k[MAX_KINDS];
} kinds[MAX_SKINS];

static bool kinds_of(int skin)
{
	static int gen = -1;
	if (gen != skins_generation()) {
		/* the mod's skins came or changed: their kinds read again */
		gen = skins_generation();
		memset(kinds, 0, sizeof kinds);
	}
	if (skin < 0 || skin >= MAX_SKINS)
		return false;
	if (!kinds[skin].read) {
		kinds[skin].read = true;
		struct rq_layout_prop_info p;
		for (int k = 0; k < MAX_KINDS && skin_prop_rq(skin, k, &p); k++) {
			struct prop_kind *o = &kinds[skin].k[kinds[skin].n++];
			o->name = p.name;
			o->mesh = p.mesh;
			o->free = p.free;
			o->top = p.top;
			o->light = p.light;
			o->scattered = p.scattered;
			o->width = p.width;
			o->faces = p.faces;
		}
	}
	return true;
}

int skin_props(int skin)
{
	return kinds_of(skin) ? kinds[skin].n : 0;
}

bool skin_prop(int skin, int k, struct prop_kind *out)
{
	memset(out, 0, sizeof *out);
	if (!kinds_of(skin) || k < 0 || k >= kinds[skin].n)
		return false;
	*out = kinds[skin].k[k];
	return true;
}

int skin_prop_find(int skin, const char *name)
{
	struct prop_kind k;
	for (int i = 0; name && skin_prop(skin, i, &k); i++)
		if (!strcmp(k.name, name))
			return i;
	return -1;
}

bool skin_scatters(int skin)
{
	struct prop_kind k;
	for (int i = 0; skin_prop(skin, i, &k); i++)
		if (k.scattered)
			return true;
	return false;
}

/* ---- a layout's props ---- */

bool props_editable(const struct layout *l)
{
	return !l->props || cJSON_IsArray(l->props);
}

int props_count(const struct layout *l)
{
	return l->props && cJSON_IsArray(l->props) ? cJSON_GetArraySize(l->props) : 0;
}

static bool read_pair(const cJSON *v, double *a, double *b)
{
	if (!cJSON_IsArray(v) || cJSON_GetArraySize(v) != 2)
		return false;
	const cJSON *x = cJSON_GetArrayItem(v, 0), *y = cJSON_GetArrayItem(v, 1);
	if (!cJSON_IsNumber(x) || !cJSON_IsNumber(y))
		return false;
	*a = x->valuedouble;
	*b = y->valuedouble;
	return true;
}

bool prop_get(const struct layout *l, int i, struct prop *p)
{
	const cJSON *o = i >= 0 && l->props && cJSON_IsArray(l->props) ? cJSON_GetArrayItem(l->props, i) : NULL;
	return prop_read(o, i, p);
}

bool prop_read(const cJSON *o, int i, struct prop *p)
{
	memset(p, 0, sizeof *p);
	p->index = i;
	p->across = p->up = 1;
	if (!cJSON_IsObject(o))
		return false;
	bool ok = true;
	double x, z;
	for (const cJSON *k = o->child; k; k = k->next) {
		const char *n = k->string;
		if (!strcmp(n, "kind")) {
			ok &= cJSON_IsString(k) && strlen(k->valuestring) < sizeof p->kind;
			if (cJSON_IsString(k))
				snprintf(p->kind, sizeof p->kind, "%s", k->valuestring);
		} else if (!strcmp(n, "at")) {
			ok &= read_pair(k, &x, &z) && x == floor(x) && z == floor(z) && x >= 0 && x < GRID && z >= 0 && z < GRID;
			if (ok) {
				p->x = (int)x;
				p->z = (int)z;
				p->has_at = true;
			}
		} else if (!strcmp(n, "face")) {
			ok &= cJSON_IsString(k) && strlen(k->valuestring) == 1 && strchr("NESW", k->valuestring[0]);
			if (ok)
				p->face = k->valuestring[0];
		} else if (!strcmp(n, "shift")) {
			ok &= cJSON_IsNumber(k);
			p->has_shift = ok;
			p->shift = ok ? k->valuedouble : 0;
		} else if (!strcmp(n, "offset")) {
			ok &= read_pair(k, &p->east, &p->north);
			p->has_offset = ok;
		} else if (!strcmp(n, "size")) {
			if (cJSON_IsNumber(k)) {
				p->nsize = 1;
				p->across = p->up = k->valuedouble;
			} else {
				ok &= read_pair(k, &p->across, &p->up);
				p->nsize = ok ? 2 : 0;
			}
		} else if (!strcmp(n, "turn")) {
			ok &= cJSON_IsNumber(k);
			p->has_turn = ok;
			p->turn = ok ? k->valuedouble : 0;
		} else {
			p->other = true;     /* kept as it is; RQ MOD refuses it */
		}
	}
	p->ok = ok && p->kind[0] && p->has_at;
	return p->ok;
}

static cJSON *pair(double a, double b)
{
	cJSON *v = cJSON_CreateArray();
	cJSON_AddItemToArray(v, cJSON_CreateNumber(a));
	cJSON_AddItemToArray(v, cJSON_CreateNumber(b));
	return v;
}

/* The prop's object made again from p, its keys in one order (kind, at, face, shift, offset, size,
 * turn), a key the editor does not know kept after them; a value at its default left out. */
bool prop_put(struct layout *l, const struct prop *p)
{
	cJSON *old = p->index >= 0 && p->index < props_count(l) ? cJSON_GetArrayItem(l->props, p->index) : NULL;
	if (!old)
		return false;
	cJSON *o = cJSON_CreateObject();
	cJSON_AddStringToObject(o, "kind", p->kind);
	cJSON_AddItemToObject(o, "at", pair(p->x, p->z));
	if (p->face) {
		char f[2] = { p->face, 0 };
		cJSON_AddStringToObject(o, "face", f);
	}
	if (p->has_shift)
		cJSON_AddNumberToObject(o, "shift", p->shift);
	if (p->has_offset)
		cJSON_AddItemToObject(o, "offset", pair(p->east, p->north));
	if (p->nsize == 1)
		cJSON_AddNumberToObject(o, "size", p->across);
	else if (p->nsize == 2)
		cJSON_AddItemToObject(o, "size", pair(p->across, p->up));
	if (p->has_turn)
		cJSON_AddNumberToObject(o, "turn", p->turn);
	static const char *const known[] = { "kind", "at", "face", "shift", "offset", "size", "turn" };
	for (const cJSON *k = cJSON_IsObject(old) ? old->child : NULL; k; k = k->next) {
		bool is_known = false;
		for (size_t i = 0; i < sizeof known / sizeof known[0]; i++)
			is_known |= !strcmp(k->string, known[i]);
		if (!is_known)
			cJSON_AddItemToObject(o, k->string, cJSON_Duplicate(k, true));
	}
	cJSON_ReplaceItemInArray(l->props, p->index, o);
	return true;
}

int prop_add(struct layout *l, const char *kind, int x, int z, char face)
{
	if (!props_editable(l))
		return -1;
	if (!l->props)
		l->props = cJSON_CreateArray();
	cJSON *o = cJSON_CreateObject();
	cJSON_AddStringToObject(o, "kind", kind);
	cJSON_AddItemToObject(o, "at", pair(x, z));
	if (face) {
		char f[2] = { face, 0 };
		cJSON_AddStringToObject(o, "face", f);
	}
	cJSON_AddItemToArray(l->props, o);
	return props_count(l) - 1;
}

void prop_remove(struct layout *l, int i)
{
	if (i < 0 || i >= props_count(l))
		return;
	cJSON_DeleteItemFromArray(l->props, i);
	/* none left: the key goes, as a layout with no props does not name it */
	if (!props_count(l)) {
		cJSON_Delete(l->props);
		l->props = NULL;
	}
}

/* ---- where a prop stands ---- */

void prop_place(const struct prop *p, const struct prop_kind *k, double *e0, double *n0, double *e1, double *n1)
{
	double me = 4.0 * p->x + 2, mn = 4.0 * p->z + 2;
	if (!p->face) {
		*e0 = *e1 = me + (p->has_offset ? p->east : 0);
		*n0 = *n1 = mn + (p->has_offset ? p->north : 0);
		return;
	}
	bool along_east = p->face == 'N' || p->face == 'S';
	double w = k && k->name ? (k->mesh ? k->width : 4.0 * (k->faces > 0 ? k->faces : 1)) : 4;
	/* a mesh at its face's middle and its shift; a tile from the face's start over its faces */
	double a0 = k && k->name && !k->mesh ? -2 : -w / 2 + (p->has_shift ? p->shift : 0);
	double a1 = a0 + w;
	if (along_east) {
		*n0 = *n1 = p->face == 'N' ? 4.0 * p->z + 4 : 4.0 * p->z;
		*e0 = me + a0;
		*e1 = me + a1;
	} else {
		*e0 = *e1 = p->face == 'E' ? 4.0 * p->x + 4 : 4.0 * p->x;
		*n0 = mn + a0;
		*n1 = mn + a1;
	}
}

/* A standing prop's size on the grid, its radius in metres. */
double prop_radius(const struct prop *p, const struct prop_kind *k)
{
	double w = k && k->name ? k->width : 1.5;
	double r = w * (p->nsize ? p->across : 1) / 2;
	return r < 0.5 ? 0.5 : r > 6 ? 6 : r;
}

static double seg_dist(double e, double n, double e0, double n0, double e1, double n1)
{
	double de = e1 - e0, dn = n1 - n0, len = de * de + dn * dn;
	double t = len > 0 ? ((e - e0) * de + (n - n0) * dn) / len : 0;
	t = t < 0 ? 0 : t > 1 ? 1 : t;
	double pe = e0 + t * de - e, pn = n0 + t * dn - n;
	return sqrt(pe * pe + pn * pn);
}

int prop_hit(const struct layout *l, int skin, double e, double n, double reach)
{
	int best = -1;
	double bd = 1e9;
	int i = 0;
	for (const cJSON *o = PROPS_FIRST(l); o; o = o->next, i++) {
		struct prop p;
		if (!prop_read(o, i, &p))
			continue;
		struct prop_kind k;
		int ki = skin_prop_find(skin, p.kind);
		if (ki < 0 || !skin_prop(skin, ki, &k))
			k.name = NULL;
		double e0, n0, e1, n1;
		prop_place(&p, k.name ? &k : NULL, &e0, &n0, &e1, &n1);
		double d = seg_dist(e, n, e0, n0, e1, n1);
		double r = p.face ? reach : fmax(reach, prop_radius(&p, k.name ? &k : NULL) * 0.8);
		/* a standing prop's place, a wall prop's line against its wall, inside its cell */
		if (d <= r && d < bd) {
			bd = d;
			best = i;
		}
	}
	return best;
}

int props_on_cell(const struct layout *l, int x, int z, char *out, size_t n)
{
	int count = 0, i = 0;
	size_t len = 0;
	out[0] = 0;
	for (const cJSON *o = PROPS_FIRST(l); o; o = o->next, i++) {
		struct prop p;
		if (!prop_read(o, i, &p) || p.x != x || p.z != z)
			continue;
		count++;
		if (len < n)
			len += snprintf(out + len, n - len, "%s%s", count > 1 ? ", " : "", p.kind);
		if (p.face && len < n)
			len += snprintf(out + len, n - len, " (%c)", p.face);
	}
	return count;
}

/* Props a skin lacks taken away (a skin's change): those of a kind it has not, or of another
 * place (against a wall or standing). How many went. */
int props_keep_skin(struct layout *l, int skin)
{
	int gone = 0;
	cJSON *next;
	for (cJSON *o = l->props && cJSON_IsArray(l->props) ? l->props->child : NULL; o; o = next) {
		next = o->next;
		struct prop p;
		struct prop_kind k;
		if (!prop_read(o, 0, &p))
			continue;
		int ki = skin_prop_find(skin, p.kind);
		if (ki >= 0 && skin_prop(skin, ki, &k) && k.free == !p.face)
			continue;
		cJSON_Delete(cJSON_DetachItemViaPointer(l->props, o));
		gone++;
	}
	if (l->props && cJSON_IsArray(l->props) && !l->props->child) {
		cJSON_Delete(l->props);
		l->props = NULL;
	}
	return gone;
}

double round_to(double v, double step)
{
	double r = round(v / step) * step;
	/* the nearest double of a short decimal, so the file shows 0.35 and not 0.35000000000000003 */
	char t[32];
	snprintf(t, sizeof t, "%.4f", r);
	return atof(t) == 0 ? 0 : atof(t);
}
