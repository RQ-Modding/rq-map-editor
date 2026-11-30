/* A natural skin's walls by hand: the layout's "rough", "seed" and "corners" (RQ MOD 2.75.0), kept as
 * the file gives them, and the corners of the walls' outline as RQ MOD's builder drew them at the last
 * check that built the room (rq_layout_corners), with the layout's own corners in their place.
 *
 * A corner of the outline is a corner of the grid (cell x,z's south-west corner) with one floor cell
 * round it, two side by side or three. Its three points, the wall's foot, middle and top, stand "into"
 * metres into the rock from it (across a straight wall, along the diagonal at a corner of the floor)
 * and "along" metres along the wall (the way into the rock turned a quarter to the left seen from
 * above). The editor moves a point only within what RQ MOD's checks take: the corner's reach on each
 * axis, the room's square, the foot no further into the floor than RQ MOD's own draw goes, each point
 * at least as far into the rock as the one under it. Whether the walls fold round it is RQ MOD's to
 * say, at the check after the move. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "system4.h"

#include "rq_layout.h"
#include "editor.h"

#define CELL 4.0
#define CORNERS (GRID + 1)
/* how far inside a limit a moved point stays (m), so its numbers to the centimetre stay inside it */
#define MARGIN 0.01

const char *const WALL_POINTS[3] = { "foot", "middle", "top" };

/* ---- the keys ---- */

double walls_rough(const struct layout *l)
{
	return cJSON_IsNumber(l->rough) ? l->rough->valuedouble : 1;
}

void walls_set_rough(struct layout *l, double v)
{
	cJSON_Delete(l->rough);
	l->rough = NULL;
	v = round_to(v, 0.01);
	if (v != 1)
		l->rough = cJSON_CreateNumber(v);
}

int walls_seed(const struct layout *l)
{
	return cJSON_IsNumber(l->seed) ? (int)l->seed->valuedouble : 0;
}

void walls_set_seed(struct layout *l, int v)
{
	cJSON_Delete(l->seed);
	l->seed = v ? cJSON_CreateNumber(v) : NULL;
}

bool walls_editable(const struct layout *l)
{
	return !l->corners || cJSON_IsArray(l->corners);
}

int walls_count(const struct layout *l)
{
	return l->corners && cJSON_IsArray(l->corners) ? cJSON_GetArraySize(l->corners) : 0;
}

/* Three numbers, or with one_ok a number for the three. */
static bool number3(const cJSON *v, bool one_ok, double out[3])
{
	if (one_ok && cJSON_IsNumber(v)) {
		out[0] = out[1] = out[2] = v->valuedouble;
		return true;
	}
	if (!cJSON_IsArray(v) || cJSON_GetArraySize(v) != 3)
		return false;
	int i = 0;
	for (const cJSON *k = v->child; k; k = k->next, i++) {
		if (!cJSON_IsNumber(k))
			return false;
		out[i] = k->valuedouble;
	}
	return true;
}

static bool hand_read(const cJSON *o, int i, struct hand *h)
{
	memset(h, 0, sizeof *h);
	h->index = i;
	h->x = h->z = -1;
	if (!cJSON_IsObject(o))
		return false;
	bool ok = true;
	for (const cJSON *k = o->child; k; k = k->next)
		ok &= !strcmp(k->string, "at") || !strcmp(k->string, "into") || !strcmp(k->string, "along");
	const cJSON *at = cJSON_GetObjectItemCaseSensitive(o, "at");
	if (cJSON_IsArray(at) && cJSON_GetArraySize(at) == 2 && cJSON_IsNumber(at->child) && cJSON_IsNumber(at->child->next)) {
		double x = at->child->valuedouble, z = at->child->next->valuedouble;
		if (x == floor(x) && z == floor(z) && x >= 0 && x <= GRID && z >= 0 && z <= GRID) {
			h->x = (int)x;
			h->z = (int)z;
		}
	}
	ok &= h->x >= 0;
	ok &= number3(cJSON_GetObjectItemCaseSensitive(o, "into"), false, h->into);
	const cJSON *al = cJSON_GetObjectItemCaseSensitive(o, "along");
	if (al)
		ok &= number3(al, true, h->along);
	h->ok = ok;
	return ok;
}

bool walls_get(const struct layout *l, int i, struct hand *out)
{
	const cJSON *o = i >= 0 && i < walls_count(l) ? cJSON_GetArrayItem(l->corners, i) : NULL;
	if (!o) {
		memset(out, 0, sizeof *out);
		out->index = -1;
		out->x = out->z = -1;
		return false;
	}
	return hand_read(o, i, out);
}

