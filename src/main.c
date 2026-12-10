/* rq-map-editor.exe: the window and the command line.
 *
 *   rq-map-editor [--game DIR] [--mod ID] [--mod-dir DIR] [--file REL] [--scale F]
 *        the window, on a game folder's mods (--mod-dir: a mod's folder outside the game's mods)
 *   rq-map-editor --check [FILE...] [--dir DIR | --game DIR [--mod ID]] [--out FILE] [--strict]
 *        each layout built and checked as RQ MOD does, then written in the editor's layout and
 *        read again
 *   rq-map-editor --format FILE...
 *   rq-map-editor --shot FILE.png --game DIR [--mod ID | --mod-dir DIR] [--file REL] [--do ACTION]...
 *   rq-map-editor --selftest FILE
 *
 * The game folder: --game, else the folder above the program's own (RQ MOD puts it in the game's
 * xsystem4 folder), else the program's own folder, else the last one used, else a picker. */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL_opengl.h>

#include "system4.h"
#include "system4/file.h"

#include "editor.h"

SDL_Window *g_window;

static struct {
	const char *game, *mod, *mod_dir, *file, *dir, *out, *selftest;
	bool check, strict;
	char *files[512];
	int nfiles;
	const char *dos[256];
	int ndo;
	int format_at;
	const char *shot_path;
	int look;
	int w, h;
	bool size_given;
	float scale;
	int display;   /* --display: the monitor the window opens on (SDL's order, from 0) */
} A = { .look = -1, .w = 1440, .h = 900 };

static void usage(void)
{
	win_attach_console();
	printf(APP_NAME " " EDITOR_VERSION ": RQ MOD's rooms of cells for Rance Quest Magnum.\n\n"
	       "  " APP_EXE " [--game DIR] [--mod ID] [--mod-dir DIR] [--file REL] [--scale F]\n"
	       "  " APP_EXE " --check [FILE...] [--dir DIR | --game DIR [--mod ID]] [--out FILE.json] [--strict]\n"
	       "      each layout built and checked as RQ MOD does at rq.dungeon.room's call, on the game's\n"
	       "      files, then written in the editor's layout and read again: the same text when written\n"
	       "      twice and, when RQ MOD takes it, the same room. The files named, else every layout under\n"
	       "      --dir, else the mods' layouts (--mod: one mod's). Exit 0 when RQ MOD takes each, 3 when\n"
	       "      it refuses one (with --strict also one with a note), 1 when one could not be checked or\n"
	       "      does not read back the same, 2 for a command line that makes no sense.\n"
	       "  " APP_EXE " --format FILE...\n"
	       "      the files written in the editor's layout\n"
	       "  " APP_EXE " --shot FILE.png --game DIR [--mod ID | --mod-dir DIR] [--file REL]\n"
	       "      [--look copandon|parchment] [--size WxH] [--scale F] [--do ACTION]...\n"
	       "      the window drawn offscreen and saved. --do, before the shot: tool=paint|height|start|\n"
	       "      exit|spot|wide, shape=cell|line|box|fill, brush=solid|floor|TILE, newpatch, level=0-9|^|>|\n"
	       "      v|<, facing=N|E|S|W, side=N|S|E|W, paint=X,Z[:X,Z], erase=X,Z[:X,Z], skin=NAME, undo,\n"
	       "      redo, open=REL, problem=N (its row clicked), zoom=PIXELS, center=X,Z, hover=X,Z,\n"
	       "      modal=unsaved|new|changed|about, newname=NAME, print, printproblems, printlua (on\n"
	       "      stdout); save and new=NAME:SKIN:STARTER write the mod's files; export=FILE.glb the room\n"
	       "      for Blender with the game's pictures from your copy (for your own use, never in a mod's\n"
	       "      release; a line on stdout); frame: the actions after\n"
	       "      it wait for a frame drawn. The game running (RQ MOD's pipe, asked only from the first\n"
	       "      of these): game, pipe=NAME, gameplay[=X,Z[,F]] (Play; from a cell as F6), gamestop,\n"
	       "      gamewait=STATE[:SECS] (looking, off, silent, old, notloaded, otherdir, ready, idle,\n"
	       "      starting, playing, stopping, refused, version=X; 15 s), printgame\n"
	       "  " APP_EXE " --selftest FILE\n"
	       "      the editing calls tried on FILE (a copy: it is written), and each starting layout built\n"
	       "      in each skin\n"
	       "  --scale F: the size of the text and the layout, 1 to 4 (default: the display's; 1 for --shot)\n"
	       "  --display N: the window on monitor N (from 0), for the window or --shot (its status line says\n"
	       "      when another GPU than the one drawing shows that monitor)\n");
}

