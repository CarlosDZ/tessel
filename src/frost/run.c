#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include "app.h"
#include "encode.h"
#include "env.h"
#include "input.h"
#include "out.h"
#include "project.h"
#include "scene.h"

#define RUN_ESC_MS 40
#define RUN_FILE_MAX (1u << 30)
#define RUN_NEW 32
#define RUN_CW 8
#define RUN_CH 16

static struct app run_app;
static struct scene run_scene;
static struct icons run_icon_set;
static struct enc run_enc;
static struct input run_in;
static struct termios run_saved;
static int run_pipe[2] = {-1, -1};
static volatile sig_atomic_t run_resized, run_ended;
static int run_ask;

static void run_signal(int sig) {
	int saved = errno;
	ssize_t k;

	if (sig == SIGWINCH)
		run_resized = 1;
	else
		run_ended = 1;
	k = write(run_pipe[1], "", 1);
	(void)k;
	errno = saved;
}

static int run_signals(void) {
	static const int sigs[] = {SIGWINCH, SIGTERM, SIGHUP, SIGINT};
	struct sigaction sa;

	if (pipe2(run_pipe, O_CLOEXEC | O_NONBLOCK) < 0)
		return -1;
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = run_signal;
	sigemptyset(&sa.sa_mask);
	for (size_t i = 0; i < sizeof(sigs) / sizeof(sigs[0]); i++)
		if (sigaction(sigs[i], &sa, NULL) < 0)
			return -1;
	signal(SIGPIPE, SIG_IGN);
	return 0;
}

static int run_raw(void) {
	struct termios t;

	if (tcgetattr(0, &run_saved) < 0)
		return -1;
	t = run_saved;
	t.c_iflag &= ~(tcflag_t)(BRKINT | ICRNL | INPCK | ISTRIP | IXON);
	t.c_oflag &= ~(tcflag_t)OPOST;
	t.c_cflag |= CS8;
	t.c_lflag &= ~(tcflag_t)(ECHO | ICANON | IEXTEN | ISIG);
	t.c_cc[VMIN] = 1;
	t.c_cc[VTIME] = 0;
	return tcsetattr(0, TCSAFLUSH, &t);
}

static int run_out(const char *p, size_t n) {
	while (n) {
		ssize_t k = write(1, p, n);

		if (k < 0 && errno == EINTR)
			continue;
		if (k < 0 && errno == EAGAIN) {
			struct pollfd pf = {1, POLLOUT, 0};

			poll(&pf, 1, -1);
			continue;
		}
		if (k <= 0)
			return -1;
		p += k;
		n -= (size_t)k;
	}
	return 0;
}

static uint64_t run_now(void) {
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
}

static int run_size(struct app *a) {
	struct winsize ws;

	if (ioctl(1, TIOCGWINSZ, &ws) < 0 || !ws.ws_col || !ws.ws_row)
		return 0;
	if (ws.ws_xpixel >= ws.ws_col && ws.ws_ypixel >= ws.ws_row) {
		app_resize(a, ws.ws_col, ws.ws_row, ws.ws_xpixel / ws.ws_col,
		           ws.ws_ypixel / ws.ws_row);
		return 0;
	}
	app_resize(a, ws.ws_col, ws.ws_row, a->cw > 0 ? a->cw : RUN_CW,
	           a->ch > 0 ? a->ch : RUN_CH);
	return 1;
}

static int run_read(const char *path, char **out, size_t *len) {
	struct stat st;
	size_t got = 0;
	char *p;
	int fd = open(path, O_RDONLY | O_CLOEXEC);

	if (fd < 0)
		return -1;
	if (fstat(fd, &st) < 0) {
		int e = errno;

		close(fd);
		errno = e;
		return -1;
	}
	if (!S_ISREG(st.st_mode) || (uint64_t)st.st_size > RUN_FILE_MAX) {
		close(fd);
		errno = S_ISDIR(st.st_mode)   ? EISDIR
		        : S_ISREG(st.st_mode) ? EFBIG
		                              : EINVAL;
		return -1;
	}
	if (!(p = malloc((size_t)st.st_size + 1))) {
		close(fd);
		errno = ENOMEM;
		return -1;
	}
	while (got < (size_t)st.st_size) {
		ssize_t k = read(fd, p + got, (size_t)st.st_size - got);

		if (k < 0 && errno == EINTR)
			continue;
		if (k <= 0)
			break;
		got += (size_t)k;
	}
	close(fd);
	p[got] = 0;
	*out = p;
	*len = got;
	return 0;
}

