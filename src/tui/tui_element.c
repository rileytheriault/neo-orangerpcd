//
// Created by Riley J. Theriault (she/her) on 12/25/26.
// Email: rileyjtheriault@gmail.com
//

#include "tui/tui_element.h"

#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "tui/tui_renderer.h"

const char * tui_type_cast_err_expected_type = NULL;
const char * tui_type_cast_err_got_type = NULL;

static void tui_element_init(struct tui_element * elem, const tui_element_type_t type,
                             const uint8_t fg, const uint8_t bg,
                             int (*on_resize)(struct tui_element * elem, int parent_row, int parent_col),
                             void (*free)(struct tui_element * elem)) {
    elem->type = type;
    elem->color.fg = fg;
    elem->color.bg = bg;
    elem->on_resize = on_resize;
    elem->free = free;
}

static void tui_element_set_pos(struct tui_element * elem, const int row, const int col) {
    elem->origin.row = row;
    elem->origin.col = col;
}

static void tui_element_set_rel_pos(struct tui_element * elem, const int parent_row, const int parent_col) {
    tui_element_set_pos(elem, elem->parent->origin.row + parent_row, elem->parent->origin.col + parent_col);
}

static void tui_element_set_size(struct tui_element * elem, const int height, const int width) {
    elem->size.height = height;
    elem->size.width = width;
}

void tui_element_free(struct tui_element * elem) {
    free(elem);
}

const char * tui_element_get_text(const struct tui_element * elem) {
    if (tui_element_is_subclass_of(elem, ELEMENT_TYPE_SETTING)) {
        const struct tui_setting * setting = tui_element_to_setting_const(elem);
        return setting->name;
    }
    switch (elem->type) {
        case ELEMENT_TYPE_TEXT: {
            const struct tui_text_element * text_elem = tui_element_to_text_element_const(elem);
            return text_elem->text;
        }
        case ELEMENT_TYPE_NAV: {
            const struct tui_nav_element * nav_elem = tui_element_to_nav_element_const(elem);
            return nav_elem->name;
        }
        case ELEMENT_TYPE_BOX: {
            const struct tui_box_element * box_elem = tui_element_to_box_element_const(elem);
            return box_elem->title;
        }
        case ELEMENT_TYPE_OPTION_BAR_OPTION: {
            const struct tui_option_bar_option * opt_elem = tui_element_to_option_bar_option_const(elem);
            return opt_elem->text;
        }
        default: {
            return "";
        }
    }
}

struct tui_pad_element * tui_pad_element_new(const float height_percent) {
    struct tui_pad_element * elem = calloc(1, sizeof(struct tui_pad_element));
    if (elem == NULL) {
        return NULL;
    }
    tui_element_init(&elem->e, ELEMENT_TYPE_PADDING, 0, 0, tui_pad_element_resize, tui_element_free);
    elem->height_percent = height_percent;
    return elem;
}

int tui_pad_element_resize(struct tui_element * elem, const int parent_row, const int parent_col) {
    tui_element_set_rel_pos(elem, parent_row, parent_col);
    const struct tui_pad_element * pad_elem = tui_element_to_pad_element_const(elem);
    const int height = (int)((float)(elem->parent->size.height) * pad_elem->height_percent);
    tui_element_set_size(elem, height, elem->parent->size.width);
    return height;
}

struct tui_text_element * tui_text_element_new(const char * text, const uint8_t fg, const uint8_t bg) {
    const size_t text_len = strlen(text);
    uint8_t * mem = calloc(1, sizeof(struct tui_text_element) + text_len + 1);
    if (mem == NULL) {
        return NULL;
    }
    struct tui_text_element * elem = (struct tui_text_element *)(mem);
    tui_element_init(&elem->e, ELEMENT_TYPE_TEXT, fg, bg, tui_text_element_resize, tui_element_free);
    char * elem_text = (char *)(mem + sizeof(struct tui_text_element));
    memcpy(elem_text, text, text_len);
    elem_text[text_len] = '\0';
    elem->text = elem_text;
    elem->text_len = (int)(text_len);
    return elem;
}

int tui_text_element_resize(struct tui_element * elem, const int parent_row, const int parent_col) {
    tui_element_set_rel_pos(elem, parent_row + 1, parent_col + 1);

    const struct tui_text_element * text_elem = tui_element_to_text_element_const(elem);
    if (text_elem->text_len <= 0) {
        tui_element_set_visibility(elem, false);
        return 0;
    }

    const int width = elem->parent->size.width - 2;
    if (width <= 0) {
        tui_element_set_visibility(elem, false);
        return 0;
    }
    int height = 2;
    const char * text_pos = text_elem->text;
    for (int rem = text_elem->text_len; rem > width; ++height) {
        const char * cutoff = text_pos + width;
        int skip = 0;
        for (const char * p = cutoff; p >= text_pos; --p) {
            if (*p == ' ') {
                skip = 1;
                cutoff = p;
                break;
            }
        }
        const int line_len = cutoff - text_pos;
        text_pos += line_len + skip;
        rem -= line_len + skip;
    }
    tui_element_set_size(elem, height, width);
    return height;
}

static void tui_nav_element_default_callback(const struct tui_nav_element * elem);

