//
// Created by Riley J. Theriault (she/her) on 12/25/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_TUI_ELEMENT_H
#define ORANGERPCD_TUI_ELEMENT_H

#include "tui.h"
#include "utils/utype/list.h"
#include "utils/utype/list_merge_sort.h"

typedef enum {
    ELEMENT_TYPE_MENU = 0,
    ELEMENT_TYPE_PADDING = 1,
    ELEMENT_TYPE_TEXT = 2,
    ELEMENT_TYPE_NAV = 3,
    ELEMENT_TYPE_BOX = 4,
    ELEMENT_TYPE_OPTION_BAR = 5,
    ELEMENT_TYPE_OPTION_BAR_OPTION = 6,
    ELEMENT_TYPE_SETTING = 0x80,
    ELEMENT_TYPE_STRING_SETTING = ELEMENT_TYPE_SETTING + 1,
    ELEMENT_TYPE_INT_SETTING = ELEMENT_TYPE_SETTING + 2,
    ELEMENT_TYPE_TOGGLE_SETTING = ELEMENT_TYPE_SETTING + 3
} tui_element_type_t;

enum {
    ELEMENT_FLAG_VISIBLE = 1u << 0,
    ELEMENT_FLAG_HIDDEN = 1u << 1,
    ELEMENT_FLAG_HIGHLIGHTED = 1u << 2
};
typedef uint16_t tui_element_flag_t;

typedef enum {
    OPTION_BAR_OP_NONE = 0,
    OPTION_BAR_OP_SELECT = 1u << 0,
    OPTION_BAR_OP_EXIT = 1u << 1,
    OPTION_BAR_OP_ADD = 1u << 2,
    OPTION_BAR_OP_DELETE = 1u << 3
} tui_op_t;
typedef unsigned int tui_opmask_t;

struct tui_element {
    struct list_head list;
    tui_element_type_t type;
    struct {
        int row;
        int col;
    } origin;
    struct {
        int height;
        int width;
    } size;
    struct {
        uint8_t fg;
        uint8_t bg;
    } color;
    tui_element_flag_t flags;
    struct tui_element /* nullable */ * parent;
    int (*on_resize)(struct tui_element * elem, int parent_row, int parent_col);
    void (*free)(struct tui_element * elem);
};

static void tui_element_set_visibility(struct tui_element * elem, const bool visible) {
    if (visible) {
        elem->flags |= (tui_element_flag_t)(ELEMENT_FLAG_VISIBLE);
    } else {
        elem->flags &= ~(tui_element_flag_t)(ELEMENT_FLAG_VISIBLE);
    }
}

static void tui_element_set_hidden(struct tui_element * elem, const bool hidden) {
    if (hidden) {
        elem->flags |= (tui_element_flag_t)(ELEMENT_FLAG_HIDDEN);
    } else {
        elem->flags &= ~(tui_element_flag_t)(ELEMENT_FLAG_HIDDEN);
    }
}

static void tui_element_set_highlighted(struct tui_element * elem, const bool highlighted) {
    if (highlighted) {
        elem->flags |= (tui_element_flag_t)(ELEMENT_FLAG_HIGHLIGHTED);
    } else {
        elem->flags &= ~(tui_element_flag_t)(ELEMENT_FLAG_HIGHLIGHTED);
    }
}

static bool tui_element_is_visible(const struct tui_element * elem) {
    return (bool)(elem->flags & (tui_element_flag_t)(ELEMENT_FLAG_VISIBLE));
}

static bool tui_element_is_hidden(const struct tui_element * elem) {
    return (bool)(elem->flags & (tui_element_flag_t)(ELEMENT_FLAG_HIDDEN));
}

static bool tui_element_is_highlighted(const struct tui_element * elem) {
    return (bool)(elem->flags & (tui_element_flag_t)(ELEMENT_FLAG_HIGHLIGHTED));
}

static bool tui_element_is_subclass_of(const struct tui_element * elem, const tui_element_type_t type) {
    return (bool)((unsigned int)(elem->type) & (unsigned int)(type));
}

static bool tui_opmask_has_op(const tui_opmask_t mask, const tui_op_t op) {
    return (bool)(mask & (tui_opmask_t)(op));
}