static int run_write(const char *path, const void *p, size_t n) {
	char tmp[APP_PATH + 16];
	size_t len = strlen(path);
	mode_t mode = umask(0);
	struct stat st;
	int fd, rc = 0;

	umask(mode);
	mode = 0666 & ~mode;
	if (!stat(path, &st))
		mode = st.st_mode & 07777;
	if (len + 8 > sizeof(tmp)) {
		errno = ENAMETOOLONG;
		return -1;
	}
	memcpy(tmp, path, len);
	tmp[len] = '.';
	memset(tmp + len + 1, 'X', 6);
	tmp[len + 7] = 0;
	if ((fd = mkostemp(tmp, O_CLOEXEC)) < 0)
		return -1;
	for (size_t k = 0; k < n && !rc;) {
		ssize_t w = write(fd, (const char *)p + k, n - k);

		if (w < 0 && errno == EINTR)
			continue;
		if (w <= 0)
			rc = -1;
		else
			k += (size_t)w;
	}
	if (!rc && (fchmod(fd, mode) < 0 || fsync(fd) < 0))
		rc = -1;
	if (close(fd) < 0)
		rc = -1;
	if (!rc && rename(tmp, path) < 0)
		rc = -1;
	if (rc) {
		int e = errno;

		unlink(tmp);
		errno = e;
	}
	return rc;
}

static char *run_settings(size_t *len) {
	char path[APP_PATH], *text = NULL;

	*len = 0;
	if (env_settings(path, sizeof(path)) < 0 || run_read(path, &text, len) < 0)
		return NULL;
	return text;
}

static void run_save_settings(struct app *a) {
	char dir[APP_PATH], path[APP_PATH];
	size_t n = 4096, k;
	char *text = NULL;

	if (env_settings_dir(dir, sizeof(dir)) < 0 ||
	    env_settings(path, sizeof(path)) < 0)
		return;
	for (;;) {
		char *t = realloc(text, n);

		if (!t) {
			free(text);
			app_say(a, TEXT_ERR_MEMORY, NULL, NULL);
			return;
		}
		text = t;
		if ((k = app_settings(a, text, n)) < n)
			break;
		n = k + 1;
	}
	{
		char *slash = strrchr(dir, '/');

		*slash = 0;
		mkdir(dir, 0755);
		*slash = '/';
	}
	if ((mkdir(dir, 0755) < 0 && errno != EEXIST) ||
	    run_write(path, text, k) < 0)
		app_say(a, TEXT_ERR_SAVE, path, strerror(errno));
	free(text);
}

static struct theme *run_theme(struct app *a) {
	static const char *const sys = TESSEL_SYSCONF "/tundra/theme";
	char user[APP_PATH];
	const char *paths[2] = {sys, NULL};
	struct theme *t = theme_new();

	if (!t)
		return NULL;
	if (!env_theme(user, sizeof(user)))
		paths[1] = user;
	for (int i = 0; i < 2 && paths[i]; i++) {
		char *text;
		size_t len;

		if (run_read(paths[i], &text, &len) < 0)
			continue;
		if (theme_parse(t, text, len) == -2)
			app_theme_err(a, paths[i], t);
		free(text);
	}
	return t;
}

static int run_fail(struct app *a, const char *path, const char *why) {
	const char *args[2] = {path, why};
	char msg[APP_PATH + DOC_ERR + 64];

	text_fill(msg, sizeof(msg), text_get(&a->text, TEXT_RUN_OPEN), args, 2);
	fprintf(stderr, "%s\n", msg);
	return -1;
}

static int run_exists(struct app *a, const char *target, const char *path) {
	const char *args[2] = {target, path};
	char msg[2 * APP_PATH + 128];

	text_fill(msg, sizeof(msg), text_get(&a->text, TEXT_RUN_EXISTS), args, 2);
	fprintf(stderr, "%s\n", msg);
	return -1;
}