struct tui_nav_element * tui_nav_element_new(const char * name, struct tui_menu_element * ref,
                                             const uint8_t fg, const uint8_t bg) {
    const size_t name_len = strlen(name);
    uint8_t * mem = calloc(1, sizeof(struct tui_nav_element) + name_len + 1);
    if (mem == NULL) {
        return NULL;
    }
    struct tui_nav_element * elem = (struct tui_nav_element *)(mem);
    tui_element_init(&elem->e, ELEMENT_TYPE_NAV, fg, bg, tui_nav_element_resize, tui_element_free);
    char * elem_name = (char *)(mem + sizeof(struct tui_nav_element));
    memcpy(elem_name, name, name_len);
    elem_name[name_len] = '\0';
    elem->name = elem_name;
    elem->name_len = (int)(name_len);
    elem->ref = ref;
    elem->callback = tui_nav_element_default_callback;
    return elem;
}

int tui_nav_element_resize(struct tui_element * elem, const int parent_row, const int parent_col) {
    const int pad = elem->parent->size.width / 6;
    tui_element_set_rel_pos(elem, parent_row, parent_col + pad);
    tui_element_set_size(elem, 1, elem->parent->size.width - pad * 2);
    return 1;
}

static void tui_nav_element_default_callback(const struct tui_nav_element * elem) {
    struct tui_renderer * renderer = tui_renderer_get();
    list_add_tail(&renderer->menu->e.list, &renderer->prev_menus);
    renderer->menu = elem->ref;
    renderer->redraw = true;
    renderer->resize = true;
}

static void tui_setting_init(struct tui_setting * s, char * name, const size_t name_len, int (*begin_edit)(struct tui_setting * s),
                             void (*revert_edit)(struct tui_setting * s), void (*save_edit)(struct tui_setting * s),
                             int (*handle_key_event)(struct tui_setting * s, const key_event_t * ev)) {
    s->name = name;
    s->name_len = (int)(name_len);
    s->begin_edit = begin_edit;
    s->revert_edit = revert_edit;
    s->save_edit = save_edit;
    s->handle_key_event = handle_key_event;
}

int tui_setting_resize(struct tui_element * elem, const int parent_row, const int parent_col) {
    const int pad = elem->parent->size.width / 6;
    tui_element_set_rel_pos(elem, parent_row, parent_col + pad);
    tui_element_set_size(elem, 1, elem->parent->size.width - pad * 2);
    return 1;
}

static int tui_string_setting_begin_edit(struct tui_setting * s);
static void tui_string_setting_revert_edit(struct tui_setting * s);
static void tui_string_setting_save_edit(struct tui_setting * s);
static int tui_string_setting_handle_key_event(struct tui_setting * s, const key_event_t * ev);

struct tui_string_setting * tui_string_setting_new(const char * name, const char * val,
                                                   const uint8_t fg, const uint8_t bg) {
    const size_t name_len = strlen(name);
    uint8_t * mem = calloc(1, sizeof(struct tui_string_setting) + name_len + 1);
    if (mem == NULL) {
        return NULL;
    }
    struct tui_string_setting * setting = (struct tui_string_setting *)(mem);
    char * set_name = (char *)(mem + sizeof(struct tui_string_setting));
    memcpy(set_name, name, name_len);
    set_name[name_len] = '\0';
    const size_t val_len = strlen(val);
    const size_t val_buf_size = val_len * 2 + 1;
    char * set_val = malloc(val_buf_size);
    if (set_val == NULL) {
        free(mem);
        return NULL;
    }
    memcpy(set_val, val, val_len);
    set_val[val_len] = '\0';
    tui_element_init(&setting->s.e, ELEMENT_TYPE_STRING_SETTING, fg, bg, tui_setting_resize, tui_string_setting_free);
    tui_setting_init(&setting->s, set_name, name_len, tui_string_setting_begin_edit, tui_string_setting_revert_edit,
        tui_string_setting_save_edit, tui_string_setting_handle_key_event);
    setting->val = set_val;
    setting->val_len = (int)(val_len);
    setting->val_cap = (int)(val_buf_size);
    return setting;
}

void tui_string_setting_free(struct tui_element * elem) {
    const struct tui_string_setting * setting = tui_element_to_string_setting_const(elem);
    free(setting->save_ptr);
    free(setting->val);
    free(elem);
}


static int tui_string_setting_begin_edit(struct tui_setting * s) {
    struct tui_string_setting * setting = tui_setting_to_string_setting(s);
    setting->save_ptr = strdup(setting->val);
    if (setting->save_ptr == NULL) {
        return -1;
    }
    setting->save_len = setting->val_len;
    return 0;
}

static void tui_string_setting_revert_edit(struct tui_setting * s) {
    struct tui_string_setting * setting = tui_setting_to_string_setting(s);
    memcpy(setting->val, setting->save_ptr, setting->save_len);
    setting->val[setting->save_len] = '\0';
    setting->val_len = setting->save_len;
    free(setting->save_ptr);
    setting->save_ptr = NULL;
    setting->save_len = 0;
}

