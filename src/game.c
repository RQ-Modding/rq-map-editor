/* The game running, for Play: RQ MOD's pipe asked a little at a time, as RQ Scene Editor asks it.
 *
 * What the editor asks, one command at a time and never often (another program, such as an agent's
 * rqmod-ctl, may want the pipe):
 *   mods              which mods RQ MOD loaded and from which folders (every 2 s while no game
 *                     answers, every 10 s after)
 *   facts             RQ MOD's version, once a game answers
 *   playroom status   what plays (every 4 s; every 0.5 s while a play starts, plays or stops)
 * and, on the buttons, playroom MOD FILE [X,Z[,F]] and playroom stop: from the hub the game builds
 * the room as the mod's rq.dungeon.room builds it and plays it on a quest of RQ MOD's own, which
 * leaves nothing in the save; on that quest's map it builds the room again and walks the party into
 * it. Each answer says which process gave it: another one is the game started again, asked
 * everything anew. Nothing is asked while the game is not there but the mods every 2 s, on the
 * pipe's own thread. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include <SDL.h>

#include "editor.h"

enum { T_MODS = 1, T_VERSION, T_STATUS, T_PLAY, T_STOP };

static bool enabled = true;       /* --shot: off until an action asks for the game */
static bool asked;                /* an answer came, or no game was found */
static bool connected;            /* a game answered the last time it was asked */
static char silent[200];          /* why the game did not answer, while it does not */
static bool paused;               /* rqmod-ctl pause: playroom waits */
static char version[32];
static unsigned long game_pid;    /* the game's process: another one is a game started again */
static bool version_asked, old;
static int inflight;              /* polls asked and not answered */
static double next_mods, next_status;
static bool woken;                /* a change to draw while the window is still */

/* What the editor has open. */
static char open_mod[128], open_dir[1024], open_rel[512];

/* The open mod in the game: loaded, and from which folder. */
static bool mods_known, mod_loaded, mod_same;
static char mod_game_dir[1024];

/* What plays (playroom status). */
static bool pknown;               /* a status came from this game */
static int pstate;                /* PLAY_* */
static char pmod[128], pfile[512];
static int pquest;
static bool play_asked, stop_asked;
static double play_asked_at, stop_asked_at;
static char refused[600];         /* the game's last refusal of a Play or a Stop */

static double now_s(void)
{
	return SDL_GetTicks() / 1000.0;
}

/* ---- small helpers (RQ Scene Editor's game.c) ---- */

static void wide_of(const char *s, wchar_t *out, int n)
{
	/* The game's folder comes as UTF-8, or in the ANSI code page when its name is not ASCII. */
	if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, out, n))
		if (!MultiByteToWideChar(CP_ACP, 0, s, -1, out, n))
			out[0] = 0;
}

/* Two folders the same: full paths, either slash, any case, no slash at the end. */
static bool same_folder(const char *a, const char *b)
{
	wchar_t wa[1100], wb[1100], fa[1100], fb[1100];
	wide_of(a, wa, 1100);
	wide_of(b, wb, 1100);
	if (!_wfullpath(fa, wa, 1100) || !_wfullpath(fb, wb, 1100))
		return false;
	wchar_t *v[2] = { fa, fb };
	for (int k = 0; k < 2; k++) {
		for (wchar_t *p = v[k]; *p; p++)
			if (*p == L'/')
				*p = L'\\';
		size_t n = wcslen(v[k]);
		while (n > 3 && v[k][n - 1] == L'\\')
			v[k][--n] = 0;
	}
	return _wcsicmp(fa, fb) == 0;
}

/* "2.75.0" against another: <0, 0, >0. */
static int version_cmp(const char *a, const char *b)
{
	int x[3] = { 0 }, y[3] = { 0 };
	sscanf(a, "%d.%d.%d", &x[0], &x[1], &x[2]);
	sscanf(b, "%d.%d.%d", &y[0], &y[1], &y[2]);
	for (int i = 0; i < 3; i++)
		if (x[i] != y[i])
			return x[i] < y[i] ? -1 : 1;
	return 0;
}

