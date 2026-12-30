//
// Created by Riley J. Theriault (she/her) on 12/25/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_TUI_H
#define ORANGERPCD_TUI_H

#include <signal.h>
#include <setjmp.h>

typedef struct {
    int rows;
    int cols;
} term_size_t;

typedef enum {
    KEY_NONE = 0,
    KEY_UP,
    KEY_DOWN,
    KEY_LEFT,
    KEY_RIGHT,
    KEY_ENTER,
    KEY_ESC,
    KEY_BACKSPACE,
    KEY_CHAR
} key_code_t;

typedef struct {
    key_code_t code;
    char ch;
} key_event_t;

typedef enum {
    RUNTIME_ERROR_NO_ERROR = 0,
    RUNTIME_ERROR_OOM,
    RUNTIME_ERROR_INVALID_TYPE_CAST,
    RUNTIME_ERROR_NO_SAVE_CALLBACK
} tui_runtime_error_t;

extern volatile sig_atomic_t resized;
extern jmp_buf err_jmp;

void get_term_size(term_size_t * size);

int enable_raw_mode();
void disable_raw_mode();

void read_key(key_event_t * ev);

#endif //ORANGERPCD_TUI_H