static void tui_string_setting_save_edit(struct tui_setting * s) {
    struct tui_string_setting * setting = tui_setting_to_string_setting(s);
    free(setting->save_ptr);
    setting->save_ptr = NULL;
    s->save_callback(s->callback_ptr, setting->val);
}

static int tui_string_setting_handle_key_event(struct tui_setting * s, const key_event_t * ev) {
    struct tui_string_setting * setting = tui_setting_to_string_setting(s);
    switch (ev->code) {
        case KEY_ENTER: {
            s->save_edit(s);
            return 1;
        }
        case KEY_ESC: {
            s->revert_edit(s);
            return 1;
        }
        case KEY_BACKSPACE: {
            if (setting->val_len <= 0) {
                break;
            }
            setting->val[--setting->val_len] = '\0';
            break;
        }
        case KEY_CHAR: {
            if (setting->val_len + 1 >= setting->val_cap) {
                const int new_cap = setting->val_cap * 2 + 1;
                char * new_buf = realloc(setting->val, new_cap);
                if (new_buf == NULL) {
                    s->revert_edit(s);
                    return -1;
                }
                setting->val = new_buf;
                setting->val_cap = new_cap;
            }
            setting->val[setting->val_len++] = ev->ch;
            setting->val[setting->val_len] = '\0';
            break;
        }
        default: {
            break;
        }
    }
    return 0;
}

static int tui_int_setting_begin_edit(struct tui_setting * s);
static void tui_int_setting_revert_edit(struct tui_setting * s);
static void tui_int_setting_save_edit(struct tui_setting * s);
static int tui_int_setting_handle_key_event(struct tui_setting * s, const key_event_t * ev);

struct tui_int_setting * tui_int_setting_new(const char * name, const int64_t val, const int64_t min,
                                             const int64_t max, const uint8_t fg, const uint8_t bg) {
    const size_t name_len = strlen(name);
    const size_t val_chars_len = 20 + 1;
    uint8_t * mem = calloc(1, sizeof(struct tui_int_setting) + name_len + 1 + val_chars_len);
    if (mem == NULL) {
        return NULL;
    }
    struct tui_int_setting * setting = (struct tui_int_setting *)(mem);
    char * set_name = (char *)(mem + sizeof(struct tui_int_setting));
    char * val_chars = (char *)(mem + sizeof(struct tui_int_setting) + name_len + 1);
    memcpy(set_name, name, name_len);
    set_name[name_len] = '\0';
    tui_element_init(&setting->s.e, ELEMENT_TYPE_INT_SETTING, fg, bg, tui_setting_resize, tui_element_free);
    tui_setting_init(&setting->s, set_name, name_len, tui_int_setting_begin_edit, tui_int_setting_revert_edit,
        tui_int_setting_save_edit, tui_int_setting_handle_key_event);
    setting->val = val;
    setting->min = min;
    setting->max = max;
    setting->val_chars = val_chars;
    const int snprintf_ret = snprintf(val_chars, val_chars_len, "%" PRId64, val);
    if (snprintf_ret <= 0 || snprintf_ret >= val_chars_len) {
        free(mem);
        return NULL;
    }
    setting->val_chars_len = snprintf_ret;
    return setting;
}

static int tui_int_setting_begin_edit(struct tui_setting * s) {
    struct tui_int_setting * setting = tui_setting_to_int_setting(s);
    setting->save_val = setting->val;
    return 0;
}

static void tui_int_setting_revert_edit(struct tui_setting * s) {
    struct tui_int_setting * setting = tui_setting_to_int_setting(s);
    setting->val = setting->save_val;
    const int snprintf_ret = snprintf(setting->val_chars, 20 + 1, "%" PRId64, setting->val);
    if (snprintf_ret <= 0 || snprintf_ret > 20) {
        return;
    }
    setting->val_chars_len = snprintf_ret;
}

static void tui_int_setting_save_edit(struct tui_setting * s) {
    const struct tui_int_setting * setting = tui_setting_to_int_setting(s);
    s->save_callback(s->callback_ptr, &setting->val);
}

