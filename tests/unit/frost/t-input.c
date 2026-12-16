#include <string.h>

#include "input.c"
#include "test.h"

static struct input in;
static struct in_event ev;

static int feed(const char *s) {
	input_init(&in);
	input_feed(&in, s, strlen(s));
	return input_next(&in, &ev);
}

static int is_key(uint32_t code, unsigned mods) {
	return ev.kind == IN_KEY && ev.key.code == code && ev.key.mods == mods;
}

static int is_pev(int kind, int x, int y, int button, unsigned mods) {
	return ev.kind == IN_POINTER && ev.pev.kind == kind && ev.pev.x == x &&
	       ev.pev.y == y && ev.pev.button == button && ev.pev.mods == mods;
}

static int count(const char *s) {
	int n = 0;

	input_init(&in);
	input_feed(&in, s, strlen(s));
	while (input_next(&in, &ev))
		n++;
	return n;
}

static void test_keys(void) {
	CHECK(feed("\x1b[27u") && is_key(KEY_ESC, 0), "kitty esc");
	CHECK(feed("\x1b[115;5u") && is_key('s', KEY_CTRL), "ctrl+s");
	CHECK(feed("\x1b[115;6u") && is_key('S', KEY_CTRL),
	      "ctrl+shift+s is a capital s with ctrl");
	CHECK(feed("\x1b[97;3u") && is_key('a', KEY_ALT), "alt+a");
	CHECK(feed("\x1b[97;5:3u") == 0, "a release is not a key");
	CHECK(feed("a") && is_key('a', 0), "a letter");
	CHECK(feed("A") && is_key('A', 0), "a capital letter");
	CHECK(feed("\xc3\xb1") && is_key(0xf1, 0), "an utf-8 letter");
	CHECK(feed("\r") && is_key(KEY_ENTER, 0), "enter");
	CHECK(feed("\t") && is_key(KEY_TAB, 0), "tab");
	CHECK(feed("\x7f") && is_key(KEY_BACKSPACE, 0), "backspace");
	CHECK(feed("\x13") && is_key('s', KEY_CTRL), "legacy ctrl+s");
	CHECK(feed("\x1b[9;2u") && is_key(KEY_TAB, KEY_SHIFT), "shift+tab");
	CHECK(feed("\x1b[Z") && is_key(KEY_TAB, KEY_SHIFT), "legacy shift+tab");
	CHECK(feed("\x1b[A") && is_key(KEY_UP, 0), "up");
	CHECK(feed("\x1b[1;5D") && is_key(KEY_LEFT, KEY_CTRL), "ctrl+left");
	CHECK(feed("\x1b[1;2C") && is_key(KEY_RIGHT, KEY_SHIFT), "shift+right");
	CHECK(feed("\x1bOB") && is_key(KEY_DOWN, 0), "ss3 down");
	CHECK(feed("\x1b[H") && is_key(KEY_HOME, 0), "home");
	CHECK(feed("\x1b[F") && is_key(KEY_END, 0), "end");
	CHECK(feed("\x1b[3~") && is_key(KEY_DELETE, 0), "delete");
	CHECK(feed("\x1b[5;5~") && is_key(KEY_PGUP, KEY_CTRL), "ctrl+page up");
	CHECK(feed("\x1b[P") && is_key(KEY_F1, 0), "f1");
	CHECK(feed("\x1b[13~") && is_key(KEY_F1 + 2, 0), "f3");
	CHECK(feed("\x1b[15~") && is_key(KEY_F1 + 4, 0), "f5");
	CHECK(feed("\x1b[17~") && is_key(KEY_F1 + 5, 0), "f6");
	CHECK(feed("\x1b[24;2~") && is_key(KEY_F12, KEY_SHIFT), "shift+f12");
	CHECK(feed("\x1b[57404u") && is_key('5', 0), "keypad 5");
	CHECK(feed("\x1b[57414u") && is_key(KEY_ENTER, 0), "keypad enter");
	CHECK(feed("\x1b[57417u") && is_key(KEY_LEFT, 0), "keypad left");
	CHECK(feed("\x1bx") && is_key('x', KEY_ALT), "legacy alt+x");
	CHECK(feed("\x1b\x1b") && is_key(KEY_ESC, 0), "esc esc");
}