static void tui_opmask_add_op(tui_opmask_t * mask, const tui_op_t op) {
    *mask |= (tui_opmask_t)(op);
}

static void tui_opmask_remove_op(tui_opmask_t * mask, const tui_op_t op) {
    *mask &= ~(tui_opmask_t)(op);
}

static const char * tui_element_type_to_str(const tui_element_type_t type) {
    switch (type) {
        case ELEMENT_TYPE_MENU: return "tui_menu_element";
        case ELEMENT_TYPE_PADDING: return "tui_pad_element";
        case ELEMENT_TYPE_TEXT: return "tui_text_element";
        case ELEMENT_TYPE_NAV: return "tui_nav_element";
        case ELEMENT_TYPE_BOX: return "tui_box_element";
        case ELEMENT_TYPE_OPTION_BAR: return "tui_option_bar";
        case ELEMENT_TYPE_OPTION_BAR_OPTION: return "tui_option_bar_option";
        case ELEMENT_TYPE_SETTING: return "<abstract> tui_setting (children: tui_string_setting, tui_int_setting, tui_toggle_setting)";
        case ELEMENT_TYPE_STRING_SETTING: return "tui_string_setting";
        case ELEMENT_TYPE_INT_SETTING: return "tui_int_setting";
        case ELEMENT_TYPE_TOGGLE_SETTING: return "tui_toggle_setting";
        default: return "<unknown type>";
    }
}

extern const char * tui_type_cast_err_expected_type;
extern const char * tui_type_cast_err_got_type;

static void tui_element_check_type_cast(const struct tui_element * elem, const tui_element_type_t type) {
    if (elem->type != type) {
        tui_type_cast_err_expected_type = tui_element_type_to_str(type);
        tui_type_cast_err_got_type = tui_element_type_to_str(elem->type);
        longjmp(err_jmp, RUNTIME_ERROR_INVALID_TYPE_CAST);
    }
}

static void tui_element_check_abstract_type_cast(const struct tui_element * elem, const tui_element_type_t type) {
    if (!tui_element_is_subclass_of(elem, type)) {
        tui_type_cast_err_expected_type = tui_element_type_to_str(type);
        tui_type_cast_err_got_type = tui_element_type_to_str(elem->type);
        longjmp(err_jmp, RUNTIME_ERROR_INVALID_TYPE_CAST);
    }
}

void tui_element_free(struct tui_element * elem);

const char * tui_element_get_text(const struct tui_element * elem);

struct tui_pad_element {
    struct tui_element e;
    float height_percent;
};

struct tui_pad_element * tui_pad_element_new(float height_percent);
int tui_pad_element_resize(struct tui_element * elem, int parent_row, int parent_col);

static struct tui_pad_element * tui_element_to_pad_element(struct tui_element * elem) {
    tui_element_check_type_cast(elem, ELEMENT_TYPE_PADDING);
    return (struct tui_pad_element *)(elem);
}

static const struct tui_pad_element * tui_element_to_pad_element_const(const struct tui_element * elem) {
    tui_element_check_type_cast(elem, ELEMENT_TYPE_PADDING);
    return (const struct tui_pad_element *)(elem);
}

struct tui_text_element {
    struct tui_element e;
    char * text;
    int text_len;
};

struct tui_text_element * tui_text_element_new(const char * text, uint8_t fg, uint8_t bg);
int tui_text_element_resize(struct tui_element * elem, int parent_row, int parent_col);

static struct tui_text_element * tui_element_to_text_element(struct tui_element * elem) {
    tui_element_check_type_cast(elem, ELEMENT_TYPE_TEXT);
    return (struct tui_text_element *)(elem);
}

static const struct tui_text_element * tui_element_to_text_element_const(const struct tui_element * elem) {
    tui_element_check_type_cast(elem, ELEMENT_TYPE_TEXT);
    return (const struct tui_text_element *)(elem);
}

struct tui_nav_element;
struct tui_menu_element;
typedef void (*tui_nav_element_callback_fn)(const struct tui_nav_element * elem);
struct tui_nav_element {
    struct tui_element e;
    char * name;
    int name_len;
    struct tui_menu_element * ref;
    void /* nullable */ * callback_ptr;
    tui_nav_element_callback_fn callback;
};