/* The words of a line as the game's pipe reads them: a word in "..." may hold spaces. */
static int words(const char *s, char out[][512], int max)
{
	int n = 0;
	while (*s && n < max) {
		while (*s == ' ' || *s == '\t')
			s++;
		if (!*s)
			break;
		const char *a = s, *b;
		if (*s == '"') {
			a = s + 1;
			b = strchr(a, '"');
			if (!b)
				b = a + strlen(a);
			s = *b ? b + 1 : b;
		} else {
			b = s;
			while (*b && *b != ' ' && *b != '\t')
				b++;
			s = b;
		}
		snprintf(out[n++], 512, "%.*s", (int)(b - a), a);
	}
	return n;
}

static bool same_file(const char *a, const char *b)
{
	char x[512], y[512];
	snprintf(x, sizeof x, "%s", a);
	snprintf(y, sizeof y, "%s", b);
	for (char *p = x; *p; p++)
		if (*p == '\\')
			*p = '/';
	for (char *p = y; *p; p++)
		if (*p == '\\')
			*p = '/';
	const char *p = x, *q = y;
	if (!strncmp(p, "./", 2))
		p += 2;
	if (!strncmp(q, "./", 2))
		q += 2;
	return !_stricmp(p, q);
}

/* The game sends a folder in the ANSI code page when it is not ASCII: as UTF-8 for the window. */
static void to_utf8(char *s, size_t n)
{
	if (!*s || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, NULL, 0))
		return;
	wchar_t w[1100];
	if (MultiByteToWideChar(CP_ACP, 0, s, -1, w, 1100))
		WideCharToMultiByte(CP_UTF8, 0, w, -1, s, (int)n, NULL, NULL);
}

static void forget_play(void)
{
	pstate = PLAY_IDLE;
	pmod[0] = pfile[0] = 0;
	pquest = 0;
}

static void forget_game(void)
{
	connected = false;
	paused = false;
	version[0] = 0;
	version_asked = false;
	old = false;
	mods_known = mod_loaded = mod_same = false;
	mod_game_dir[0] = 0;
	forget_play();
	pknown = false;
	play_asked = stop_asked = false;
	game_pid = 0;
}

static void send(int tag, const char *line)
{
	if (pipe_send(tag, line))
		inflight += tag != T_PLAY && tag != T_STOP;
}

/* ---- the answers ---- */

static void on_mods(const char *text)
{
	cJSON *j = cJSON_Parse(text);
	cJSON *arr = cJSON_GetObjectItemCaseSensitive(j, "mods");
	mods_known = cJSON_IsArray(arr);
	mod_loaded = mod_same = false;
	mod_game_dir[0] = 0;
	for (cJSON *m = cJSON_IsArray(arr) ? arr->child : NULL; m && open_mod[0]; m = m->next) {
		cJSON *name = cJSON_GetObjectItemCaseSensitive(m, "name"), *path = cJSON_GetObjectItemCaseSensitive(m, "path");
		if (!cJSON_IsString(name) || strcmp(name->valuestring, open_mod))
			continue;
		mod_loaded = true;
		snprintf(mod_game_dir, sizeof mod_game_dir, "%s", cJSON_IsString(path) ? path->valuestring : "");
		to_utf8(mod_game_dir, sizeof mod_game_dir);
		mod_same = open_dir[0] && same_folder(mod_game_dir, open_dir);
	}
	cJSON_Delete(j);
}

static void on_version(const char *text)
{
	const char *v = strstr(text, "\"version\":\"");
	if (v) {
		v += 11;
		size_t n = strcspn(v, "\"");
		snprintf(version, sizeof version, "%.*s", (int)(n < sizeof version ? n : sizeof version - 1), v);
		old = version_cmp(version, "2.75.0") < 0;
	}
}

/* An RQ MOD without playroom: its pipe does not know the command. */
static bool unknown(const char *text)
{
	return !strncmp(text, "err unknown", 11) || !strncmp(text, "err no command", 14);
}

