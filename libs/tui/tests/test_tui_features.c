#define _XOPEN_SOURCE 600

#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <tui/tui.h>

typedef struct PtyPair {
    int master_fd;
    int slave_fd;
} PtyPair;

static PtyPair open_pty_pair(void)
{
    PtyPair pty = {-1, -1};

    pty.master_fd = posix_openpt(O_RDWR | O_NOCTTY);
    assert(pty.master_fd >= 0);
    assert(grantpt(pty.master_fd) == 0);
    assert(unlockpt(pty.master_fd) == 0);

    char *slave_name = ptsname(pty.master_fd);
    assert(slave_name != NULL);

    pty.slave_fd = open(slave_name, O_RDWR | O_NOCTTY);
    assert(pty.slave_fd >= 0);
    return pty;
}

static void set_nonblock(int fd)
{
    int flags = fcntl(fd, F_GETFL, 0);
    assert(flags >= 0);
    assert(fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0);
}

static void write_all(int fd, const char *bytes)
{
    size_t len = strlen(bytes);
    size_t offset = 0;
    while (offset < len) {
        ssize_t nwritten = write(fd, bytes + offset, len - offset);
        if (nwritten > 0) {
            offset += (size_t)nwritten;
            continue;
        }
        assert(nwritten < 0 && errno == EINTR);
    }
}

static size_t drain_fd(int fd, char *buffer, size_t cap)
{
    size_t used = 0;
    for (;;) {
        ssize_t nread = read(fd, buffer + used, cap - used);
        if (nread > 0) {
            used += (size_t)nread;
            if (used == cap) {
                return used;
            }
            continue;
        }
        if (nread == 0) {
            return used;
        }
        if (errno == EINTR) {
            continue;
        }
        assert(errno == EAGAIN || errno == EWOULDBLOCK);
        return used;
    }
}

static bool contains_bytes(const char *haystack, size_t haystack_len, const char *needle)
{
    size_t needle_len = strlen(needle);
    if (needle_len == 0 || needle_len > haystack_len) {
        return false;
    }

    for (size_t i = 0; i + needle_len <= haystack_len; ++i) {
        if (memcmp(haystack + i, needle, needle_len) == 0) {
            return true;
        }
    }
    return false;
}

static void sleep_for_release_timeout(void)
{
    struct timespec ts;
    ts.tv_sec = 0;
    ts.tv_nsec = 220000000;
    nanosleep(&ts, NULL);
}

static void present_and_drain(int master_fd)
{
    char output[8192];
    assert(tui_present() == TG_OK);
    (void)drain_fd(master_fd, output, sizeof(output));
}

static void set_cell(TuiCell *cell, const char *glyph, uint8_t width, uint32_t fg, uint32_t bg, uint16_t style)
{
    size_t len = strlen(glyph);
    assert(len < sizeof(cell->ch));

    memset(cell, 0, sizeof(*cell));
    memcpy(cell->ch, glyph, len + 1);
    cell->width = width;
    cell->fg = fg;
    cell->bg = bg;
    cell->style = style;
}

static void assert_cleared_buffer(void)
{
    TuiCell *buffer = tui_get_buffer();
    assert(buffer != NULL);

    for (int y = 0; y < tui_height(); ++y) {
        for (int x = 0; x < tui_width(); ++x) {
            TuiCell *cell = &buffer[(size_t)y * (size_t)tui_width() + (size_t)x];
            assert(strcmp(cell->ch, " ") == 0);
            assert(cell->width == 1);
            assert(cell->fg == TUI_COLOR_DEFAULT);
            assert(cell->bg == TUI_COLOR_DEFAULT);
            assert(cell->style == TUI_STYLE_NONE);
        }
    }
}