struct tui_nav_element * tui_nav_element_new(const char * name, struct tui_menu_element * ref, uint8_t fg, uint8_t bg);
int tui_nav_element_resize(struct tui_element * elem, int parent_row, int parent_col);

static void tui_nav_element_set_callback(struct tui_nav_element * elem,
                                         const tui_nav_element_callback_fn callback,
                                         void /* nullable */ * callback_ptr) {
    elem->callback = callback;
    elem->callback_ptr = callback_ptr;
}

static struct tui_nav_element * tui_element_to_nav_element(struct tui_element * elem) {
    tui_element_check_type_cast(elem, ELEMENT_TYPE_NAV);
    return (struct tui_nav_element *)(elem);
}

static const struct tui_nav_element * tui_element_to_nav_element_const(const struct tui_element * elem) {
    tui_element_check_type_cast(elem, ELEMENT_TYPE_NAV);
    return (const struct tui_nav_element *)(elem);
}

typedef void (*tui_setting_save_fn)(void /* nullable */ * callback_ptr, const void * new_val);
struct tui_setting {
    struct tui_element e;
    char * name;
    int name_len;
    int (*begin_edit)(struct tui_setting * s);
    void (*revert_edit)(struct tui_setting * s);
    void (*save_edit)(struct tui_setting * s);
    int (*handle_key_event)(struct tui_setting * s, const key_event_t * ev);
    void /* nullable */ * callback_ptr;
    tui_setting_save_fn save_callback;
};

int tui_setting_resize(struct tui_element * elem, int parent_row, int parent_col);

static struct tui_setting * tui_element_to_setting(struct tui_element * elem) {
    tui_element_check_abstract_type_cast(elem, ELEMENT_TYPE_SETTING);
    return (struct tui_setting *)(elem);
}

static const struct tui_setting * tui_element_to_setting_const(const struct tui_element * elem) {
    tui_element_check_abstract_type_cast(elem, ELEMENT_TYPE_SETTING);
    return (const struct tui_setting *)(elem);
}

struct tui_string_setting {
    struct tui_setting s;
    char * val;
    int val_len;
    int val_cap;
    char * save_ptr;
    int save_len;
};

struct tui_string_setting * tui_string_setting_new(const char * name, const char * val, uint8_t fg, uint8_t bg);
void tui_string_setting_free(struct tui_element * elem);

static void tui_string_setting_add_save_callback(struct tui_string_setting * setting,
                                                 const tui_setting_save_fn callback,
                                                 void /* nullable */ * callback_ptr) {
    setting->s.save_callback = callback;
    setting->s.callback_ptr = callback_ptr;
}

static struct tui_string_setting * tui_element_to_string_setting(struct tui_element * elem) {
    tui_element_check_type_cast(elem, ELEMENT_TYPE_STRING_SETTING);
    return (struct tui_string_setting *)(elem);
}

static const struct tui_string_setting * tui_element_to_string_setting_const(const struct tui_element * elem) {
    tui_element_check_type_cast(elem, ELEMENT_TYPE_STRING_SETTING);
    return (const struct tui_string_setting *)(elem);
}

static struct tui_string_setting * tui_setting_to_string_setting(struct tui_setting * s) {
    tui_element_check_type_cast(&s->e, ELEMENT_TYPE_STRING_SETTING);
    return (struct tui_string_setting *)(s);
}

static const struct tui_string_setting * tui_setting_to_string_setting_const(const struct tui_setting * s) {
    tui_element_check_type_cast(&s->e, ELEMENT_TYPE_STRING_SETTING);
    return (const struct tui_string_setting *)(s);
}

struct tui_int_setting {
    struct tui_setting s;
    int64_t val;
    int64_t save_val;
    int64_t min;
    int64_t max;
    char * val_chars;
    int val_chars_len;
};

struct tui_int_setting * tui_int_setting_new(const char * name, int64_t val, int64_t min,
                                             int64_t max, uint8_t fg, uint8_t bg);

static void tui_int_setting_add_save_callback(struct tui_int_setting * setting,
                                              const tui_setting_save_fn callback,
                                              void * callback_ptr) {
    setting->s.save_callback = callback;
    setting->s.callback_ptr = callback_ptr;
}