static void test_mouse(void) {
	CHECK(feed("\x1b[<0;101;41M") && is_pev(PEV_DOWN, 100, 40, 0, 0),
	      "left press in pixels");
	CHECK(feed("\x1b[<0;101;41m") && is_pev(PEV_UP, 100, 40, 0, 0),
	      "left release");
	CHECK(feed("\x1b[<2;5;6M") && is_pev(PEV_DOWN, 4, 5, 1, 0),
	      "right is the secondary button");
	CHECK(feed("\x1b[<1;5;6M") && is_pev(PEV_DOWN, 4, 5, 2, 0), "middle pans");
	CHECK(feed("\x1b[<32;7;8M") && is_pev(PEV_MOVE, 6, 7, 0, 0),
	      "a drag moves");
	CHECK(feed("\x1b[<35;7;8M") && is_pev(PEV_MOVE, 6, 7, -1, 0),
	      "a move with no button");
	CHECK(feed("\x1b[<64;1;1M") && ev.pev.kind == PEV_WHEEL &&
	          ev.pev.wheel == 1,
	      "wheel up zooms in");
	CHECK(feed("\x1b[<65;1;1M") && ev.pev.kind == PEV_WHEEL &&
	          ev.pev.wheel == -1,
	      "wheel down");
	CHECK(feed("\x1b[<66;1;1M") == 0, "a horizontal wheel is dropped");
	CHECK(feed("\x1b[<128;1;1M") == 0, "the back button is dropped");
	CHECK(feed("\x1b[<20;3;4M") &&
	          is_pev(PEV_DOWN, 2, 3, 0, KEY_SHIFT | KEY_CTRL),
	      "shift and ctrl on a press");
	CHECK(feed("\x1b[<8;3;4M") && is_pev(PEV_DOWN, 2, 3, 0, KEY_ALT),
	      "alt on a press");
}

static void test_stream(void) {
	const char *s = "\x1b[<0;10;20M";
	int got = 0;

	input_init(&in);
	for (size_t i = 0; s[i]; i++) {
		input_feed(&in, s + i, 1);
		got += input_next(&in, &ev);
	}
	CHECK(got == 1 && is_pev(PEV_DOWN, 9, 19, 0, 0),
	      "a sequence split byte by byte");

	CHECK(count("ab\x1b[27u\x1b[<0;1;1Mc") == 5, "five events in a row");
	CHECK(count("\x1b[200~ab\x1b[201~") == 2, "a paste gives its letters");
	input_init(&in);
	input_feed(&in, "\x1b[200~x\n", 8);
	CHECK(input_next(&in, &ev) && ev.kind == IN_PASTE && ev.key.code == 'x',
	      "pasted letters are paste events");
	CHECK(!input_next(&in, &ev) && in.paste,
	      "a newline in a paste is dropped and the paste goes on");
	input_feed(&in, "\x1b[20", 4);
	CHECK(!input_next(&in, &ev) && in.paste, "a split paste end waits");
	input_feed(&in, "1~q", 3);
	CHECK(input_next(&in, &ev) && ev.kind == IN_KEY && ev.key.code == 'q' &&
	          !in.paste,
	      "the paste ends");
	CHECK(feed("\x1b[6;16;8t") && ev.kind == IN_CELL && ev.cw == 8 &&
	          ev.ch == 16,
	      "the cell size reply");
	CHECK(count("\x1b]11;rgb:0/0/0\x1b\\q") == 1, "an osc reply is skipped");
	CHECK(count("\x1b_frost ok\x1b\\q") == 1, "an apc is skipped");
	CHECK(count("\x1b[?1u\x1b[?62c\x1b[>1;10;0cq") == 1,
	      "private replies are skipped");
	CHECK(count("\xff\xfeq") == 1, "bad utf-8 is skipped");
	CHECK(count("\x1b[1;2;3;4;5;6;7;8;9;10;11;12uq") == 1,
	      "too many fields stay one sequence");

	input_init(&in);
	input_feed(&in, "\x1b", 1);
	CHECK(!input_next(&in, &ev) && input_waiting(&in), "a lone esc waits");
	CHECK(input_flush(&in, &ev) && is_key(KEY_ESC, 0) && !input_waiting(&in),
	      "a lone esc is esc after a while");
	input_feed(&in, "\x1b[1;", 4);
	CHECK(!input_next(&in, &ev) && !input_flush(&in, &ev) &&
	          !input_waiting(&in),
	      "a cut sequence is dropped after a while");
}

static void test_full(void) {
	char big[INPUT_BUF + 100];
	size_t took;

	memset(big, 'z', sizeof(big));
	input_init(&in);
	took = input_feed(&in, big, sizeof(big));
	CHECK(took == INPUT_BUF, "the buffer takes what fits");
	CHECK(input_next(&in, &ev) && is_key('z', 0), "and gives it back");
	CHECK(input_feed(&in, big, sizeof(big)) == 1, "one byte frees one byte");

	input_init(&in);
	big[0] = 0x1b;
	big[1] = '[';
	memset(big + 2, '1', sizeof(big) - 2);
	input_feed(&in, big, INPUT_BUF);
	CHECK(input_next(&in, &ev) == 0 || ev.kind == IN_KEY,
	      "a run of digits does not stall");
	CHECK(in.pos > 0, "and is eaten");
}

int main(void) {
	test_keys();
	test_mouse();
	test_stream();
	test_full();
	return test_summary();
}
