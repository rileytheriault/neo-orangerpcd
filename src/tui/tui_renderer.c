//
// Created by Riley J. Theriault (she/her) on 12/25/26.
// Email: rileyjtheriault@gmail.com
//

#include "tui/tui_renderer.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <inttypes.h>

static void tui_clear_screen() {
    const char str[] = "\033[2J\033[H";
    fwrite(str, 1, sizeof(str) - 1, stdout);
}

static struct tui_renderer renderer;

struct tui_renderer * tui_renderer_get() {
    return &renderer;
}

static void tui_runtime_error_to_str(const tui_runtime_error_t err, char * buf, const size_t buf_size) {
    switch (err) {
        case RUNTIME_ERROR_NO_ERROR: {
            snprintf(buf, buf_size, "<no error>");
            break;
        }
        case RUNTIME_ERROR_OOM: {
            snprintf(buf, buf_size, "Out of memory!");
            break;
        }
        case RUNTIME_ERROR_INVALID_TYPE_CAST: {
            snprintf(buf, buf_size, "Invalid element type cast! Cannot cast a %s element to a %s element!",
                tui_type_cast_err_expected_type, tui_type_cast_err_got_type);
            break;
        }
        case RUNTIME_ERROR_NO_SAVE_CALLBACK: {
            snprintf(buf, buf_size, "Setting is missing a save callback!");
        }
        default: {
            snprintf(buf, buf_size, "<unknown error>");
            break;
        }
    }
}

static void tui_init_framebuffer(const term_size_t * size) {
    const size_t buf_size = (size->cols * size->rows) * 2;
    renderer.frame_buffer = calloc(1, buf_size);
    if (renderer.frame_buffer == NULL) {
        longjmp(err_jmp, RUNTIME_ERROR_OOM);
    }
    renderer.buffer_pos = renderer.frame_buffer;
    renderer.buffer_end = renderer.frame_buffer + buf_size;
}

static void tui_resize_framebuffer(const term_size_t * size) {
    const size_t old_size = (size_t)(renderer.buffer_end - renderer.frame_buffer);
    const size_t new_size = (size->cols * size->rows) * 2;
    char * new_buffer = realloc(renderer.frame_buffer, new_size);
    if (new_buffer == NULL) {
        longjmp(err_jmp, RUNTIME_ERROR_OOM);
    }
    if (new_size > old_size) {
        memset(new_buffer + old_size, 0x00, new_size - old_size);
    }
    renderer.frame_buffer = new_buffer;
    renderer.buffer_pos = new_buffer;
    renderer.buffer_end = new_buffer + new_size;
}

static void tui_check_framebuffer(const size_t len) {
    if (renderer.buffer_end <= renderer.buffer_pos + len) {
        const size_t old_size = (size_t)(renderer.buffer_end - renderer.frame_buffer);
        const size_t new_size = (old_size + len) * 2;
        const size_t pos = (size_t)(renderer.buffer_pos - renderer.frame_buffer);
        char * new_buffer = realloc(renderer.frame_buffer, new_size);
        if (new_buffer == NULL) {
            longjmp(err_jmp, RUNTIME_ERROR_OOM);
        }
        memset(new_buffer + old_size, 0x00, new_size - old_size);
        renderer.frame_buffer = new_buffer;
        renderer.buffer_pos = new_buffer + pos;
        renderer.buffer_end = new_buffer + new_size;
    }
}

static void tui_clear_framebuffer() {
    memset(renderer.frame_buffer, 0x00, renderer.buffer_pos - renderer.frame_buffer);
    renderer.buffer_pos = renderer.frame_buffer;
}

static void tui_putchar(const char c) {
    tui_check_framebuffer(1);
    *(renderer.buffer_pos++) = c;
}

static void tui_put_nchars(const char c, const int n) {
    if (n <= 0) {
        return;
    }
    tui_check_framebuffer(n);
    memset(renderer.buffer_pos, c, n);
    renderer.buffer_pos += n;
}

static void tui_put(const char * str, const int len) {
    if (len <= 0) {
        return;
    }
    tui_check_framebuffer(len);
    memcpy(renderer.buffer_pos, str, len);
    renderer.buffer_pos += len;
}

static void tui_put_pad(int pad) {
    if (pad <= 0) {
        return;
    }
    tui_check_framebuffer(pad);
    const uint64_t spaces = 0x2020202020202020;
    for (; pad >= sizeof(spaces); pad -= sizeof(spaces)) {
        memcpy(renderer.buffer_pos, &spaces, sizeof(spaces));
        renderer.buffer_pos += sizeof(spaces);
    }
    memcpy(renderer.buffer_pos, &spaces, pad);
    renderer.buffer_pos += pad;
}