static void on_error(const char *msg)
{
	if (A.check || A.shot_path || A.format_at || A.selftest) {
		fprintf(stderr, "%s\n", msg);
		return;
	}
	win_message(APP_NAME, msg);
}

static void parent_of(char *dir)
{
	char *a = strrchr(dir, '/'), *b = strrchr(dir, '\\');
	char *s = a > b ? a : b;
	if (s)
		*s = 0;
}

static bool pick_game(char *out, size_t n)
{
	while (win_pick_folder("Pick Rance Quest Magnum's folder (the one with System40.ini)", out, n)) {
		if (game_dir_ok(out))
			return true;
		win_message(APP_NAME, "That folder is not the game's: it needs System40.ini and the game's archives. "
		            "Pick Rance Quest Magnum's own folder.");
	}
	return false;
}

static bool find_game(char *out, size_t n)
{
	if (A.game) {
		snprintf(out, n, "%s", A.game);
		return game_dir_ok(out);
	}
	char dir[1024];
	if (win_exe_dir(dir, sizeof dir)) {
		char up[1024];
		snprintf(up, sizeof up, "%s", dir);
		parent_of(up);
		if (game_dir_ok(up)) {
			snprintf(out, n, "%s", up);
			return true;
		}
		if (game_dir_ok(dir)) {
			snprintf(out, n, "%s", dir);
			return true;
		}
	}
	const char *last = settings_get("game");
	if (last && game_dir_ok(last)) {
		snprintf(out, n, "%s", last);
		return true;
	}
	if (A.check || A.shot_path || A.selftest)
		return false;
	return pick_game(out, n);
}

static void parse_args(int argc, char **argv)
{
	for (int i = 1; i < argc; i++) {
		const char *a = argv[i];
		if (!strcmp(a, "--game") && i + 1 < argc) {
			A.game = argv[++i];
		} else if (!strcmp(a, "--mod") && i + 1 < argc) {
			A.mod = argv[++i];
		} else if (!strcmp(a, "--mod-dir") && i + 1 < argc) {
			A.mod_dir = argv[++i];
		} else if (!strcmp(a, "--file") && i + 1 < argc) {
			A.file = argv[++i];
		} else if (!strcmp(a, "--do") && i + 1 < argc) {
			if (A.ndo < (int)(sizeof A.dos / sizeof A.dos[0]))
				A.dos[A.ndo++] = argv[++i];
			else
				i++;
		} else if (!strcmp(a, "--selftest") && i + 1 < argc) {
			A.selftest = argv[++i];
		} else if (!strcmp(a, "--check")) {
			A.check = true;
		} else if (!strcmp(a, "--strict")) {
			A.strict = true;
		} else if (!strcmp(a, "--dir") && i + 1 < argc) {
			A.dir = argv[++i];
		} else if (!strcmp(a, "--out") && i + 1 < argc) {
			A.out = argv[++i];
		} else if (!strcmp(a, "--format") && i + 1 < argc) {
			A.format_at = i + 1;
			return;
		} else if (!strcmp(a, "--shot") && i + 1 < argc) {
			A.shot_path = argv[++i];
		} else if (!strcmp(a, "--look") && i + 1 < argc) {
			A.look = look_find(argv[++i]);
			if (A.look < 0) {
				usage();
				exit(2);
			}
		} else if (!strcmp(a, "--size") && i + 1 < argc) {
			sscanf(argv[++i], "%dx%d", &A.w, &A.h);
			A.size_given = true;
		} else if (!strcmp(a, "--display") && i + 1 < argc) {
			A.display = atoi(argv[++i]);
			if (A.display < 0)
				A.display = 0;
		} else if (!strcmp(a, "--scale") && i + 1 < argc) {
			A.scale = (float)atof(argv[++i]);
			if (A.scale < 1 || A.scale > 4)
				A.scale = 0;
		} else if (!strcmp(a, "--help") || !strcmp(a, "-h")) {
			usage();
			exit(0);
		} else if (A.check && a[0] != '-' && A.nfiles < (int)(sizeof A.files / sizeof A.files[0])) {
			A.files[A.nfiles++] = argv[i];
		} else {
			usage();
			exit(2);
		}
	}
}