static void on_status(const char *text)
{
	if (!strncmp(text, "err paused", 10)) {
		paused = true;
		return;
	}
	if (unknown(text)) {
		old = true;
		return;
	}
	if (!strncmp(text, "err", 3))
		return;
	paused = false;
	pknown = true;
	char w[4][512];
	int n = words(text, w, 4);
	int was = pstate;
	forget_play();
	if (n >= 3 && (!strcmp(w[0], "starting") || !strcmp(w[0], "playing") || !strcmp(w[0], "stopping"))) {
		pstate = !strcmp(w[0], "starting") ? PLAY_STARTING : !strcmp(w[0], "playing") ? PLAY_PLAYING : PLAY_STOPPING;
		snprintf(pmod, sizeof pmod, "%s", w[1]);
		snprintf(pfile, sizeof pfile, "%s", w[2]);
		pquest = n >= 4 ? atoi(w[3]) : 0;
	}
	/* A play answered "ok" a moment ago shows as starting at once; a stop as stopping. */
	if (pstate != PLAY_IDLE)
		play_asked = false;
	if (pstate != PLAY_PLAYING)
		stop_asked = false;
	if (was != PLAY_IDLE && pstate == PLAY_IDLE)
		ui_status("The play ended: the game is back on the hub, and nothing of its quest stays in the save");
	else if (was == PLAY_STARTING && pstate == PLAY_PLAYING)
		ui_status("The game plays %s on its map", pfile);
}

static void on_play(const char *text)
{
	if (!strcmp(text, "ok")) {
		refused[0] = 0;
		next_status = 0;
		ui_status(pstate == PLAY_PLAYING ? "Sent to the game: the room is built again and the party walks into it"
		                                 : "Sent to the game: it builds the room and starts its quest");
		return;
	}
	play_asked = false;
	if (!strncmp(text, "err paused", 10)) {
		paused = true;
		snprintf(refused, sizeof refused, "the game is paused (rqmod-ctl pause)");
		ui_status("The game is paused (rqmod-ctl pause): Play waits for rqmod-ctl resume");
		return;
	}
	if (unknown(text))
		old = true;
	snprintf(refused, sizeof refused, "%s", !strncmp(text, "err ", 4) ? text + 4 : text);
	ui_status("The game does not play it: %s", refused);
}

static void on_stop(const char *text)
{
	if (!strcmp(text, "ok")) {
		refused[0] = 0;
		next_status = 0;
		ui_status("Stopping: the quest ends as with the escape device, then the hub");
		return;
	}
	stop_asked = false;
	snprintf(refused, sizeof refused, "%s", !strncmp(text, "err ", 4) ? text + 4 : text);
	if (!strncmp(text, "err no play", 11))
		forget_play();
	else
		ui_status("The game did not stop it: %s", refused);
}

static void on_answer(struct pipe_answer *a)
{
	double now = now_s();
	bool button = a->tag == T_PLAY || a->tag == T_STOP;
	if (!button && inflight > 0)
		inflight--;
	asked = true;
	if (a->how == PIPE_NO_GAME) {
		if (connected)
			ui_status("The game is not running any more");
		forget_game();
		silent[0] = 0;
		next_mods = now + 2;
		if (button)
			ui_status("The game is not running");
		return;
	}
	if (a->how == PIPE_NO_ANSWER) {
		snprintf(silent, sizeof silent, "its pipe stayed busy or gave nothing back");
		if (button) {
			play_asked = stop_asked = false;
			ui_status("The game did not answer: try again");
		}
		return;
	}
	const char *t = a->text ? a->text : "";
	if (a->pid) {
		/* Another process: the game was started again between two questions. All asked anew. */
		if (game_pid && a->pid != game_pid) {
			forget_game();
			next_mods = now;
			ui_status("The game was started again: the editor asks it anew");
		}
		game_pid = a->pid;
	}
	if (!connected) {
		connected = true;
		next_status = 0;
	}
	if (!strncmp(t, "err timeout", 11)) {
		snprintf(silent, sizeof silent, "%s", t + 4);
		if (button) {
			play_asked = stop_asked = false;
			ui_status("The game did not answer: %s", t + 4);
		}
		return;
	}
	silent[0] = 0;
	switch (a->tag) {
	case T_MODS: on_mods(t); break;
	case T_VERSION: on_version(t); break;
	case T_STATUS: on_status(t); break;
	case T_PLAY: on_play(t); break;
	case T_STOP: on_stop(t); break;
	}
}

/* ---- once a frame, or while the window is still ---- */

void game_enable(bool on)
{
	enabled = on;
}