static void tui_apply_colors(const struct tui_element * elem) {
    char buf[64];
    const int snprintf_ret = snprintf(buf, sizeof(buf), "\033[38;5;%" PRIu8 ";48;5;%" PRIu8 "m", elem->color.fg, elem->color.bg);
    if (snprintf_ret < 0 || snprintf_ret >= sizeof(buf)) {
        return;
    }
    tui_put(buf, snprintf_ret);
}

static void tui_reset_colors() {
    const char str[] = "\033[0m";
    tui_put(str, sizeof(str) - 1);
}

static void tui_apply_highlight() {
    const char str[] = "\033[48;5;208;97m";
    tui_put(str, sizeof(str) - 1);
}

static void tui_show_cursor() {
    const char str[] = "\033[?25h";
    fwrite(str, 1, sizeof(str) - 1, stdout);
}

static void tui_hide_cursor() {
    const char str[] = "\033[?25l";
    fwrite(str, 1, sizeof(str) - 1, stdout);
}

static void tui_move_cursor(const int row, const int col) {
    char buf[64];
    const int snprintf_ret = snprintf(buf, sizeof(buf), "\033[%d;%dH", row, col);
    if (snprintf_ret < 0 || snprintf_ret >= sizeof(buf)) {
        return;
    }
    tui_put(buf, snprintf_ret);
}

static void tui_render_buffer() {
    fwrite(renderer.frame_buffer, 1, renderer.buffer_pos - renderer.frame_buffer, stdout);
    fflush(stdout);
}

static void tui_render_element(struct tui_element * elem) {
    if (!tui_element_is_visible(elem)) {
        return;
    }
    switch (elem->type) {
        case ELEMENT_TYPE_PADDING: {
            break;
        }
        case ELEMENT_TYPE_TEXT: {
            tui_render_text_element(tui_element_to_text_element_const(elem));
            break;
        }
        case ELEMENT_TYPE_BOX: {
            tui_render_box(tui_element_to_box_element(elem));
            break;
        }
        case ELEMENT_TYPE_NAV: {
            tui_render_nav_element(tui_element_to_nav_element_const(elem));
            break;
        }
        case ELEMENT_TYPE_STRING_SETTING: {
            tui_render_string_setting(tui_element_to_string_setting_const(elem));
            break;
        }
        case ELEMENT_TYPE_INT_SETTING: {
            tui_render_int_setting(tui_element_to_int_setting_const(elem));
            break;
        }
        case ELEMENT_TYPE_TOGGLE_SETTING: {
            tui_render_toggle_setting(tui_element_to_toggle_setting_const(elem));
            break;
        }
        case ELEMENT_TYPE_OPTION_BAR: {
            tui_render_option_bar(tui_element_to_option_bar_const(elem));
            break;
        }
        default: {
            break;
        }
    }
    return;
}

void tui_render_text_element(const struct tui_text_element * elem) {
    const char * cur_pos = elem->text;
    int rem_len = elem->text_len;
    for (int line = 0; line < elem->e.size.height && rem_len > 0; ++line) {
        tui_move_cursor(elem->e.origin.row + line, elem->e.origin.col);
        int line_len;
        int skip = 0;
        if (rem_len <= elem->e.size.width) {
            line_len = rem_len;
        } else {
            const char * cutoff = cur_pos + elem->e.size.width;
            for (const char * p = cutoff; p >= cur_pos; --p) {
                if (*p == ' ') {
                    skip++;
                    cutoff = p;
                    break;
                }
            }
            line_len = cutoff - cur_pos;
        }
        const int pad = (elem->e.size.width - line_len) / 2;
        tui_apply_colors(renderer.parent);
        tui_put_pad(pad);
        tui_apply_colors(&elem->e);
        tui_put(cur_pos, line_len);
        tui_apply_colors(renderer.parent);
        tui_put_pad(pad);
        rem_len -= line_len + skip;
        cur_pos += line_len + skip;
    }

    tui_reset_colors();
}