static int tui_int_setting_handle_key_event(struct tui_setting * s, const key_event_t * ev) {
    struct tui_int_setting * setting = tui_setting_to_int_setting(s);
    switch (ev->code) {
        case KEY_ENTER: {
            s->save_edit(s);
            return 1;
        }
        case KEY_ESC: {
            s->revert_edit(s);
            return 1;
        }
        case KEY_BACKSPACE: {
            if (setting->val_chars_len <= 0) {
                break;
            }
            setting->val_chars[--setting->val_chars_len] = '\0';
            const long long ll = strtoll(setting->val_chars, NULL, 10);
            if (ll < setting->min) {
                setting->val = setting->min;
                const int snprintf_ret = snprintf(setting->val_chars, 20 + 1, "%" PRId64, setting->min);
                if (snprintf_ret <= 0 || snprintf_ret > 20) {
                    s->revert_edit(s);
                    return -1;
                }
                setting->val_chars_len = snprintf_ret;
            } else if (ll > setting->max) {
                setting->val = setting->max;
                const int snprintf_ret = snprintf(setting->val_chars, 20 + 1, "%" PRId64, setting->max);
                if (snprintf_ret <= 0 || snprintf_ret > 20) {
                    s->revert_edit(s);
                    return -1;
                }
                setting->val_chars_len = snprintf_ret;
            } else {
                setting->val = ll;
            }
            break;
        }
        case KEY_CHAR: {
            if (setting->val_chars_len >= 20) {
                break;
            }
            if (!(ev->ch >= '0' && ev->ch <= '9') &&
                (setting->min >= 0 || (ev->ch != '-' || setting->val_chars_len != 0))) {
                break;
            }
            setting->val_chars[setting->val_chars_len++] = ev->ch;
            setting->val_chars[setting->val_chars_len] = '\0';
            errno = 0;
            const long long ll = strtoll(setting->val_chars, NULL, 10);
            if (ll < setting->min || (errno == ERANGE && ll == INT64_MIN)) {
                setting->val = setting->min;
                const int snprintf_ret = snprintf(setting->val_chars, 20 + 1, "%" PRId64, setting->min);
                if (snprintf_ret <= 0 || snprintf_ret > 20) {
                    s->revert_edit(s);
                    return -1;
                }
                setting->val_chars_len = snprintf_ret;
            } else if (ll > setting->max || errno == ERANGE) {
                setting->val = setting->max;
                const int snprintf_ret = snprintf(setting->val_chars, 20 + 1, "%" PRId64, setting->max);
                if (snprintf_ret <= 0 || snprintf_ret > 20) {
                    s->revert_edit(s);
                    return -1;
                }
                setting->val_chars_len = snprintf_ret;
            } else {
                setting->val = ll;
            }
            break;
        }
        case KEY_UP: {
            if (setting->val == setting->max) {
                setting->val = setting->min;
            } else {
                setting->val++;
            }
            const int snprintf_ret = snprintf(setting->val_chars, 20 + 1, "%" PRId64, setting->val);
            if (snprintf_ret <= 0 || snprintf_ret > 20) {
                return -1;
            }
            setting->val_chars_len = snprintf_ret;
            break;
        }
        case KEY_DOWN: {
            if (setting->val == setting->min) {
                setting->val = setting->max;
            } else {
                setting->val--;
            }
            const int snprintf_ret = snprintf(setting->val_chars, 20 + 1, "%" PRId64, setting->val);
            if (snprintf_ret <= 0 || snprintf_ret > 20) {
                return -1;
            }
            setting->val_chars_len = snprintf_ret;
            break;
        }
        default: {
            break;
        }
    }
    return 0;
}

static int tui_toggle_setting_begin_edit(struct tui_setting * s);
static void tui_toggle_setting_revert_edit(struct tui_setting * s);
static void tui_toggle_setting_save_edit(struct tui_setting * s);
static int tui_toggle_setting_handle_key_event(struct tui_setting * s, const key_event_t * ev);

static const char * const toggle_setting_text[] = {
    [false] = "<disabled>",
    [true] = "<enabled>"
};

struct tui_toggle_setting * tui_toggle_setting_new(const char * name, const bool enabled,
                                                   const uint8_t fg, const uint8_t bg) {
    const size_t name_len = strlen(name);
    uint8_t * mem = calloc(1, sizeof(struct tui_toggle_setting) + name_len + 1);
    if (mem == NULL) {
        return NULL;
    }
    struct tui_toggle_setting * setting = (struct tui_toggle_setting *)(mem);
    char * set_name = (char *)(mem + sizeof(struct tui_toggle_setting));
    memcpy(set_name, name, name_len);
    set_name[name_len] = '\0';
    tui_element_init(&setting->s.e, ELEMENT_TYPE_TOGGLE_SETTING, fg, bg, tui_setting_resize, tui_element_free);
    tui_setting_init(&setting->s, set_name, name_len, tui_toggle_setting_begin_edit, tui_toggle_setting_revert_edit,
        tui_toggle_setting_save_edit, tui_toggle_setting_handle_key_event);
    setting->enabled = enabled;
    setting->text = toggle_setting_text[!!setting->enabled];
    return setting;
}

static int tui_toggle_setting_begin_edit(struct tui_setting * s) {
    struct tui_toggle_setting * setting = tui_setting_to_toggle_setting(s);
    setting->save_val = setting->enabled;
    return 0;
}

static void tui_toggle_setting_revert_edit(struct tui_setting * s) {
    struct tui_toggle_setting * setting = tui_setting_to_toggle_setting(s);
    setting->enabled = setting->save_val;
    setting->text = toggle_setting_text[setting->enabled];
}

static void tui_toggle_setting_save_edit(struct tui_setting * s) {
    const struct tui_toggle_setting * setting = tui_setting_to_toggle_setting(s);
    s->save_callback(s->callback_ptr, &setting->enabled);
}

static int tui_toggle_setting_handle_key_event(struct tui_setting * s, const key_event_t * ev) {
    struct tui_toggle_setting * setting = tui_setting_to_toggle_setting(s);
    switch (ev->code) {
        case KEY_ENTER: {
            s->save_edit(s);
            return 1;
        }
        case KEY_ESC: {
            s->revert_edit(s);
            return 1;
        }
        case KEY_UP:
        case KEY_DOWN: {
            setting->enabled = !setting->enabled;
            setting->text = toggle_setting_text[setting->enabled];
            break;
        }
        default: {
            break;
        }
    }
    return 0;
}