static void take_and_ask(void)
{
	double now = now_s();
	struct pipe_answer a;
	while (pipe_take(&a)) {
		on_answer(&a);
		free(a.text);
	}
	if (play_asked && now - play_asked_at > 3)
		play_asked = false;
	if (stop_asked && now - stop_asked_at > 3)
		stop_asked = false;
	if (!enabled || inflight)
		return;
	bool busy = pstate != PLAY_IDLE || play_asked || stop_asked;
	if (now >= next_mods) {
		send(T_MODS, "mods");
		next_mods = now + (connected ? 10 : 2);
	} else if (!connected) {
		return;
	} else if (!version_asked) {
		version_asked = true;
		send(T_VERSION, "facts");
	} else if (old) {
		return;
	} else if (now >= next_status) {
		send(T_STATUS, "playroom status");
		next_status = now + (busy ? 0.5 : 4);
	}
}

void game_frame(const char *mod, const char *mod_dir, const char *rel)
{
	if (strcmp(open_mod, mod ? mod : "") || strcmp(open_dir, mod_dir ? mod_dir : "")) {
		snprintf(open_mod, sizeof open_mod, "%s", mod ? mod : "");
		snprintf(open_dir, sizeof open_dir, "%s", mod_dir ? mod_dir : "");
		mods_known = mod_loaded = mod_same = false;
		next_mods = now_s();
	}
	snprintf(open_rel, sizeof open_rel, "%s", rel ? rel : "");
	take_and_ask();
	woken = false;
}

bool game_poll(void)
{
	char before[300], after[300], tip[900];
	int c;
	game_pill(before, sizeof before, &c, tip, sizeof tip);
	take_and_ask();
	game_pill(after, sizeof after, &c, tip, sizeof tip);
	if (strcmp(before, after))
		woken = true;
	return woken;
}

int game_state(void)
{
	if (!enabled && !asked)
		return GAME_OFF;
	if (!asked)
		return GAME_LOOKING;
	if (!connected)
		return silent[0] ? GAME_SILENT : GAME_OFF;
	if (silent[0])
		return GAME_SILENT;
	if (old)
		return GAME_OLD;
	if (!open_mod[0])
		return GAME_READY;
	if (!mods_known)
		return GAME_LOOKING;   /* the open mod asked for, not answered yet */
	if (!mod_loaded)
		return GAME_NO_MOD;
	if (!mod_same)
		return GAME_OTHER_DIR;
	return GAME_READY;
}

const char *game_version(void)
{
	return version;
}

bool game_paused(void)
{
	return connected && paused;
}

int game_play_state(const char **mod, const char **file, int *quest)
{
	if (mod)
		*mod = pstate != PLAY_IDLE ? pmod : NULL;
	if (file)
		*file = pstate != PLAY_IDLE ? pfile : NULL;
	if (quest)
		*quest = pquest;
	if (stop_asked && pstate == PLAY_PLAYING)
		return PLAY_STOPPING;
	if (play_asked && pstate == PLAY_IDLE)
		return PLAY_STARTING;
	return pstate;
}

bool game_play_known(void)
{
	return pknown;
}

const char *game_refused(void)
{
	return refused;
}

/* ---- Play and Stop ---- */

bool game_play(int x, int z, char f, char *why, size_t wn)
{
	if (!open_mod[0] || !open_rel[0]) {
		snprintf(why, wn, "no room open");
		return false;
	}
	if (game_state() != GAME_READY) {
		snprintf(why, wn, "the game cannot play it now");
		return false;
	}
	if (strchr(open_rel, '"') || strchr(open_mod, '"') || strchr(open_mod, ' ')) {
		snprintf(why, wn, "the file's or the mod's name has a double quote or a space the game's pipe cannot take");
		return false;
	}
	char line[1024];
	int n = snprintf(line, sizeof line, strchr(open_rel, ' ') ? "playroom %s \"%s\"" : "playroom %s %s", open_mod, open_rel);
	if (x >= 0 && n > 0 && (size_t)n < sizeof line)
		snprintf(line + n, sizeof line - (size_t)n, f ? " %d,%d,%c" : " %d,%d", x, z, f);
	if (strlen(line) > pipe_line_max()) {
		snprintf(why, wn, "the command is %zu bytes: the game's pipe takes %zu (a shorter file name)", strlen(line),
		         pipe_line_max());
		return false;
	}
	if (!pipe_send(T_PLAY, line)) {
		snprintf(why, wn, "the editor's queue to the game is full");
		return false;
	}
	refused[0] = 0;
	if (pstate == PLAY_IDLE) {
		play_asked = true;
		play_asked_at = now_s();
	}
	return true;
}