static int run_open(struct app *a, const char *path) {
	char *buf, err[DOC_ERR], target[APP_PATH];
	struct stat st;
	size_t len;
	int rc;

	snprintf(a->path, sizeof(a->path), "%s", path);
	if (run_read(path, &buf, &len) < 0) {
		if (errno != ENOENT)
			return run_fail(a, path, strerror(errno));
		if (app_new_doc(a, RUN_NEW, RUN_NEW) < 0)
			return run_fail(a, path, strerror(ENOMEM));
		return app_dialog(a, DLG_NEW, 0);
	}
	if (app_imports(buf, len)) {
		app_project_name(path, target, sizeof(target));
		if (stat(target, &st) == 0) {
			free(buf);
			return run_exists(a, target, path);
		}
		snprintf(a->path, sizeof(a->path), "%s", target);
	}
	rc = app_read(a, buf, len, path, err);
	free(buf);
	if (rc < 0)
		return run_fail(a, path, err[0] ? err : strerror(ENOMEM));
	return 0;
}

static void run_save(struct app *a) {
	char err[DOC_ERR];
	void *buf;
	size_t len;

	if (project_save(a->doc, &buf, &len, err) < 0) {
		app_say(a, TEXT_ERR_SAVE, a->path, err);
		return;
	}
	if (run_write(a->path, buf, len) < 0)
		app_say(a, TEXT_ERR_SAVE, a->path, strerror(errno));
	else
		app_saved(a, NULL);
	free(buf);
}

static void run_export(struct app *a) {
	char path[APP_PATH], err[DOC_ERR];
	void *buf;
	size_t len;
	int rc;

	app_export_name(a, path, sizeof(path));
	rc = app_export(a, &buf, &len, err);
	if (rc == 0 && run_write(path, buf, len) < 0) {
		rc = -2;
		snprintf(err, sizeof(err), "%s", strerror(errno));
	}
	free(buf);
	app_export_done(a, path, rc, err);
}

static void run_event(struct app *a, struct in_event *ev) {
	switch (ev->kind) {
	case IN_KEY:
		app_key(a, ev->key);
		break;
	case IN_PASTE:
		if (a->dlg != DLG_NONE && a->nfields)
			app_key(a, ev->key);
		break;
	case IN_POINTER:
		if (ev->pev.mods & KEY_ALT)
			ev->pev.mods |= KEY_SHIFT;
		app_pointer(a, &ev->pev);
		break;
	case IN_CELL:
		app_resize(a, a->cols, a->rows, ev->cw, ev->ch);
		enc_reset(&run_enc);
		break;
	}
}

static int run_requests(struct app *a) {
	for (;;) {
		switch (app_take_req(a)) {
		case REQ_NONE:
			return 0;
		case REQ_SAVE:
			run_save(a);
			break;
		case REQ_EXPORT:
			run_export(a);
			break;
		case REQ_SETTINGS:
			run_save_settings(a);
			break;
		case REQ_QUIT:
			return 1;
		default:
			break;
		}
	}
}

static void run_refs(struct app *a) {
	const char *want;

	for (int i = 0; i < 2 && (want = app_ref_wanted(a)); i++) {
		char path[APP_PATH], file[2 * APP_PATH], *buf = NULL;
		size_t len = 0;

		snprintf(path, sizeof(path), "%s", want);
		app_ref_file(a, path, file, sizeof(file));
		if (run_read(file, &buf, &len) < 0)
			buf = NULL;
		app_ref_loaded(a, path, buf, len);
		free(buf);
	}
}

static int run_draw(struct app *a, struct buf *b) {
	b->n = 0;
	b->failed = 0;
	run_refs(a);
	if (doc_flush(a->doc) < 0 || scene_build(&run_scene, a) < 0 ||
	    enc_frame(&run_enc, &run_scene, a->doc, a->other, b) < 0) {
		app_say(a, TEXT_ERR_MEMORY, NULL, NULL);
		return 0;
	}
	if (run_ask)
		enc_ask_cell(b);
	run_ask = 0;
	return run_out(b->p, b->n);
}