struct tui_option_bar_option * tui_option_bar_option_new(const char * text, const char keybind, const tui_op_t op,
                                                         const uint8_t fg, const uint8_t bg) {
    const size_t text_len = strlen(text);
    uint8_t * mem = calloc(1, sizeof(struct tui_option_bar_option) + text_len + 1);
    if (mem == NULL) {
        return NULL;
    }
    struct tui_option_bar_option * option = (struct tui_option_bar_option *)(mem);
    char * opt_text = (char *)(mem + sizeof(struct tui_option_bar_option));
    memcpy(opt_text, text, text_len);
    opt_text[text_len] = '\0';
    tui_element_init(&option->e, ELEMENT_TYPE_OPTION_BAR_OPTION, fg, bg, tui_option_bar_option_resize, tui_element_free);
    option->op = op;
    option->text = opt_text;
    option->text_len = (int)(text_len);
    option->keybind = keybind;
    return option;
}

int tui_option_bar_option_resize(struct tui_element * elem, const int inner_width, const int parent_col) {
    const struct tui_option_bar_option * option = tui_element_to_option_bar_option_const(elem);
    tui_element_set_rel_pos(elem, 0, parent_col + 1);
    tui_element_set_size(elem, 1, inner_width + 3 + (option->text_len & 1));
    return 1;
}

struct tui_option_bar * tui_option_bar_new(const float max_width_percent) {
    struct tui_option_bar * elem = calloc(1, sizeof(struct tui_option_bar));
    if (elem == NULL) {
        return NULL;
    }
    tui_element_init(&elem->e, ELEMENT_TYPE_OPTION_BAR, 0, 0, tui_option_bar_resize, tui_option_bar_free);
    elem->max_width_percent = max_width_percent;
    INIT_LIST_HEAD(&elem->children);
    return elem;
}

void tui_option_bar_free(struct tui_element * elem) {
    if (elem == NULL) {
        return;
    }
    const struct tui_option_bar * opt_bar = tui_element_to_option_bar_const(elem);
    struct tui_element * e;
    struct tui_element * te;
    list_for_each_entry_safe(e, te, &opt_bar->children, list) {
        e->free(e);
    }
    free(elem);
}

int tui_option_bar_resize(struct tui_element * elem, const int parent_row, const int parent_col) {
    struct tui_option_bar * opt_bar = tui_element_to_option_bar(elem);
    const int max_width = (int)((float)(elem->parent->size.width) * opt_bar->max_width_percent);
    opt_bar->max_width = max_width;
    opt_bar->parent_col = parent_col;
    tui_element_set_rel_pos(elem, parent_row, parent_col);
    tui_option_bar_resize_children(opt_bar);
    return 1;
}

void tui_option_bar_resize_children(struct tui_option_bar * elem) {
    int max_inner_width = 0;
    struct tui_option_bar_option * opt;
    list_for_each_entry(opt, &elem->children, e.list) {
        if (opt->text_len > max_inner_width) {
            max_inner_width = opt->text_len;
        }
    }
    int width = 0;
    list_for_each_entry(opt, &elem->children, e.list) {
        if (tui_element_is_hidden(&elem->e)) {
            continue;
        }
        opt->e.on_resize(&opt->e, max_inner_width, 0);
        if (width + opt->e.size.width + 1 > elem->max_width) {
            break;
        }
        width += opt->e.size.width + 1;
    }
    tui_element_set_size(&elem->e, 1, width);
    const int pad = (elem->e.parent->size.width - width) / 2;
    elem->e.origin.col = elem->e.parent->origin.col + elem->parent_col + pad;
    int cur_col = 0;
    list_for_each_entry(opt, &elem->children, e.list) {
        if (tui_element_is_hidden(&opt->e)) {
            tui_element_set_visibility(&opt->e, false);
            continue;
        }
        tui_element_set_visibility(&opt->e, true);
        opt->e.on_resize(&opt->e, max_inner_width, cur_col);
        cur_col += opt->e.size.width + 1;
        if (cur_col > elem->max_width) {
            tui_element_set_visibility(&opt->e, false);
        }
    }
}

void tui_option_bar_highlight_next(struct tui_option_bar * elem) {
    if (elem == NULL || elem->highlighted == NULL) {
        return;
    }
    if (list_empty(&elem->children)) {
        return;
    }
    tui_element_set_highlighted(&elem->highlighted->e, false);
    if (elem->highlighted->e.list.next == &elem->children) {
        elem->highlighted = list_first_entry(&elem->children, struct tui_option_bar_option, e.list);
        if (tui_element_is_hidden(&elem->highlighted->e)) {
            struct tui_option_bar_option * item;
            list_for_each_entry(item, &elem->children, e.list) {
                tui_element_set_hidden(&item->e, false);
            }
            tui_option_bar_resize_children(elem);
        }
    } else {
        elem->highlighted = list_entry(elem->highlighted->e.list.next, struct tui_option_bar_option, e.list);
        if (!tui_element_is_visible(&elem->highlighted->e)) {
            struct tui_option_bar_option * item = elem->highlighted;
            struct list_head * cur = &item->e.list;
            int cur_col = 0;
            for (; cur != &elem->children; cur = cur->prev, item = list_entry(cur, struct tui_option_bar_option, e.list)) {
                cur_col += item->e.size.width + 1;
                if (cur_col > elem->max_width) {
                    tui_element_set_hidden(&item->e, true);
                    break;
                }
                tui_element_set_hidden(&item->e, false);
            }
            for (; cur != &elem->children; cur = cur->prev, item = list_entry(cur, struct tui_option_bar_option, e.list)) {
                tui_element_set_hidden(&item->e, true);
            }
            tui_option_bar_resize_children(elem);
        }
    }
    tui_element_set_highlighted(&elem->highlighted->e, true);
}