static struct tui_int_setting * tui_element_to_int_setting(struct tui_element * elem) {
    tui_element_check_type_cast(elem, ELEMENT_TYPE_INT_SETTING);
    return (struct tui_int_setting *)(elem);
}

static const struct tui_int_setting * tui_element_to_int_setting_const(const struct tui_element * elem) {
    tui_element_check_type_cast(elem, ELEMENT_TYPE_INT_SETTING);
    return (const struct tui_int_setting *)(elem);
}

static struct tui_int_setting * tui_setting_to_int_setting(struct tui_setting * s) {
    tui_element_check_type_cast(&s->e, ELEMENT_TYPE_INT_SETTING);
    return (struct tui_int_setting *)(s);
}

static const struct tui_int_setting * tui_setting_to_int_setting_const(const struct tui_setting * s) {
    tui_element_check_type_cast(&s->e, ELEMENT_TYPE_INT_SETTING);
    return (const struct tui_int_setting *)(s);
}

struct tui_toggle_setting {
    struct tui_setting s;
    const char * text;
    bool enabled;
    bool save_val;
};

struct tui_toggle_setting * tui_toggle_setting_new(const char * name, bool enabled, uint8_t fg, uint8_t bg);

static void tui_toggle_setting_add_save_callback(struct tui_toggle_setting * setting,
                                                 const tui_setting_save_fn callback,
                                                 void * callback_ptr) {
    setting->s.save_callback = callback;
    setting->s.callback_ptr = callback_ptr;
}

static struct tui_toggle_setting * tui_element_to_toggle_setting(struct tui_element * elem) {
    tui_element_check_type_cast(elem, ELEMENT_TYPE_TOGGLE_SETTING);
    return (struct tui_toggle_setting *)(elem);
}

static const struct tui_toggle_setting * tui_element_to_toggle_setting_const(const struct tui_element * elem) {
    tui_element_check_type_cast(elem, ELEMENT_TYPE_TOGGLE_SETTING);
    return (const struct tui_toggle_setting *)(elem);
}

static struct tui_toggle_setting * tui_setting_to_toggle_setting(struct tui_setting * s) {
    tui_element_check_type_cast(&s->e, ELEMENT_TYPE_TOGGLE_SETTING);
    return (struct tui_toggle_setting *)(s);
}

static const struct tui_toggle_setting * tui_setting_to_toggle_setting_const(const struct tui_setting * s) {
    tui_element_check_type_cast(&s->e, ELEMENT_TYPE_TOGGLE_SETTING);
    return (const struct tui_toggle_setting *)(s);
}

struct tui_box_element {
    struct tui_element e;
    char /* nullable */ * title;
    int title_len;
    float width_percent;
    float height_percent;
    struct list_head children;
};

struct tui_box_element * tui_box_element_new(const char /* nullable */ * title, float width_percent,
                                             float height_percent, uint8_t fg, uint8_t bg);
void tui_box_element_free(struct tui_element * elem);
int tui_box_element_resize(struct tui_element * elem, int parent_row, int parent_col);

void tui_box_element_resize_children(const struct tui_box_element * elem);

static void tui_box_element_add_child(struct tui_box_element * elem, struct tui_element * child) {
    list_add_tail(&child->list, &elem->children);
    child->parent = &elem->e;
}

static struct tui_box_element * tui_element_to_box_element(struct tui_element * elem) {
    tui_element_check_type_cast(elem, ELEMENT_TYPE_BOX);
    return (struct tui_box_element *)(elem);
}

static const struct tui_box_element * tui_element_to_box_element_const(const struct tui_element * elem) {
    tui_element_check_type_cast(elem, ELEMENT_TYPE_BOX);
    return (const struct tui_box_element *)(elem);
}

struct tui_option_bar_option {
    struct tui_element e;
    char * text;
    int text_len;
    tui_op_t op;
    char keybind;
};

struct tui_option_bar_option * tui_option_bar_option_new(const char * text, char keybind, tui_op_t op,
                                                         uint8_t fg, uint8_t bg);
int tui_option_bar_option_resize(struct tui_element * elem, int inner_width, int parent_col);

static struct tui_option_bar_option * tui_element_to_option_bar_option(struct tui_element * elem) {
    tui_element_check_type_cast(elem, ELEMENT_TYPE_OPTION_BAR_OPTION);
    return (struct tui_option_bar_option *)(elem);
}