int walls_find(const struct layout *l, int x, int z)
{
	int i = 0;
	for (const cJSON *o = walls_count(l) ? l->corners->child : NULL; o; o = o->next, i++) {
		struct hand h;
		hand_read(o, i, &h);
		if (h.x == x && h.z == z)
			return i;
	}
	return -1;
}

static cJSON *three(const double v[3])
{
	cJSON *a = cJSON_CreateArray();
	for (int t = 0; t < 3; t++)
		cJSON_AddItemToArray(a, cJSON_CreateNumber(round_to(v[t], 0.01)));
	return a;
}

void walls_put(struct layout *l, const struct hand *h)
{
	if (!walls_editable(l))
		return;
	cJSON *o = cJSON_CreateObject();
	cJSON *at = cJSON_CreateArray();
	cJSON_AddItemToArray(at, cJSON_CreateNumber(h->x));
	cJSON_AddItemToArray(at, cJSON_CreateNumber(h->z));
	cJSON_AddItemToObject(o, "at", at);
	cJSON_AddItemToObject(o, "into", three(h->into));
	double a[3];
	for (int t = 0; t < 3; t++)
		a[t] = round_to(h->along[t], 0.01);
	if (a[0] == a[1] && a[1] == a[2]) {
		if (a[0] != 0)
			cJSON_AddNumberToObject(o, "along", a[0]);
	} else {
		cJSON_AddItemToObject(o, "along", three(a));
	}
	if (!l->corners)
		l->corners = cJSON_CreateArray();
	int i = walls_find(l, h->x, h->z);
	if (i >= 0)
		cJSON_ReplaceItemInArray(l->corners, i, o);
	else
		cJSON_AddItemToArray(l->corners, o);
}

bool walls_remove(struct layout *l, int x, int z)
{
	int i = walls_find(l, x, z);
	if (i < 0)
		return false;
	cJSON_DeleteItemFromArray(l->corners, i);
	/* none left: the key goes, as a layout with no corners does not name it */
	if (!walls_count(l)) {
		cJSON_Delete(l->corners);
		l->corners = NULL;
	}
	return true;
}

int walls_remove_all(struct layout *l)
{
	int n = walls_editable(l) ? walls_count(l) : 1;
	cJSON_Delete(l->corners);
	l->corners = NULL;
	return n;
}

bool walls_on_outline(const struct layout *l, int x, int z)
{
	bool q[4] = { layout_is_floor(l, x - 1, z - 1), layout_is_floor(l, x, z - 1), layout_is_floor(l, x, z),
	              layout_is_floor(l, x - 1, z) };
	int nf = q[0] + q[1] + q[2] + q[3];
	return nf > 0 && nf < 4 && !(nf == 2 && q[0] == q[2]);
}

int walls_keep_outline(struct layout *l)
{
	/* the Waterside's stream past an exit is floor to the walls' outline, which the editor does not
	 * draw: its corners are left to RQ MOD's check */
	struct rq_layout_skin s;
	if (!walls_count(l) || (rq_layout_skin(skin_find(l->skin), &s) && s.stream))
		return 0;
	int gone = 0;
	for (int i = walls_count(l) - 1; i >= 0; i--) {
		struct hand h;
		walls_get(l, i, &h);
		if (h.x >= 0 && !walls_on_outline(l, h.x, h.z)) {
			cJSON_DeleteItemFromArray(l->corners, i);
			gone++;
		}
	}
	if (!walls_count(l)) {
		cJSON_Delete(l->corners);
		l->corners = NULL;
	}
	return gone;
}

int walls_keep_skin(struct layout *l, int skin)
{
	if (skin < 0 || skin_rough(skin))
		return 0;
	int n = (l->rough != NULL) + (l->corners != NULL);
	cJSON_Delete(l->rough);
	cJSON_Delete(l->corners);
	l->rough = l->corners = NULL;
	return n;
}

/* ---- the corners as drawn ---- */

static struct {
	struct rq_layout_corner *c;      /* the last built room's, as the builder drew them */
	int n;
	int16_t at[CORNERS * CORNERS];   /* index in c by corner, or -1 */
	char cells[GRID * GRID];         /* the cells and the skin they were drawn for */
	char skin[64];
	int x0, z0, x1, z1;              /* the room's square */
	bool stale;                      /* the last check did not build the room */
	struct rq_layout_corner *shown;  /* c with the layout's own corners in their place */
	int cap_shown;
} W;