void tui_option_bar_highlight_prev(struct tui_option_bar * elem) {
    if (elem == NULL || elem->highlighted == NULL) {
        return;
    }
    if (list_empty(&elem->children)) {
        return;
    }
    tui_element_set_highlighted(&elem->highlighted->e, false);
    if (elem->highlighted->e.list.prev == &elem->children) {
        elem->highlighted = list_last_entry(&elem->children, struct tui_option_bar_option, e.list);
        if (!tui_element_is_visible(&elem->highlighted->e)) {
            struct tui_option_bar_option * item = elem->highlighted;
            struct list_head * cur = &item->e.list;
            int cur_col = 0;
            for (; cur != &elem->children; cur = cur->prev, item = list_entry(cur, struct tui_option_bar_option, e.list)) {
                cur_col += item->e.size.width + 1;
                if (cur_col > elem->max_width) {
                    tui_element_set_hidden(&item->e, true);
                    break;
                }
                tui_element_set_hidden(&item->e, false);
            }
            for (; cur != &elem->children; cur = cur->prev, item = list_entry(cur, struct tui_option_bar_option, e.list)) {
                tui_element_set_hidden(&item->e, true);
            }
            tui_option_bar_resize_children(elem);
        }
    } else {
        elem->highlighted = list_entry(elem->highlighted->e.list.prev, struct tui_option_bar_option, e.list);
        if (tui_element_is_hidden(&elem->highlighted->e)) {
            tui_element_set_hidden(&elem->highlighted->e, false);
            tui_option_bar_resize_children(elem);
        }
    }
    tui_element_set_highlighted(&elem->highlighted->e, true);
}

struct tui_box_element * tui_box_element_new(const char /* nullable */ * title, const float width_percent,
                                             const float height_percent, const uint8_t fg, const uint8_t bg) {
    const size_t title_len = title != NULL ? strlen(title) : 0;
    uint8_t * mem = calloc(1, sizeof(struct tui_box_element) + title_len + 1);
    if (mem == NULL) {
        return NULL;
    }
    struct tui_box_element * elem = (struct tui_box_element *)(mem);
    char * elem_title;
    if (title_len > 0) {
        elem_title = (char *)(mem + sizeof(struct tui_box_element));
        memcpy(elem_title, title, title_len);
        elem_title[title_len] = '\0';
    } else {
        elem_title = NULL;
    }
    tui_element_init(&elem->e, ELEMENT_TYPE_BOX, fg, bg, tui_box_element_resize, tui_box_element_free);
    elem->title = elem_title;
    elem->title_len = (int)(title_len);
    elem->width_percent = width_percent;
    elem->height_percent = height_percent;
    INIT_LIST_HEAD(&elem->children);
    return elem;
}

int tui_box_element_resize(struct tui_element * elem, const int parent_row, const int parent_col) {
    const struct tui_box_element * box_elem = tui_element_to_box_element_const(elem);

    const int height = (int)((float)(elem->parent->size.height) * box_elem->height_percent) - 2;
    const int width = (int)((float)(elem->parent->size.width) * box_elem->width_percent) - 2;
    tui_element_set_size(elem, height, width);
    tui_element_set_visibility(elem, width >= 0);

    const int pad = ((elem->parent->size.width - width) / 2) - 1;
    tui_element_set_rel_pos(elem, parent_row, parent_col + pad);

    tui_box_element_resize_children(box_elem);
    return height + 2;
}

void tui_box_element_resize_children(const struct tui_box_element * elem) {
    int cur_row = 1;
    struct tui_element * child;
    list_for_each_entry(child, &elem->children, list) {
        if (tui_element_is_hidden(child)) {
            tui_element_set_visibility(child, false);
            continue;
        }
        tui_element_set_visibility(child, true);
        const int child_height = child->on_resize(child, cur_row, 1);
        cur_row += child_height;
        if (cur_row > elem->e.size.height + 1) {
            tui_element_set_visibility(child, false);
        }
    }
}

void tui_box_element_free(struct tui_element * elem) {
    if (elem == NULL) {
        return;
    }
    const struct tui_box_element * box_elem = tui_element_to_box_element_const(elem);
    struct tui_element * e;
    struct tui_element * te;
    list_for_each_entry_safe(e, te, &box_elem->children, list) {
        e->free(e);
    }
    free(elem);
}

static void tui_menu_element_default_callback(struct tui_element * highlighted, void * callback_ptr, tui_op_t op);