static void test_buffer_and_render(int master_fd)
{
    assert(tui_width() == 12);
    assert(tui_height() == 6);
    assert(tui_size().w == 12);
    assert(tui_size().h == 6);
    assert(tui_get_buffer() != NULL);

    tui_clear();
    assert_cleared_buffer();

    TuiCell *buffer = tui_get_buffer();
    set_cell(&buffer[0],
             "A",
             1,
             0xff0000u,
             0x002244u,
             TUI_STYLE_BOLD | TUI_STYLE_DIM | TUI_STYLE_ITALIC | TUI_STYLE_UNDERLINE | TUI_STYLE_REVERSE);
    set_cell(&buffer[1], "\xe4\xb8\xad", 2, 0x00ff88u, TUI_COLOR_DEFAULT, TUI_STYLE_NONE);
    set_cell(&buffer[2], "", 0, TUI_COLOR_DEFAULT, TUI_COLOR_DEFAULT, TUI_STYLE_NONE);

    char output[8192];
    assert(tui_present() == TG_OK);
    size_t output_len = drain_fd(master_fd, output, sizeof(output));
    assert(output_len > 0);
    assert(contains_bytes(output, output_len, "A"));
    assert(contains_bytes(output, output_len, "\xe4\xb8\xad"));

    tui_clear();
    assert_cleared_buffer();
    present_and_drain(master_fd);
}

static void test_keyboard(int master_fd)
{
    write_all(master_fd, "a");
    present_and_drain(master_fd);
    assert(tui_char_down('a'));
    assert(tui_char_clicked('a'));
    assert(!tui_char_repeated('a'));
    assert(tui_char_count('a') == 1);

    present_and_drain(master_fd);
    assert(tui_char_down('a'));
    assert(!tui_char_clicked('a'));
    assert(!tui_char_repeated('a'));
    assert(tui_char_count('a') == 0);

    write_all(master_fd, "a");
    present_and_drain(master_fd);
    assert(tui_char_down('a'));
    assert(!tui_char_clicked('a'));
    assert(tui_char_repeated('a'));
    assert(tui_char_count('a') == 1);

    sleep_for_release_timeout();
    present_and_drain(master_fd);
    assert(!tui_char_down('a'));

    write_all(master_fd, " ");
    present_and_drain(master_fd);
    assert(tui_key_clicked(TUI_KEY_SPACE));
    assert(tui_key_down(TUI_KEY_SPACE));
    assert(tui_char_clicked(' '));

    write_all(master_fd, "\x1b[A");
    present_and_drain(master_fd);
    assert(tui_key_down(TUI_KEY_UP));
    assert(tui_key_clicked(TUI_KEY_UP));
    assert(!tui_key_repeated(TUI_KEY_UP));
    assert(tui_key_count(TUI_KEY_UP) == 1);

    write_all(master_fd, "\x1b[A");
    present_and_drain(master_fd);
    assert(tui_key_down(TUI_KEY_UP));
    assert(!tui_key_clicked(TUI_KEY_UP));
    assert(tui_key_repeated(TUI_KEY_UP));
    assert(tui_key_count(TUI_KEY_UP) == 1);

    struct {
        TuiKey key;
        const char *bytes;
    } key_cases[] = {
        {TUI_KEY_ESCAPE, "\x1b"},
        {TUI_KEY_ENTER, "\r"},
        {TUI_KEY_BACKSPACE, "\x7f"},
        {TUI_KEY_TAB, "\t"},
        {TUI_KEY_DOWN, "\x1b[B"},
        {TUI_KEY_RIGHT, "\x1b[C"},
        {TUI_KEY_LEFT, "\x1b[D"},
        {TUI_KEY_HOME, "\x1b[H"},
        {TUI_KEY_END, "\x1b[F"},
        {TUI_KEY_PAGE_UP, "\x1b[5~"},
        {TUI_KEY_PAGE_DOWN, "\x1b[6~"},
        {TUI_KEY_INSERT, "\x1b[2~"},
        {TUI_KEY_DELETE, "\x1b[3~"},
    };

    for (size_t i = 0; i < sizeof(key_cases) / sizeof(key_cases[0]); ++i) {
        write_all(master_fd, key_cases[i].bytes);
        present_and_drain(master_fd);
        assert(tui_key_down(key_cases[i].key));
        assert(tui_key_clicked(key_cases[i].key));
        assert(tui_key_count(key_cases[i].key) == 1);
    }

    assert(!tui_key_down(TUI_KEY_NONE));
    assert(!tui_key_clicked(TUI_KEY_NONE));
    assert(!tui_key_repeated(TUI_KEY_NONE));
    assert(tui_key_count(TUI_KEY_NONE) == 0);
}

