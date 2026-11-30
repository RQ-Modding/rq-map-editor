/* The game's stock rooms as a shadow under the grid: each tileset's 10 rooms (the same cells in every
 * built tileset; a natural one adds a few), their floor cells read from the player's own game files
 * (the room's walk mesh under each cell's centre, rb3d_room_cells) when one is first shown and kept.
 * Only drawn; never written into a layout. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "system4.h"

#include "rb3d.h"
#include "rq_layout.h"
#include "editor.h"

static const struct {
	const char *name;
	int number;
} rooms[STOCK_COUNT] = {
	{ "ew01", 1 }, { "ew02", 2 }, { "ns01", 101 }, { "ns02", 102 },
	{ "news01", 201 }, { "news02", 202 }, { "news03", 203 }, { "news04", 204 },
	{ "newsT01", 301 }, { "newsT02", 302 },
};

/* the rooms read, by their folder */
static struct kept_room {
	char folder[128];
	int floor;
	unsigned char *cells;
} *kept;
static int nkept;

const char *stock_name(int i)
{
	return i >= 0 && i < STOCK_COUNT ? rooms[i].name : NULL;
}

int stock_number(int i)
{
	return i >= 0 && i < STOCK_COUNT ? rooms[i].number : 0;
}

int stock_find(const char *name)
{
	for (int i = 0; name && i < STOCK_COUNT; i++)
		if (!strcmp(rooms[i].name, name))
			return i;
	return -1;
}

int stock_cells(int skin, int i, const unsigned char **cells)
{
	struct rq_layout_skin s;
	*cells = NULL;
	if (i < 0 || i >= STOCK_COUNT || skin < 0 || !rq_layout_skin(skin, &s) || !G.h.red)
		return -1;
	/* the skin's folder is its tileset's news01: "Data\PolyData\Map\mapE_news01" */
	char folder[128];
	const char *at = strstr(s.folder, "news01");
	if (!at)
		return -1;
	snprintf(folder, sizeof folder, "%.*s%s", (int)(at - s.folder), s.folder, rooms[i].name);
	for (int k = 0; k < nkept; k++)
		if (!strcmp(kept[k].folder, folder)) {
			*cells = kept[k].cells;
			return kept[k].floor;
		}
	unsigned char *c = xmalloc(GRID * GRID);
	int floor = rb3d_room_cells(G.h.red, folder, c);
	kept = xrealloc(kept, (size_t)(nkept + 1) * sizeof *kept);
	snprintf(kept[nkept].folder, sizeof kept[nkept].folder, "%s", folder);
	kept[nkept].floor = floor;
	kept[nkept].cells = floor >= 0 ? c : NULL;
	if (floor < 0)
		free(c);
	nkept++;
	*cells = floor >= 0 ? c : NULL;
	return floor;
}
