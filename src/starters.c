/* The starting layouts of a new room: ours, never the game's. Each is written for the Castle's skin;
 * in another skin its tiles become that skin's where it has a tile of the same name, else its floor.
 * Each is a room RQ MOD takes in every skin (the self-test builds each in each). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "system4.h"

#include "editor.h"

const char *const starter_names[START_COUNT] = { "empty", "hall", "cross", "maze" };
const char *const starter_titles[START_COUNT] = { "Empty", "A hall", "A cross", "A maze" };

/* The Test Lab's hall: a dais, side bays and a corridor to the south exit. */
static const char HALL[] =
	"{ \"skin\": \"castle\", \"at\": [19, 29],\n"
	"  \"cells\": [\"#bb.iiii.bb#\", \"#bb.iiii.bb#\", \"##...cc...##\", \"#ss..cc..ss#\", \"#ss..cc..ss#\",\n"
	"            \"##...cc...##\", \"####.cc.####\", \"#####cc#####\", \"#####cc#####\"],\n"
	"  \"tiles\": { \"b\": \"bricks\", \"i\": \"inlay\", \"s\": \"slabs\", \"c\": \"carpet\" },\n"
	"  \"start\": [25, 25, \"N\"], \"exits\": { \"S\": [24, 21] },\n"
	"  \"spots\": [[20, 28], [29, 28], [20, 25], [29, 25], [22, 27], [27, 27], [23, 23]],\n"
	"  \"wide\": [[24, 28]] }\n";

/* A hall of 8 by 8 cells with four arms two cells wide, an exit at each arm's end. */
static const char CROSS[] =
	"{ \"skin\": \"castle\", \"at\": [13, 36],\n"
	"  \"cells\": [\n"
	"    \"########################\", \"###########cc###########\", \"###########cc###########\",\n"
	"    \"###########cc###########\", \"###########cc###########\", \"###########cc###########\",\n"
	"    \"###########cc###########\", \"###########cc###########\", \"########ss.cc.ss########\",\n"
	"    \"########ss.cc.ss########\", \"########...cc...########\", \"#..........cc..........#\",\n"
	"    \"#..........cc..........#\", \"########...cc...########\", \"########ss.cc.ss########\",\n"
	"    \"########ss.cc.ss########\", \"###########cc###########\", \"###########cc###########\",\n"
	"    \"###########cc###########\", \"###########cc###########\", \"###########cc###########\",\n"
	"    \"###########cc###########\", \"###########cc###########\", \"########################\"],\n"
	"  \"tiles\": { \"s\": \"slabs\", \"c\": \"carpet\" },\n"
	"  \"start\": [24, 16, \"N\"],\n"
	"  \"exits\": { \"N\": [25, 35], \"S\": [25, 14], \"E\": [35, 24], \"W\": [14, 25] },\n"
	"  \"spots\": [[22, 22], [27, 22], [22, 27], [27, 27], [24, 31], [31, 25], [18, 24], [25, 19]],\n"
	"  \"wide\": [[24, 24]] }\n";

/* Corridors two cells wide between walls one cell thick, 7 by 7 crossings, in from the south-west,
 * out at the north-east, a spot at each dead end. */
static const char MAZE[] =
	"{ \"skin\": \"castle\", \"at\": [14, 36],\n"
	"  \"cells\": [\n"
	"    \"######################\", \"###################..#\", \"#.....#..............#\",\n"
	"    \"#.....#..............#\", \"#..####..##########..#\", \"#........#........#..#\",\n"
	"    \"#........#........#..#\", \"#..#######..####..#..#\", \"#.....#.....#.....#..#\",\n"
	"    \"#.....#.....#.....#..#\", \"####..#..#######..#..#\", \"#........#.....#..#..#\",\n"
	"    \"#........#.....#..#..#\", \"#..#######..#..####..#\", \"#..#........#........#\",\n"
	"    \"#..#........#........#\", \"#..#..#############..#\", \"#..#.....#.....#.....#\",\n"
	"    \"#..#.....#.....#.....#\", \"#######..#..####..####\", \"#........#...........#\",\n"
	"    \"#........#...........#\", \"#..###################\", \"######################\"],\n"
	"  \"start\": [15, 16, \"N\"], \"exits\": { \"N\": [34, 35], \"S\": [16, 14] },\n"
	"  \"spots\": [[15, 19], [18, 34], [27, 19], [27, 28], [30, 25], [33, 16]],\n"
	"  \"wide\": [[24, 24]] }\n";

char *starter_text(int starter, const char *skin)
{
	struct layout l;
	char why[256];
	const char *text = starter == START_HALL ? HALL : starter == START_CROSS ? CROSS : starter == START_MAZE ? MAZE : NULL;
	if (!text || !layout_parse(text, &l, why, sizeof why))
		layout_init(&l, skin);
	else
		layout_set_skin(&l, skin);
	char *out = layout_write(&l);
	layout_free(&l);
	return out;
}
