//
// Created by Riley J. Theriault (she/her) on 12/25/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_TUI_RENDERER_H
#define ORANGERPCD_TUI_RENDERER_H

#include <stdbool.h>

#include "tui.h"
#include "tui_element.h"

struct tui_renderer;
typedef void (*tui_renderer_key_callback_fn)(const key_event_t * ev, struct tui_renderer * renderer);
struct tui_renderer {
    struct tui_menu_element * menu;
    const struct tui_element * parent;
    struct list_head prev_menus;
    char * frame_buffer;
    char * buffer_pos;
    char * buffer_end;
    tui_renderer_key_callback_fn key_callback;
    bool exit;
    bool redraw;
    bool resize;
    bool input_mode;
};

struct tui_renderer * tui_renderer_get();

void tui_render_text_element(const struct tui_text_element * elem);
void tui_render_string_setting(const struct tui_string_setting * elem);
void tui_render_int_setting(const struct tui_int_setting * elem);
void tui_render_toggle_setting(const struct tui_toggle_setting * elem);
void tui_render_nav_element(const struct tui_nav_element * elem);
void tui_render_option_bar(const struct tui_option_bar * elem);
void tui_render_option_bar_option(const struct tui_option_bar_option * elem);
void tui_render_box(const struct tui_box_element * elem);

int tui_render_loop(struct tui_menu_element * main_menu, tui_renderer_key_callback_fn key_callback);
void tui_renderer_default_key_callback(const key_event_t * ev, struct tui_renderer * r);

#endif //ORANGERPCD_TUI_RENDERER_H