void game_stop(void)
{
	if (pipe_send(T_STOP, "playroom stop")) {
		stop_asked = true;
		stop_asked_at = now_s();
	}
}

/* ---- the pill in the top bar ---- */

void game_pill(char *out, size_t n, int *colour, char *tip, size_t tn)
{
	int st = game_state();
	*colour = C_FAINT;
	tip[0] = 0;
	switch (st) {
	case GAME_LOOKING:
		snprintf(out, n, "Looking for the game\xE2\x80\xA6");
		return;
	case GAME_OFF:
		snprintf(out, n, "Game not running");
		snprintf(tip, tn, "Start the game with RQ MOD (the Mods copy) and load a save: the editor finds it on its "
		         "own, through RQ MOD's pipe, and Play plays the room in it from the hub.");
		return;
	case GAME_SILENT:
		*colour = C_WARN;
		snprintf(out, n, "The game does not answer");
		snprintf(tip, tn, "RQ MOD's pipe: %s. The editor asks again in a moment.", silent);
		return;
	case GAME_OLD:
		*colour = C_WARN;
		snprintf(out, n, "RQ MOD %s: Play needs a newer one", version[0] ? version : "(too old)");
		snprintf(tip, tn, "This RQ MOD has no rqmod-ctl playroom, which plays a room from the editor: update it.");
		return;
	case GAME_NO_MOD:
		*colour = C_WARN;
		snprintf(out, n, "Game running \xC2\xB7 %s not loaded", open_mod);
		snprintf(tip, tn, "RQ MOD %s runs without %s: is the mod in the game's mods folder, turned on, and does the "
		         "game have what its mod.json asks for? The game's logs\\rqmod.log says why.", version, open_mod);
		return;
	case GAME_OTHER_DIR: {
		*colour = C_WARN;
		char a[1100], b[1100];
		snprintf(out, n, "Game running \xC2\xB7 %s from another folder", open_mod);
		snprintf(tip, tn, "The game runs %s from %s, not from the folder the editor has open (%s): Play would "
		         "play that copy's room.", open_mod, path_shown(mod_game_dir, a, sizeof a),
		         path_shown(open_dir, b, sizeof b));
		return;
	}
	}
	const char *pm, *pf;
	int q;
	int ps = game_play_state(&pm, &pf, &q);
	if (paused) {
		*colour = C_WARN;
		snprintf(out, n, "Game paused");
		snprintf(tip, tn, "rqmod-ctl pause holds the game on a frame: Play waits for rqmod-ctl resume.");
	} else if (ps == PLAY_STOPPING) {
		*colour = C_WARN;
		snprintf(out, n, "Stopping\xE2\x80\xA6");
		snprintf(tip, tn, "The play's quest ends as with the escape device: its result screen, then the hub.");
	} else if (ps == PLAY_STARTING) {
		*colour = C_PLAY;
		snprintf(out, n, "Starting the play\xE2\x80\xA6");
		snprintf(tip, tn, "The game builds the room and starts its quest from the hub: the party walks into it "
		         "in a moment.");
	} else if (ps == PLAY_PLAYING) {
		*colour = C_PLAY;
		bool here = pm && pf && !strcmp(pm, open_mod) && same_file(pf, open_rel);
		snprintf(out, n, here ? "Playing in the game" : "Playing in the game \xC2\xB7 %s %s", pm ? pm : "", pf ? pf : "");
		snprintf(tip, tn, "The game plays %s's %s on quest %d, a quest of RQ MOD's own that leaves nothing in the "
		         "save. Play builds the room again and walks the party into it; Stop ends the quest.",
		         pm ? pm : "?", pf ? pf : "?", q);
	} else {
		*colour = C_OK;
		snprintf(out, n, "Game running \xC2\xB7 RQ MOD %s", version[0] ? version : "");
		snprintf(tip, tn, "RQ MOD %s runs %s from this folder: Play plays the room in it, from the hub.", version,
		         open_mod[0] ? open_mod : "the mod");
	}
}