static int run_loop(struct app *a, struct buf *b) {
	for (;;) {
		struct pollfd pf[2] = {{0, POLLIN, 0}, {run_pipe[0], POLLIN, 0}};
		uint64_t now = run_now(), next = app_tick(a, now);
		int wait = next > now ? (int)(next - now) : next ? 0 : -1;
		struct in_event ev;
		char tmp[INPUT_BUF];
		int n;

		if (run_draw(a, b) < 0)
			return 1;
		if (input_waiting(&run_in) && (wait < 0 || wait > RUN_ESC_MS))
			wait = RUN_ESC_MS;
		n = poll(pf, 2, wait);
		if (n < 0 && errno != EINTR)
			return 1;
		if (pf[1].revents & POLLIN)
			while (read(run_pipe[0], tmp, sizeof(tmp)) > 0)
				;
		if (run_ended)
			return 1;
		if (run_resized) {
			run_resized = 0;
			run_ask = run_size(a);
			enc_reset(&run_enc);
		}
		app_tick(a, run_now());
		if (n == 0 && input_waiting(&run_in) && input_flush(&run_in, &ev))
			run_event(a, &ev);
		if (pf[0].revents & (POLLIN | POLLHUP | POLLERR)) {
			ssize_t k = read(0, tmp, sizeof(tmp));

			if (k <= 0 && !(k < 0 && (errno == EINTR || errno == EAGAIN)))
				return 1;
			for (size_t off = 0; k > 0 && off < (size_t)k;) {
				off += input_feed(&run_in, tmp + off, (size_t)k - off);
				while (input_next(&run_in, &ev))
					run_event(a, &ev);
			}
		}
		if (run_requests(a))
			return 0;
	}
}

static int run_icons(void) {
	char dir[4096], path[4096 + 64];

	if (icons_init(&run_icon_set) < 0)
		return -1;
	run_scene.icons = &run_icon_set;
	if (env_settings_dir(dir, sizeof(dir)) < 0)
		return 0;
	for (int i = 0; i < ICON_COUNT; i++)
		for (int k = 0; k < 2; k++) {
			char *buf = NULL;
			size_t len = 0;

			snprintf(path, sizeof(path), "%s/icons/%s.%s", dir, icon_name(i),
			         k ? "toas" : "toa");
			if (run_read(path, &buf, &len) < 0)
				continue;
			icons_set(&run_icon_set, i, buf, len);
			free(buf);
			break;
		}
	return 0;
}

int out_run(const char *file) {
	struct app *a = &run_app;
	struct buf b = {NULL, 0, 0, 0};
	struct theme *t;
	size_t len;
	char *settings = run_settings(&len);
	int rc;

	if (app_init(a, settings, len) < 0) {
		free(settings);
		return 1;
	}
	free(settings);
	app_dialogs(a, 0);
	if (!file) {
		fprintf(stderr, "%s\n", text_get(&a->text, TEXT_RUN_FILE));
		app_free(a);
		return 2;
	}
	if (!isatty(0) || !isatty(1)) {
		fprintf(stderr, "%s\n", text_get(&a->text, TEXT_RUN_TTY));
		app_free(a);
		return 1;
	}
	t = run_theme(a);
	app_theme(a, t);
	scene_init(&run_scene);
	if (run_icons() < 0) {
		app_free(a);
		free(t);
		return 1;
	}
	if (run_open(a, file) < 0 || run_signals() < 0 || run_raw() < 0) {
		app_free(a);
		free(t);
		return 1;
	}
	enc_init(&run_enc);
	input_init(&run_in);
	run_ask = run_size(a);
	enc_start(&b);
	rc = run_out(b.p, b.n) < 0 ? 1 : run_loop(a, &b);
	b.n = 0;
	enc_stop(&b);
	run_out(b.p, b.n);
	tcsetattr(0, TCSAFLUSH, &run_saved);
	buf_free(&b);
	enc_free(&run_enc);
	scene_free(&run_scene);
	app_free(a);
	free(t);
	return rc;
}