static float display_scale(int display)
{
	float s = ImGui_ImplSDL2_GetContentScaleForDisplay(display < 0 ? 0 : display);
	return s >= 1 && s <= 4 ? s : 1;
}

/* ---- --shot: draw into a framebuffer of our own and save it ---- */

static PFNGLGENFRAMEBUFFERSPROC p_gen_fb;
static PFNGLBINDFRAMEBUFFERPROC p_bind_fb;
static PFNGLFRAMEBUFFERTEXTURE2DPROC p_fb_tex;
static PFNGLCHECKFRAMEBUFFERSTATUSPROC p_fb_status;

static GLuint shot_fbo(int w, int h)
{
	p_gen_fb = (PFNGLGENFRAMEBUFFERSPROC)SDL_GL_GetProcAddress("glGenFramebuffers");
	p_bind_fb = (PFNGLBINDFRAMEBUFFERPROC)SDL_GL_GetProcAddress("glBindFramebuffer");
	p_fb_tex = (PFNGLFRAMEBUFFERTEXTURE2DPROC)SDL_GL_GetProcAddress("glFramebufferTexture2D");
	p_fb_status = (PFNGLCHECKFRAMEBUFFERSTATUSPROC)SDL_GL_GetProcAddress("glCheckFramebufferStatus");
	if (!p_gen_fb || !p_bind_fb || !p_fb_tex || !p_fb_status)
		return 0;
	GLuint tex, fbo;
	glGenTextures(1, &tex);
	glBindTexture(GL_TEXTURE_2D, tex);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glBindTexture(GL_TEXTURE_2D, 0);
	p_gen_fb(1, &fbo);
	p_bind_fb(GL_FRAMEBUFFER, fbo);
	p_fb_tex(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
	bool ok = p_fb_status(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
	p_bind_fb(GL_FRAMEBUFFER, 0);
	return ok ? fbo : 0;
}

static bool shot_save(int w, int h, const char *path)
{
	uint8_t *px = xmalloc((size_t)w * h * 4), *row = xmalloc((size_t)w * 4);
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px);
	for (int y = 0; y < h / 2; y++) {
		memcpy(row, px + (size_t)y * w * 4, (size_t)w * 4);
		memcpy(px + (size_t)y * w * 4, px + (size_t)(h - 1 - y) * w * 4, (size_t)w * 4);
		memcpy(px + (size_t)(h - 1 - y) * w * 4, row, (size_t)w * 4);
	}
	for (size_t i = 0; i < (size_t)w * h; i++)
		px[i * 4 + 3] = 255;
	bool ok = save_png(path, px, w, h);
	free(px);
	free(row);
	return ok;
}

/* ---- main ---- */

static void on_abort(int sig)
{
	(void)sig;
	fputs(APP_EXE ": stopped by a failed check\n", stderr);
	fflush(stderr);
	_Exit(3);
}

static void core_message(const char *text)
{
	ui_status("%s", text);
}

static int run_dos(int from, int *failed)
{
	for (int i = from; i < A.ndo; i++) {
		if (!strcmp(A.dos[i], "frame"))
			return i + 1;
		UI.do_again = false;
		if (!ui_do(A.dos[i])) {
			fprintf(stderr, APP_EXE ": --do %s did nothing\n", A.dos[i]);
			(*failed)++;
		}
		if (UI.do_again) {
			UI.do_again = false;
			return i;
		}
	}
	return A.ndo;
}

int main(int argc, char **argv)
{
	parse_args(argc, argv);
	if (A.check || A.format_at || A.selftest)
		win_attach_console();
	if (A.check || A.format_at || A.shot_path || A.selftest) {
		_set_error_mode(_OUT_TO_STDERR);
		signal(SIGABRT, on_abort);
	}
	sys_silent = true;
	sys_error_handler = on_error;
	win_init();
	CORE.status = core_message;
	CORE.scale = 1;

	if (A.format_at)
		return run_format(argc, argv, A.format_at);
	char dir[1024] = "";
	if (A.check || A.selftest) {
		/* the game's files for the builder's props: without them a skin's props are left out, with notes */
		if (!find_game(dir, sizeof dir) || !game_open(dir)) {
			fprintf(stderr, APP_EXE ": no game folder (use --game DIR): the layouts cannot be checked as RQ MOD "
			        "checks them %s\n", G.errors);
			return 1;
		}
		if (A.selftest) {
			UI.shot = true;
			ui_init(dir, NULL, NULL, NULL);
			return run_selftest(A.selftest);
		}
		return run_check(A.nfiles, A.files, A.dir, dir, A.mod, A.out, A.strict);
	}
	if (!find_game(dir, sizeof dir)) {
		if (A.shot_path)
			fprintf(stderr, APP_EXE ": no game folder (use --game DIR)\n");
		return 1;
	}

	SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
	if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
		on_error(SDL_GetError());
		return 1;
	}
	if (!game_open(dir)) {
		char msg[4200];
		snprintf(msg, sizeof msg, "Could not open the game in %s: %s", dir, G.errors);
		on_error(msg);
		return 1;
	}
	if (!G.rq) {
		char msg[1400];
		snprintf(msg, sizeof msg, APP_NAME " lays out rooms for Rance Quest Magnum and RQ MOD; %s in %s is another "
		         "game. Pick Rance Quest Magnum's folder.", G.title, dir);
		on_error(msg);
		if (!A.shot_path && !A.game) {
			char other[1024];
			if (pick_game(other, sizeof other)) {
				settings_set("game", other);
				win_relaunch(other);
			}
		}
		return 1;
	}
	if (!A.shot_path)
		settings_set("game", dir);

	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
	SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
	Uint32 flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
	if (A.shot_path)
		flags |= SDL_WINDOW_HIDDEN;
	int ww = A.w, wh = A.h;
	if (A.shot_path) {
		CORE.scale = A.scale > 0 ? A.scale : 1;
	} else {
		CORE.scale = A.scale > 0 ? A.scale : display_scale(A.display);
		if (!A.size_given) {
			ww = (int)(A.w * CORE.scale);
			wh = (int)(A.h * CORE.scale);
		}
		SDL_Rect r;
		if (SDL_GetDisplayUsableBounds(A.display, &r) == 0) {
			if (ww > r.w - 40) ww = r.w - 40;
			if (wh > r.h - 60) wh = r.h - 60;
		}
	}
	if (A.display >= SDL_GetNumVideoDisplays())
		A.display = 0;
	g_window = SDL_CreateWindow(APP_NAME, SDL_WINDOWPOS_CENTERED_DISPLAY(A.display), SDL_WINDOWPOS_CENTERED_DISPLAY(A.display),
	                            ww, wh, flags);
	if (!g_window) {
		on_error(SDL_GetError());
		return 1;
	}
	SDL_SetWindowMinimumSize(g_window, 1000, 600);
	SDL_GLContext gl = SDL_GL_CreateContext(g_window);
	if (!gl) {
		on_error(SDL_GetError());
		return 1;
	}
	SDL_GL_MakeCurrent(g_window, gl);
	SDL_GL_SetSwapInterval(A.shot_path ? 0 : 1);
	frame_look(g_window);

	igCreateContext(NULL);
	ImGuiIO *io = igGetIO_Nil();
	io->IniFilename = NULL;
	int look = A.look >= 0 ? A.look : A.shot_path ? LOOK_COPANDON : look_find(settings_get("look"));
	look_apply(look < 0 ? LOOK_COPANDON : look);
	fonts_load(G.font);
	ImGui_ImplSDL2_InitForOpenGL(g_window, gl);
	ImGui_ImplOpenGL3_Init("#version 130");

	UI.shot = A.shot_path != NULL;
	ui_init(dir, A.mod_dir, A.mod, A.file);
	int failed_dos = 0;
	int next_do = 0;
	unsigned last_do_frame = 0;

	GLuint fbo = 0;
	if (A.shot_path) {
		fbo = shot_fbo(A.w, A.h);
		if (!fbo) {
			fprintf(stderr, APP_EXE ": no framebuffer for --shot\n");
			return 1;
		}
	}

	char title[1600] = "", want_title[1600];
	int code = 0;
	/* A still window draws nothing: after the last event 36 frames (0.6 s at 60 a second, Dear
	 * ImGui's delays, a tooltip's 0.4 s) let it settle, then the loop waits for the next event, waking
	 * each half second to look at the file on disk and to take the game's answers, and draws again
	 * only for an event, a file changed or the game's state changed. Each frame is paced to 60 a
	 * second at most after the swap (frame.c). */
	const int awake_frames = 36;
	int awake = awake_frames;
	for (bool run = true; run; UI.frame++) {
		SDL_Event ev;
		bool wait = !fbo && awake <= 0 && !ui_animating();
		int have;
		for (;;) {
			have = wait ? SDL_WaitEventTimeout(&ev, 500) : SDL_PollEvent(&ev);
			if (have || !wait || ui_poll_disk() || game_poll())
				break;
		}
		if (have || wait)
			awake = awake_frames;
		else if (awake > 0)
			awake--;
		for (; have; have = SDL_PollEvent(&ev)) {
			ImGui_ImplSDL2_ProcessEvent(&ev);
			bool close = ev.type == SDL_QUIT
			          || (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_CLOSE);
			if (close && ui_wants_quit())
				run = false;
			/* Moved to another monitor: its GPU and refresh rate, and its scale. */
			if (ev.type == SDL_WINDOWEVENT && (ev.window.event == SDL_WINDOWEVENT_MOVED || ev.window.event == SDL_WINDOWEVENT_DISPLAY_CHANGED))
				frame_look(g_window);
			if (!A.shot_path && !A.scale && ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_DISPLAY_CHANGED) {
				float s = display_scale(ev.window.data1);
				if (s != CORE.scale) {
					CORE.scale = s;
					look_apply(LOOK);
				}
			}
		}
		/* the --do actions once the window has laid itself out, the shot a few frames after the last */
		if (A.shot_path && UI.frame == 3)
			next_do = run_dos(0, &failed_dos), last_do_frame = UI.frame;
		ImGui_ImplOpenGL3_NewFrame();
		ImGui_ImplSDL2_NewFrame();
		igNewFrame();
		ui_frame();
		igRender();
		if (UI.quit)
			run = false;
		ui_title(want_title, sizeof want_title);
		if (strcmp(title, want_title)) {
			snprintf(title, sizeof title, "%s", want_title);
			SDL_SetWindowTitle(g_window, title);
		}
		if (fbo)
			p_bind_fb(GL_FRAMEBUFFER, fbo);
		glViewport(0, 0, (int)(io->DisplaySize.x * io->DisplayFramebufferScale.x), (int)(io->DisplaySize.y * io->DisplayFramebufferScale.y));
		ImVec4_c bg = colv(C_BG);
		glClearColor(bg.x, bg.y, bg.z, 1);
		glClear(GL_COLOR_BUFFER_BIT);
		ImGui_ImplOpenGL3_RenderDrawData(igGetDrawData());
		if (fbo) {
			if (UI.frame > 3 && next_do < A.ndo) {
				next_do = run_dos(next_do, &failed_dos);
				last_do_frame = UI.frame;
			} else if (UI.frame > 3 && UI.frame > last_do_frame + 4) {
				code = shot_save(A.w, A.h, A.shot_path) ? 0 : 1;
				if (code)
					fprintf(stderr, APP_EXE ": could not write %s\n", A.shot_path);
				else if (failed_dos)
					code = 1;
				run = false;
			}
			p_bind_fb(GL_FRAMEBUFFER, 0);
			SDL_Delay(4);
		} else {
			SDL_GL_SwapWindow(g_window);
			if (SDL_GetWindowFlags(g_window) & SDL_WINDOW_MINIMIZED)
				SDL_Delay(50);
			frame_pace();
		}
	}
	ImGui_ImplOpenGL3_Shutdown();
	ImGui_ImplSDL2_Shutdown();
	igDestroyContext(NULL);
	SDL_GL_DeleteContext(gl);
	SDL_DestroyWindow(g_window);
	SDL_Quit();
	_Exit(code);
}