struct tui_menu_element * tui_menu_element_new(const uint8_t fg, const uint8_t bg) {
    struct tui_menu_element * elem = calloc(1, sizeof(struct tui_menu_element));
    if (elem == NULL) {
        return NULL;
    }
    tui_element_init(&elem->e, ELEMENT_TYPE_MENU, fg, bg, tui_menu_element_resize, tui_menu_element_free);
    INIT_LIST_HEAD(&elem->children);
    INIT_LIST_HEAD(&elem->op_callbacks);
    tui_opmask_t opmask = 0;
    tui_opmask_add_op(&opmask, OPTION_BAR_OP_SELECT);
    tui_opmask_add_op(&opmask, OPTION_BAR_OP_EXIT);
    if (tui_menu_element_add_op_callback(elem, opmask, tui_menu_element_default_callback, elem) != 0) {
        free(elem);
        return NULL;
    }
    return elem;
}

void tui_menu_element_free(struct tui_element * elem) {
    if (elem == NULL) {
        return;
    }
    const struct tui_menu_element * menu = tui_element_to_menu_element_const(elem);
    struct tui_element * e;
    struct tui_element * te;
    list_for_each_entry_safe(e, te, &menu->children, list) {
        e->free(e);
    }
    struct tui_menu_op_callback * cb;
    struct tui_menu_op_callback * tcb;
    list_for_each_entry_safe(cb, tcb, &menu->op_callbacks, list) {
        free(cb);
    }
    free(elem);
}

int tui_menu_element_resize(struct tui_element * elem, const int height, const int width) {
    tui_element_set_pos(elem, 1, 1);
    tui_element_set_size(elem, height, width);
    const struct tui_menu_element * menu_elem = tui_element_to_menu_element_const(elem);
    int cur_row = 0;
    struct tui_element * child;
    list_for_each_entry(child, &menu_elem->children, list) {
        tui_element_set_visibility(elem, true);
        const int child_height = child->on_resize(child, cur_row, 0);
        cur_row += child_height;
        if (cur_row > height) {
            tui_element_set_visibility(child, false);
        }
    }
    return height;
}

int tui_menu_element_add_op_callback(struct tui_menu_element * menu, const tui_opmask_t opmask,
                                     void (*callback)(struct tui_element * highlighted,
                                                      void /* nullable */ * callback_ptr,
                                                      tui_op_t op),
                                     void /* nullable */ * callback_ptr) {
    struct tui_menu_op_callback * cb = calloc(1, sizeof(struct tui_menu_op_callback));
    if (cb == NULL) {
        return -1;
    }
    cb->opmask = opmask;
    cb->callback = callback;
    cb->callback_ptr = callback_ptr;
    list_add_tail(&cb->list, &menu->op_callbacks);
    return 0;
}

void tui_menu_element_run_op_callbacks(const struct tui_menu_element * menu, tui_op_t op) {
    if (op == OPTION_BAR_OP_NONE) {
        if (menu->option_bar == NULL || menu->option_bar->highlighted == NULL) {
            return;
        }
        op = menu->option_bar->highlighted->op;
    }
    struct tui_menu_op_callback * cb;
    list_for_each_entry(cb, &menu->op_callbacks, list) {
        if (!tui_opmask_has_op(cb->opmask, op)) {
            continue;
        }
        cb->callback(menu->highlighted, cb->callback_ptr, op);
    }
}

void tui_menu_element_run_op_keybind(const struct tui_menu_element * menu, char keybind) {
    if (menu->highlighted == NULL || menu->option_bar == NULL || menu->option_bar->highlighted == NULL) {
        return;
    }
    keybind = (char)(tolower((unsigned char)(keybind)));
    struct tui_option_bar_option * op;
    list_for_each_entry(op, &menu->option_bar->children, e.list) {
        if (op->keybind == keybind) {
            tui_menu_element_run_op_callbacks(menu, op->op);
            break;
        }
    }
}

void tui_menu_element_highlight_first(struct tui_menu_element * menu) {
    if (!list_empty(&menu->setting_box->children)) {
        menu->highlighted = list_first_entry(&menu->setting_box->children, struct tui_element, list);
        tui_element_set_highlighted(menu->highlighted, true);
    }
    if (!list_empty(&menu->option_bar->children)) {
        menu->option_bar->highlighted = list_first_entry(&menu->option_bar->children, struct tui_option_bar_option, e.list);
        tui_element_set_highlighted(&menu->option_bar->highlighted->e, true);
    }
}