static void test_mouse(int master_fd)
{
    write_all(master_fd, "\x1b[<0;4;3M");
    present_and_drain(master_fd);
    TuiMouseState mouse = tui_mouse();
    TgVec2i pos = tui_mouse_pos();
    assert(mouse.x == 3);
    assert(mouse.y == 2);
    assert(pos.x == 3);
    assert(pos.y == 2);
    assert(mouse.moved);
    assert(tui_mouse_down(TUI_MOUSE_LEFT));
    assert(tui_mouse_clicked(TUI_MOUSE_LEFT));
    assert(!tui_mouse_released(TUI_MOUSE_LEFT));

    write_all(master_fd, "\x1b[<32;6;4M");
    present_and_drain(master_fd);
    mouse = tui_mouse();
    assert(mouse.x == 5);
    assert(mouse.y == 3);
    assert(tui_mouse_down(TUI_MOUSE_LEFT));
    assert(tui_mouse_dragged(TUI_MOUSE_LEFT));

    write_all(master_fd, "\x1b[<0;6;4m");
    present_and_drain(master_fd);
    assert(!tui_mouse_down(TUI_MOUSE_LEFT));
    assert(tui_mouse_released(TUI_MOUSE_LEFT));

    write_all(master_fd, "\x1b[<1;2;2M\x1b[<1;2;2m\x1b[<2;3;2M\x1b[<2;3;2m");
    present_and_drain(master_fd);
    assert(!tui_mouse_down(TUI_MOUSE_MIDDLE));
    assert(tui_mouse_clicked(TUI_MOUSE_MIDDLE));
    assert(tui_mouse_released(TUI_MOUSE_MIDDLE));
    assert(!tui_mouse_down(TUI_MOUSE_RIGHT));
    assert(tui_mouse_clicked(TUI_MOUSE_RIGHT));
    assert(tui_mouse_released(TUI_MOUSE_RIGHT));

    write_all(master_fd, "\x1b[<64;5;5M\x1b[<67;5;5M");
    present_and_drain(master_fd);
    mouse = tui_mouse();
    assert(mouse.wheel_y == 1);
    assert(mouse.wheel_x == 1);

    assert(!tui_mouse_down(TUI_MOUSE_BUTTON_COUNT));
    assert(!tui_mouse_clicked(TUI_MOUSE_BUTTON_COUNT));
    assert(!tui_mouse_released(TUI_MOUSE_BUTTON_COUNT));
    assert(!tui_mouse_dragged(TUI_MOUSE_BUTTON_COUNT));
}

int main(void)
{
    PtyPair pty = open_pty_pair();
    set_nonblock(pty.master_fd);

    int saved_stdin = dup(STDIN_FILENO);
    int saved_stdout = dup(STDOUT_FILENO);
    assert(saved_stdin >= 0);
    assert(saved_stdout >= 0);

    fflush(stdout);
    assert(dup2(pty.slave_fd, STDIN_FILENO) >= 0);
    assert(dup2(pty.slave_fd, STDOUT_FILENO) >= 0);
    close(pty.slave_fd);
    pty.slave_fd = -1;

    assert(tui_init((TgSizei){12, 6}) == TG_OK);

    test_buffer_and_render(pty.master_fd);
    test_keyboard(pty.master_fd);
    test_mouse(pty.master_fd);

    assert(tui_present() == TG_OK);
    tui_shutdown();

    fflush(stdout);
    assert(dup2(saved_stdin, STDIN_FILENO) >= 0);
    assert(dup2(saved_stdout, STDOUT_FILENO) >= 0);

    close(saved_stdin);
    close(saved_stdout);
    close(pty.master_fd);
    return 0;
}