static void tui_render_setting(const struct tui_setting * elem, const char * val_text, const int val_text_len) {
    tui_move_cursor(elem->e.origin.row, elem->e.origin.col);
    if (tui_element_is_highlighted(&elem->e)) {
        tui_apply_highlight();
    } else {
        tui_apply_colors(&elem->e);
    }
    const int width = elem->e.size.width;
    if (elem->name_len >= width) {
        const char str[] = "...";
        if (width < sizeof(str) - 1) {
            tui_put(str, width);
            goto end;
        }
        tui_put(elem->name, width - sizeof(str) - 1);
        tui_put(str, sizeof(str) - 1);
        goto end;
    }
    tui_put(elem->name, elem->name_len);
    const int remaining_len = width - elem->name_len - 1;
    if (val_text_len > remaining_len) {
        tui_putchar(' ');
        const char str[] = "...";
        if (remaining_len < sizeof(str) - 1) {
            tui_put(str, remaining_len);
            goto end;
        }
        tui_put(val_text, remaining_len - (sizeof(str) - 1));
        tui_put(str, sizeof(str) - 1);
        goto end;
    }
    const int inner_pad = remaining_len - val_text_len;
    tui_put_nchars('.', inner_pad);
    tui_putchar(' ');
    tui_put(val_text, val_text_len);
end:
    tui_reset_colors();
}

void tui_render_string_setting(const struct tui_string_setting * elem) {
    tui_render_setting(&elem->s, elem->val, elem->val_len);
}

void tui_render_int_setting(const struct tui_int_setting * elem) {
    tui_render_setting(&elem->s, elem->val_chars, elem->val_chars_len);
}

void tui_render_toggle_setting(const struct tui_toggle_setting * elem) {
    tui_render_setting(&elem->s, elem->text, strlen(elem->text));
}

void tui_render_nav_element(const struct tui_nav_element * elem) {
    tui_move_cursor(elem->e.origin.row, elem->e.origin.col);
    if (tui_element_is_highlighted(&elem->e)) {
        tui_apply_highlight();
    } else {
        tui_apply_colors(&elem->e);
    }
    const int width = elem->e.size.width;
    if (elem->name_len + 2 > width) {
        const char str[] = "...";
        if (width < sizeof(str) - 1) {
            tui_put(str, width);
            goto end;
        }
        tui_put(elem->name, width - sizeof(str) - 1);
        tui_put(str, sizeof(str) - 1);
        goto end;
    }
    tui_put(elem->name, elem->name_len);
    const int remaining_len = width - elem->name_len - 2;
    tui_put_nchars('.', remaining_len);
    tui_putchar(' ');
    tui_putchar('>');
end:
    tui_reset_colors();
}

void tui_render_option_bar(const struct tui_option_bar * elem) {
    struct tui_option_bar_option * child;
    list_for_each_entry(child, &elem->children, e.list) {
        if (!tui_element_is_visible(&child->e)) {
            continue;
        }
        tui_render_option_bar_option(child);
    }
}

void tui_render_option_bar_option(const struct tui_option_bar_option * elem) {
    const int row = elem->e.origin.row;
    const int col = elem->e.origin.col;
    const int width = elem->e.size.width;
    if (tui_element_is_highlighted(&elem->e)) {
        tui_apply_highlight();
    } else {
        tui_apply_colors(&elem->e);
    }
    tui_move_cursor(row, col);
    tui_putchar('<');
    const int pad = ((width - 2) - elem->text_len) / 2;
    tui_put_pad(pad);
    int text_pos = 0;
    for (; text_pos < elem->text_len; ++text_pos) {
        if ((char)(tolower((unsigned char)(elem->text[text_pos]))) == elem->keybind) {
            if (tui_element_is_highlighted(&elem->e)) {
                const char str[] = "\033[38;5;14m";
                tui_put(str, sizeof(str) - 1);
                tui_putchar(elem->text[text_pos]);
                tui_apply_highlight();
            } else {
                const char str[] = "\033[38;5;208m";
                tui_put(str, sizeof(str) - 1);
                tui_putchar(elem->text[text_pos]);
                tui_apply_colors(&elem->e);
            }
            text_pos++;
            break;
        }
        tui_putchar(elem->text[text_pos]);
    }
    for (; text_pos < elem->text_len; ++text_pos) {
        tui_putchar(elem->text[text_pos]);
    }
    tui_put_pad(pad);
    tui_putchar('>');
    tui_reset_colors();
}

