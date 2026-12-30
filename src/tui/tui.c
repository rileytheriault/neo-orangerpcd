//
// Created by Riley J. Theriault (she/her) on 12/25/26.
// Email: rileyjtheriault@gmail.com
//

#include "tui/tui.h"

#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/select.h>

static struct termios term;
static int raw_enabled = false;
volatile sig_atomic_t resized = 0;
jmp_buf err_jmp;

static void handle_sigwinch(int sig) {
    resized = 1;
}

void get_term_size(term_size_t * size) {
    struct winsize ws;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0 && ws.ws_row > 0) {
        size->cols = ws.ws_col;
        size->rows = ws.ws_row;
    }
}

int enable_raw_mode() {
    if (!isatty(STDIN_FILENO) || tcgetattr(STDIN_FILENO, &term) != 0) {
        return -1;
    }
    struct termios raw_term = term;
    raw_term.c_iflag &= ~(ICRNL | IXON);
    raw_term.c_lflag &= ~(ICANON | ECHO | ISIG);
    raw_term.c_cc[VMIN] = 0;
    raw_term.c_cc[VTIME] = 1;
    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw_term) != 0) {
        return -1;
    }
    raw_enabled = 1;
    struct sigaction sa = { 0 };
    sa.sa_handler = handle_sigwinch;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGWINCH, &sa, NULL);
    const char str[] = "\033[?1049h\033[?25l";
    write(STDOUT_FILENO, str, sizeof(str) - 1);
    return 0;
}

void disable_raw_mode() {
    if (raw_enabled) {
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &term);
        raw_enabled = 0;
    }
    const char str[] = "\033[0m\033[?25h\033[?1049l";
    write(STDOUT_FILENO, str, sizeof(str) - 1);
}

static int wait_byte(uint8_t * out, const int timeout_ms) {
    fd_set rfds;
    FD_ZERO(&rfds);
    FD_SET(STDIN_FILENO, &rfds);
    struct timeval tv = {
        .tv_sec = timeout_ms / 1000,
        .tv_usec = (timeout_ms % 1000) * 1000
    };
    const int r = select(STDIN_FILENO + 1, &rfds, NULL, NULL, &tv);
    if (r <= 0) return 0;
    return read(STDIN_FILENO, out, 1) == 1;
}

void read_key(key_event_t * ev) {
    uint8_t c;
    ev->code = KEY_NONE;
    ev->ch = '\0';
    if (!wait_byte(&c, 100)) {
        return;
    }

    switch (c) {
        case '\r':
        case '\n': {
            ev->code = KEY_ENTER;
            break;
        }
        case 0x7f:
        case '\b': {
            ev->code = KEY_BACKSPACE;
            break;
        }
        case 0x1b: {
            uint8_t seq[2];
            if (!wait_byte(&seq[0], 35)) {
                ev->code = KEY_ESC;
                break;
            }
            if (seq[0] == '[' || seq[0] == 'O') {
                if (!wait_byte(&seq[1], 35)) {
                    ev->code = KEY_ESC;
                    break;
                }
                switch (seq[1]) {
                    case 'A': {
                        ev->code = KEY_UP;
                        return;
                    }
                    case 'B': {
                        ev->code = KEY_DOWN;
                        return;
                    }
                    case 'C': {
                        ev->code = KEY_RIGHT;
                        return;
                    }
                    case 'D': {
                        ev->code = KEY_LEFT;
                        return;
                    }
                    default: {
                        break;
                    }
                }
            }
            break;
        }
        default: {
            ev->code = KEY_CHAR;
            ev->ch = (char)(c);
            break;
        }
    }
}