void tui_menu_element_highlight_next(struct tui_menu_element * menu) {
    if (menu->highlighted == NULL || menu->setting_box == NULL) {
        return;
    }
    if (list_empty(&menu->setting_box->children)) {
        return;
    }
    tui_element_set_highlighted(menu->highlighted, false);
    if (menu->highlighted->list.next == &menu->setting_box->children) {
        menu->highlighted = list_first_entry(&menu->setting_box->children, struct tui_element, list);
        if (tui_element_is_hidden(menu->highlighted)) {
            struct tui_element * item;
            list_for_each_entry(item, &menu->setting_box->children, list) {
                tui_element_set_hidden(item, false);
            }
            tui_box_element_resize_children(menu->setting_box);
        }
    } else {
        menu->highlighted = list_entry(menu->highlighted->list.next, struct tui_element, list);
        if (!tui_element_is_visible(menu->highlighted)) {
            struct tui_element * item = menu->highlighted;
            struct list_head * cur = &menu->highlighted->list;
            int cur_row = 1;
            for (; cur != &menu->setting_box->children; cur = cur->prev, item = list_entry(cur, struct tui_element, list)) {
                const int child_height = item->on_resize(item, cur_row, 1);
                cur_row += child_height;
                if (cur_row > item->parent->size.height + 1) {
                    tui_element_set_hidden(item, true);
                    break;
                }
                tui_element_set_hidden(item, false);
            }
            for (; cur != &menu->setting_box->children; cur = cur->prev, item = list_entry(cur, struct tui_element, list)) {
                tui_element_set_hidden(item, true);
            }
            tui_box_element_resize_children(menu->setting_box);
        }
    }
    tui_element_set_highlighted(menu->highlighted, true);
}

void tui_menu_element_highlight_prev(struct tui_menu_element * menu) {
    if (menu->highlighted == NULL || menu->setting_box == NULL) {
        return;
    }
    if (list_empty(&menu->setting_box->children)) {
        return;
    }
    tui_element_set_highlighted(menu->highlighted, false);
    if (menu->highlighted->list.prev == &menu->setting_box->children) {
        menu->highlighted = list_last_entry(&menu->setting_box->children, struct tui_element, list);
        if (!tui_element_is_visible(menu->highlighted)) {
            struct tui_element * item = menu->highlighted;
            struct list_head * cur = &menu->highlighted->list;
            int cur_row = 1;
            for (; cur != &menu->setting_box->children; cur = cur->prev, item = list_entry(cur, struct tui_element, list)) {
                const int child_height = item->on_resize(item, cur_row, 1);
                cur_row += child_height;
                if (cur_row > item->parent->size.height + 1) {
                    tui_element_set_hidden(item, true);
                    break;
                }
                tui_element_set_hidden(item, false);
            }
            for (; cur != &menu->setting_box->children; cur = cur->prev, item = list_entry(cur, struct tui_element, list)) {
                tui_element_set_hidden(item, true);
            }
            tui_box_element_resize_children(menu->setting_box);
        }
    } else {
        menu->highlighted = list_entry(menu->highlighted->list.prev, struct tui_element, list);
        if (tui_element_is_hidden(menu->highlighted)) {
            tui_element_set_hidden(menu->highlighted, false);
            tui_box_element_resize_children(menu->setting_box);
        }
    }
    tui_element_set_highlighted(menu->highlighted, true);
}

static void tui_menu_element_default_callback(struct tui_element /* nullable */ * highlighted,
                                              void /* null */ * callback_ptr,
                                              const tui_op_t op) {
    struct tui_renderer * renderer = tui_renderer_get();
    switch (op) {
        case OPTION_BAR_OP_SELECT: {
            if (highlighted == NULL) {
                break;
            }
            if (tui_element_is_subclass_of(highlighted, ELEMENT_TYPE_SETTING)) {
                renderer->redraw = true;
                struct tui_setting * setting = tui_element_to_setting(highlighted);
                if (setting->begin_edit(setting) != 0) {
                    break;
                }
                renderer->input_mode = true;
                break;
            }
            if (highlighted->type == ELEMENT_TYPE_NAV) {
                const struct tui_nav_element * elem = tui_element_to_nav_element_const(highlighted);
                elem->callback(elem);
                break;
            }
            break;
        }
        case OPTION_BAR_OP_EXIT: {
            if (list_empty(&renderer->prev_menus)) {
                renderer->exit = true;
                break;
            }
            renderer->menu = list_last_entry(&renderer->prev_menus, struct tui_menu_element, e.list);
            list_del(&renderer->menu->e.list);
            renderer->redraw = true;
            renderer->resize = true;
            break;
        }
        default: {
            break;
        }
    }
}

static int tui_menu_element_default_setting_sort_cmp(struct list_head * left, struct list_head * right);

void tui_menu_element_sort_setting_box(const struct tui_menu_element * menu, list_cmp_fn /* nullable */ cmp) {
    if (cmp == NULL) {
        cmp = tui_menu_element_default_setting_sort_cmp;
    }
    list_merge_sort(&menu->setting_box->children, cmp);
}

static int tui_menu_element_default_setting_sort_cmp(struct list_head * left, struct list_head * right) {
    const struct tui_element * l_elem = list_entry(left, const struct tui_element, list);
    const struct tui_element * r_elem = list_entry(right, const struct tui_element, list);
    const char * l_text = tui_element_get_text(l_elem);
    for (const char * r_text = tui_element_get_text(r_elem); *l_text != '\0' && *r_text != '\0'; ++l_text, ++r_text) {
        const char l_lower = tolower((unsigned char)(*l_text));
        const char r_lower = tolower((unsigned char)(*r_text));
        if (l_lower < r_lower) {
            return 0;
        }
        if (l_lower > r_lower) {
            return 1;
        }
    }
    if (*l_text == '\0') {
        return 0;
    }
    return 1;
}