void walls_took(const struct check *c, const struct layout *l)
{
	if (!c->built) {
		W.stale = true;
		return;
	}
	W.stale = false;
	free(W.c);
	W.c = NULL;
	W.n = 0;
	memset(W.at, 0xff, sizeof W.at);
	memcpy(W.cells, l->cell, sizeof W.cells);
	snprintf(W.skin, sizeof W.skin, "%s", l->skin);
	W.x0 = c->x0;
	W.z0 = c->z0;
	W.x1 = c->x1;
	W.z1 = c->z1;
	if (!c->ncorners)
		return;
	W.c = xmalloc((size_t)c->ncorners * sizeof *W.c);
	memcpy(W.c, c->corners, (size_t)c->ncorners * sizeof *W.c);
	W.n = c->ncorners;
	for (int i = 0; i < W.n; i++) {
		W.at[W.c[i].x + CORNERS * W.c[i].z] = (int16_t)i;
		/* no "-0.00" in the panel for a straight wall's points */
		for (int t = 0; t < 3; t++) {
			W.c[i].into[t] += 0.0f;
			W.c[i].along[t] += 0.0f;
		}
	}
}

/* A point of a corner from its numbers: metres east and north on the grid. */
static void point_of(const struct rq_layout_corner *c, double into, double along, double *e, double *n)
{
	*e = CELL * c->x + into * c->ie - along * c->in;
	*n = CELL * c->z + into * c->in + along * c->ie;
}

const struct rq_layout_corner *walls_shown(const struct layout *l, int *n, bool *stale)
{
	*n = 0;
	if (stale)
		*stale = W.stale;
	if (!W.n || strcmp(W.skin, l->skin) || memcmp(W.cells, l->cell, sizeof W.cells))
		return NULL;
	if (W.cap_shown < W.n) {
		W.cap_shown = W.n;
		W.shown = xrealloc(W.shown, (size_t)W.cap_shown * sizeof *W.shown);
	}
	memcpy(W.shown, W.c, (size_t)W.n * sizeof *W.shown);
	for (int i = 0; i < W.n; i++)
		W.shown[i].given = false;
	/* the layout's own corners as it gives them now (moved since the check, or refused by it) */
	int i = 0;
	for (const cJSON *o = walls_count(l) ? l->corners->child : NULL; o; o = o->next, i++) {
		struct hand h;
		if (!hand_read(o, i, &h) || h.x > GRID || h.z > GRID)
			continue;
		int k = W.at[h.x + CORNERS * h.z];
		if (k < 0)
			continue;
		struct rq_layout_corner *s = &W.shown[k];
		s->given = true;
		for (int t = 0; t < 3; t++) {
			double e, nn;
			s->into[t] = (float)h.into[t];
			s->along[t] = (float)h.along[t];
			point_of(s, h.into[t], h.along[t], &e, &nn);
			s->e[t] = (float)e;
			s->n[t] = (float)nn;
		}
	}
	*n = W.n;
	return W.shown;
}

const struct rq_layout_corner *walls_corner_at(const struct layout *l, int x, int z)
{
	int n;
	const struct rq_layout_corner *c = walls_shown(l, &n, NULL);
	if (!c || x < 0 || z < 0 || x > GRID || z > GRID)
		return NULL;
	int k = W.at[x + CORNERS * z];
	return k >= 0 ? &c[k] : NULL;
}

/* ---- a corner moved within RQ MOD's checks ---- */

/* Whether a point (into, along) of the corner is within its reach and the room's square, margin inside
 * each. */
static bool inside(const struct rq_layout_corner *c, double into, double along, double margin)
{
	double e, n;
	point_of(c, into, along, &e, &n);
	double de = e - CELL * c->x, dn = n - CELL * c->z;
	return fabs(de) <= c->reach_e - margin && fabs(dn) <= c->reach_n - margin && e >= CELL * W.x0 + margin
	    && e <= CELL * (W.x1 + 1) - margin && n >= CELL * W.z0 + margin && n <= CELL * (W.z1 + 1) - margin;
}

/* along drawn toward 0 until the point is inside (into kept); false when not even along 0 is. A point
 * RQ MOD takes as it is (its checks give 5 mm past each limit, and a point the editor placed sits a
 * centimetre inside it, to the float's error) is left where it is. */
static bool fit_along(const struct rq_layout_corner *c, double into, double *along)
{
	if (inside(c, into, *along, -0.004))
		return true;
	if (!inside(c, into, 0, MARGIN))
		return false;
	double lo = 0, hi = 1;
	for (int i = 0; i < 24; i++) {
		double mid = (lo + hi) / 2;
		if (inside(c, into, *along * mid, MARGIN))
			lo = mid;
		else
			hi = mid;
	}
	*along *= lo;
	return true;
}

/* A point dragged to (e, n): kept within the corner's reach and the room's square, then turned into
 * its numbers, its into no further into the floor than the foot may go. */