static const struct tui_option_bar_option * tui_element_to_option_bar_option_const(const struct tui_element * elem) {
    tui_element_check_type_cast(elem, ELEMENT_TYPE_OPTION_BAR_OPTION);
    return (const struct tui_option_bar_option *)(elem);
}

struct tui_option_bar {
    struct tui_element e;
    struct list_head children;
    float max_width_percent;
    int max_width;
    int parent_col;
    struct tui_option_bar_option * highlighted;
};

struct tui_option_bar * tui_option_bar_new(float max_width_percent);
void tui_option_bar_free(struct tui_element * elem);
int tui_option_bar_resize(struct tui_element * elem, int parent_row, int parent_col);
void tui_option_bar_resize_children(struct tui_option_bar * elem);

static void tui_option_bar_add_child(struct tui_option_bar * elem, struct tui_option_bar_option * child) {
    list_add_tail(&child->e.list, &elem->children);
    child->e.parent = &elem->e;
}

void tui_option_bar_highlight_next(struct tui_option_bar * elem);
void tui_option_bar_highlight_prev(struct tui_option_bar * elem);

static struct tui_option_bar * tui_element_to_option_bar(struct tui_element * elem) {
    tui_element_check_type_cast(elem, ELEMENT_TYPE_OPTION_BAR);
    return (struct tui_option_bar *)(elem);
}

static const struct tui_option_bar * tui_element_to_option_bar_const(const struct tui_element * elem) {
    tui_element_check_type_cast(elem, ELEMENT_TYPE_OPTION_BAR);
    return (const struct tui_option_bar *)(elem);
}

typedef void (*tui_menu_op_callback_fn)(struct tui_element /* nullable */ * highlighted,
                                        void /* nullable */ * callback_ptr,
                                        tui_op_t op);
struct tui_menu_op_callback {
    struct list_head list;
    tui_opmask_t opmask;
    void /* nullable */ * callback_ptr;
    tui_menu_op_callback_fn callback;
};

struct tui_menu_element {
    struct tui_element e;
    struct list_head children;
    struct tui_element /* nullable */ * highlighted;
    struct tui_box_element /* nullable */ * setting_box;
    struct tui_option_bar /* nullable */ * option_bar;
    struct list_head op_callbacks;
};

struct tui_menu_element * tui_menu_element_new(uint8_t fg, uint8_t bg);
void tui_menu_element_free(struct tui_element * elem);
int tui_menu_element_resize(struct tui_element * elem, int height, int width);

static void tui_menu_element_add_child(struct tui_menu_element * elem, struct tui_element * child) {
    list_add_tail(&child->list, &elem->children);
    child->parent = &elem->e;
}

static void tui_menu_element_set_setting_box(struct tui_menu_element * menu, struct tui_box_element * box) {
    menu->setting_box = box;
}

static void tui_menu_element_set_option_bar(struct tui_menu_element * menu, struct tui_option_bar * opt_bar) {
    menu->option_bar = opt_bar;
}

int tui_menu_element_add_op_callback(struct tui_menu_element * menu, tui_opmask_t opmask,
                                     tui_menu_op_callback_fn callback, void /* nullable */ * callback_ptr);
void tui_menu_element_run_op_callbacks(const struct tui_menu_element * menu, tui_op_t op);
void tui_menu_element_run_op_keybind(const struct tui_menu_element * menu, char keybind);

void tui_menu_element_highlight_first(struct tui_menu_element * menu);
void tui_menu_element_highlight_next(struct tui_menu_element * menu);
void tui_menu_element_highlight_prev(struct tui_menu_element * menu);

void tui_menu_element_sort_setting_box(const struct tui_menu_element * menu, list_cmp_fn /* nullable */ cmp);

static struct tui_menu_element * tui_element_to_menu_element(struct tui_element * elem) {
    tui_element_check_type_cast(elem, ELEMENT_TYPE_MENU);
    return (struct tui_menu_element *)(elem);
}

static const struct tui_menu_element * tui_element_to_menu_element_const(const struct tui_element * elem) {
    tui_element_check_type_cast(elem, ELEMENT_TYPE_MENU);
    return (const struct tui_menu_element *)(elem);
}

#endif //ORANGERPCD_TUI_ELEMENT_H