void tui_render_box(const struct tui_box_element * elem) {
    const int row = elem->e.origin.row;
    const int col = elem->e.origin.col;
    const int height = elem->e.size.height;
    const int width = elem->e.size.width;

    tui_apply_colors(&elem->e);
    tui_move_cursor(row, col);
    tui_putchar('+');
    tui_put_nchars('-', width);
    tui_putchar('+');
    if (elem->title != NULL && elem->title_len < width - 4) {
        tui_move_cursor(row, col + (width - elem->title_len) / 2);
        tui_putchar(' ');
        tui_put(elem->title, elem->title_len);
        tui_putchar(' ');
    }

    for (int r = 1; r <= height; ++r) {
        tui_move_cursor(row + r, col);
        tui_putchar('|');
        tui_put_pad(width);
        tui_putchar('|');
    }

    tui_move_cursor(row + height + 1, col);
    tui_putchar('+');
    tui_put_nchars('-', width);
    tui_putchar('+');
    
    tui_reset_colors();
    
    renderer.parent = &elem->e;
    
    struct tui_element * child;
    list_for_each_entry(child, &elem->children, list) {
        tui_render_element(child);
    }
}

int tui_render_loop(struct tui_menu_element * main_menu, const tui_renderer_key_callback_fn key_callback) {
    if (enable_raw_mode() != 0) {
        fprintf(stderr, "Failed to enable raw mode!\n");
        return -1;
    }

    memset(&renderer, 0x00, sizeof(struct tui_renderer));
    renderer.menu = main_menu;
    renderer.redraw = true;
    renderer.key_callback = key_callback;
    INIT_LIST_HEAD(&renderer.prev_menus);

    term_size_t window_size;
    get_term_size(&window_size);
    main_menu->e.on_resize(&main_menu->e, window_size.rows, window_size.cols);

    const int status = setjmp(err_jmp);
    if (status != 0) {
        disable_raw_mode();
        tui_clear_screen();
        free(renderer.frame_buffer);
        renderer.frame_buffer = NULL;
        char err_msg_buf[512];
        tui_runtime_error_to_str(status, err_msg_buf, sizeof(err_msg_buf));
        printf("Runtime Error: %s\n", err_msg_buf);
        return -1;
    }

    tui_init_framebuffer(&window_size);

    while (!renderer.exit) {
        if (resized || renderer.resize) {
            get_term_size(&window_size);
            tui_resize_framebuffer(&window_size);
            renderer.menu->e.on_resize(&renderer.menu->e, window_size.rows, window_size.cols);
            resized = 0;
            renderer.redraw = true;
            renderer.resize = false;
        }

        if (renderer.redraw) {
            tui_clear_framebuffer();
            renderer.parent = &renderer.menu->e;
            struct tui_element * elem;
            list_for_each_entry(elem, &renderer.menu->children, list) {
                tui_render_element(elem);
            }
            if (renderer.input_mode && renderer.menu->highlighted != NULL) {
                elem = renderer.menu->highlighted;
                const int width = elem->size.width;
                tui_move_cursor(elem->origin.row, elem->origin.col + width);
                tui_show_cursor();
            }
            tui_reset_colors();
            tui_clear_screen();
            tui_render_buffer();
            renderer.redraw = false;
        }

        key_event_t ev;
        read_key(&ev);
        if (renderer.input_mode && renderer.menu->highlighted != NULL) {
            struct tui_setting * setting = tui_element_to_setting(renderer.menu->highlighted);
            if (setting->handle_key_event(setting, &ev) != 0) {
                renderer.input_mode = false;
                tui_hide_cursor();
            }
            renderer.redraw = true;
            continue;
        }
        if (ev.code != KEY_NONE) {
            renderer.key_callback(&ev, &renderer);
        }
    }

    free(renderer.frame_buffer);
    renderer.frame_buffer = NULL;
    disable_raw_mode();
    tui_clear_screen();
    return 0;
}

void tui_renderer_default_key_callback(const key_event_t * ev, struct tui_renderer * r) {
    struct tui_menu_element * menu = r->menu;
    switch (ev->code) {
        case KEY_UP: {
            r->redraw = true;
            tui_menu_element_highlight_prev(menu);
            break;
        }
        case KEY_DOWN: {
            r->redraw = true;
            tui_menu_element_highlight_next(menu);
            break;
        }
        case KEY_LEFT: {
            r->redraw = true;
            r->resize = true;
            tui_option_bar_highlight_prev(menu->option_bar);
            break;
        }
        case KEY_RIGHT: {
            r->redraw = true;
            r->resize = true;
            tui_option_bar_highlight_next(menu->option_bar);
            break;
        }
        case KEY_ENTER: {
            tui_menu_element_run_op_callbacks(menu, OPTION_BAR_OP_NONE);
            break;
        }
        case KEY_ESC: {
            tui_menu_element_run_op_callbacks(menu, OPTION_BAR_OP_EXIT);
            break;
        }
        case KEY_CHAR: {
            tui_menu_element_run_op_keybind(menu, ev->ch);
            break;
        }
        default: {
            break;
        }
    }
}