static void drag_point(const struct rq_layout_corner *c, double e, double n, double *into, double *along)
{
	double de = e - CELL * c->x, dn = n - CELL * c->z;
	double re = c->reach_e - MARGIN, rn = c->reach_n - MARGIN;
	de = de < -re ? -re : de > re ? re : de;
	dn = dn < -rn ? -rn : dn > rn ? rn : dn;
	e = CELL * c->x + de;
	n = CELL * c->z + dn;
	double elo = CELL * W.x0 + MARGIN, ehi = CELL * (W.x1 + 1) - MARGIN;
	double nlo = CELL * W.z0 + MARGIN, nhi = CELL * (W.z1 + 1) - MARGIN;
	e = e < elo ? elo : e > ehi ? ehi : e;
	n = n < nlo ? nlo : n > nhi ? nhi : n;
	de = e - CELL * c->x;
	dn = n - CELL * c->z;
	*into = de * c->ie + dn * c->in;
	*along = dn * c->ie - de * c->in;
	if (*into < c->foot_min) {
		*into = c->foot_min;
		fit_along(c, *into, along);
	}
}

/* The numbers made to keep RQ MOD's rules, point t's as given (already within its reach): the points
 * under it no further into the rock and those over it no nearer, their along drawn toward 0 where that
 * takes them past their reach; when a point cannot follow, point t stays between its neighbours. */
static void keep_rules(const struct rq_layout_corner *c, double into[3], double along[3], int t)
{
	double before[3], before_al[3];
	memcpy(before, into, sizeof before);
	memcpy(before_al, along, sizeof before_al);
	bool ok = true;
	/* from point t down and up, each no further in than the one over it, no nearer than the one under */
	for (int u = t - 1; u >= 0; u--)
		if (into[u] > into[u + 1])
			into[u] = into[u + 1];
	for (int u = t + 1; u < 3; u++)
		if (into[u] < into[u - 1])
			into[u] = into[u - 1];
	for (int u = 0; u < 3; u++) {
		if (u == t)
			continue;
		if (into[u] < c->foot_min)
			into[u] = c->foot_min;
		ok &= fit_along(c, into[u], &along[u]);
	}
	ok &= into[1] >= into[0] && into[2] >= into[1];
	if (ok)
		return;
	/* the others as they were, point t between them */
	memcpy(into, before, sizeof before);
	memcpy(along, before_al, sizeof before_al);
	double lo = t > 0 ? into[t - 1] : c->foot_min, hi = t < 2 ? into[t + 1] : 1e9;
	into[t] = into[t] < lo ? lo : into[t] > hi ? hi : into[t];
	fit_along(c, into[t], &along[t]);
}

/* The corner's numbers now: the layout's when it places it, else as the builder drew it. */
static void numbers_now(const struct layout *l, const struct rq_layout_corner *c, double into[3], double along[3])
{
	struct hand h;
	int i = walls_find(l, c->x, c->z);
	if (i >= 0 && walls_get(l, i, &h)) {
		memcpy(into, h.into, sizeof h.into);
		memcpy(along, h.along, sizeof h.along);
		return;
	}
	for (int t = 0; t < 3; t++) {
		into[t] = c->into[t];
		along[t] = c->along[t];
	}
}

static bool put_numbers(struct layout *l, const struct rq_layout_corner *c, const double into[3], const double along[3])
{
	struct hand old, h = { 0 };
	int i = walls_find(l, c->x, c->z);
	bool had = i >= 0 && walls_get(l, i, &old);
	h.x = c->x;
	h.z = c->z;
	for (int t = 0; t < 3; t++) {
		h.into[t] = round_to(into[t], 0.01);
		h.along[t] = round_to(along[t], 0.01);
	}
	if (had && !memcmp(old.into, h.into, sizeof h.into) && !memcmp(old.along, h.along, sizeof h.along))
		return false;
	walls_put(l, &h);
	return true;
}

bool walls_move(struct layout *l, int x, int z, int t, double e, double n)
{
	const struct rq_layout_corner *c = walls_corner_at(l, x, z);
	if (!c || t < 0 || t > 2 || !walls_editable(l))
		return false;
	double into[3], along[3];
	numbers_now(l, c, into, along);
	drag_point(c, e, n, &into[t], &along[t]);
	keep_rules(c, into, along, t);
	return put_numbers(l, c, into, along);
}

bool walls_set(struct layout *l, int x, int z, const double into_in[3], const double along_in[3], int moved)
{
	const struct rq_layout_corner *c = walls_corner_at(l, x, z);
	if (!c || moved < 0 || moved > 2 || !walls_editable(l))
		return false;
	double into[3], along[3];
	memcpy(into, into_in, sizeof into);
	memcpy(along, along_in, sizeof along);
	/* the point changed, kept within its reach as a drag keeps it */
	double e, n;
	point_of(c, into[moved], along[moved], &e, &n);
	drag_point(c, e, n, &into[moved], &along[moved]);
	keep_rules(c, into, along, moved);
	return put_numbers(l, c, into, along);
}
