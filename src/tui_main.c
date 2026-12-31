//
// Created by Riley J. Theriault (she/her) on 12/24/26.
// Email: rileyjtheriault@gmail.com
//

#include <ctype.h>
#include <getopt.h>

#include "config.h"
#include "logging.h"
#include "rpc/orange.h"
#include "rpc/orange_user.h"
#include "rpc/orange_group.h"
#include "tui/tui_element.h"
#include "tui/tui_renderer.h"

static struct orange * ctx;

static void print_usage(const char * executable_name) {
    fprintf(stderr,
        "Usage: %s [<options>]\n"
        "Options:\n"
        "  -a, --acl-dir <path>\n"
        "         Directory to load acls from. Default: %s\n"
        "  -V, --version\n"
        "         Get build version.\n"
        "  -h, --help\n"
        "         Display this message and exit.\n"
        "\n", executable_name,
        default_acl_dir);
}

static const char menu_text[] = "Up and down arrow keys navigate the setting list. Left and right arrow keys navigate the option bar. Highlighted letters are hotkeys. NOTE: This menu is currently a work in progress and may be missing some functionality.";

static struct tui_menu_element * main_menu;
static struct tui_menu_element * users_menu;
LIST_HEAD(user_menu_list);
LIST_HEAD(group_menu_list);

struct tui_user_menu {
    struct list_head list;
    struct tui_menu_element * menu;
    struct orange_user * user;
};

static struct tui_menu_element * new_menu(const char * config_box_title, const bool extended_options) {
    struct tui_menu_element * menu = tui_menu_element_new(231, 234);
    struct tui_box_element * menu_box = tui_box_element_new("orangerpcd Configuration",
        1.0f, 1.0f, 231, 234);
    tui_menu_element_add_child(menu, &menu_box->e);

    struct tui_text_element * help_text = tui_text_element_new(menu_text, 231, 234);
    tui_box_element_add_child(menu_box, &help_text->e);

    struct tui_pad_element * top_padding = tui_pad_element_new(0.10f);
    tui_box_element_add_child(menu_box, &top_padding->e);

    struct tui_box_element * config_box = tui_box_element_new(config_box_title,
        0.65f, 0.55f, 231, 238);
    tui_box_element_add_child(menu_box, &config_box->e);
    tui_menu_element_set_setting_box(menu, config_box);

    struct tui_pad_element * bottom_padding = tui_pad_element_new(0.10f);
    tui_box_element_add_child(menu_box, &bottom_padding->e);

    struct tui_option_bar * option_bar = tui_option_bar_new(0.90f);
    tui_box_element_add_child(menu_box, &option_bar->e);
    tui_menu_element_set_option_bar(menu, option_bar);

    struct tui_option_bar_option * select_op = tui_option_bar_option_new("Select", 's',
        OPTION_BAR_OP_SELECT, 231, 234);
    tui_option_bar_add_child(option_bar, select_op);
    struct tui_option_bar_option * exit_op = tui_option_bar_option_new("Exit", 'e',
        OPTION_BAR_OP_EXIT, 231, 234);
    tui_option_bar_add_child(option_bar, exit_op);
    if (extended_options) {
        struct tui_option_bar_option * add_op = tui_option_bar_option_new("Add", 'a',
            OPTION_BAR_OP_ADD, 231, 234);
        tui_option_bar_add_child(option_bar, add_op);
        struct tui_option_bar_option * delete_op = tui_option_bar_option_new("Delete", 'd',
            OPTION_BAR_OP_DELETE, 231, 234);
        tui_option_bar_add_child(option_bar, delete_op);
    }

    return menu;
}

static void set_allow_login_cb(void * callback_ptr, const void * new_val) {
    struct orange_user * user = (struct orange_user *)(callback_ptr);
    orange_user_set_allow_login(user, *(bool *)(new_val));
}

static void build_user_menu(struct orange_user * user) {
    char menu_name[256];
    snprintf(menu_name, sizeof(menu_name), "User: %s", user->username.ptr);

    struct tui_menu_element * menu = new_menu(menu_name, false);
    struct tui_box_element * config_box = menu->setting_box;

    struct tui_toggle_setting * allow_login = tui_toggle_setting_new("Allow Login",
        user->allow_login, 231, 238);
    tui_toggle_setting_add_save_callback(allow_login, set_allow_login_cb, user);
    tui_box_element_add_child(config_box, &allow_login->s.e);

    tui_menu_element_highlight_first(menu);

    struct tui_user_menu * user_menu = calloc(1, sizeof(struct tui_user_menu));
    if (user_menu == NULL) {
        return;
    }

    user_menu->menu = menu;
    user_menu->user = user;

    list_add_tail(&user_menu->list, &user_menu_list);
}

static void build_users_menu() {
    struct tui_menu_element * menu = new_menu("Users", true);
    struct tui_box_element * config_box = menu->setting_box;

    struct tui_user_menu * user_menu;
    list_for_each_entry(user_menu, &user_menu_list, list) {
        struct tui_nav_element * nav_element = tui_nav_element_new(user_menu->user->username.ptr,
            user_menu->menu, 231, 238);
        tui_box_element_add_child(config_box, &nav_element->e);
    }

    tui_menu_element_sort_setting_box(menu, NULL);
    tui_menu_element_highlight_first(menu);

    users_menu = menu;
}

static void build_main_menu() {
    struct tui_menu_element * menu = new_menu("Main Menu", false);
    struct tui_box_element * config_box = menu->setting_box;

    build_users_menu();
    struct tui_nav_element * users_menu_nav = tui_nav_element_new("Users", users_menu, 231, 238);
    tui_box_element_add_child(config_box, &users_menu_nav->e);

    tui_menu_element_highlight_first(menu);

    main_menu = menu;
}

int main(const int argc, char ** argv) {
    const char * executable_name = argv[0];

    const struct option options[] = {
        { .name = "acl-dir", .has_arg = required_argument, .flag = NULL, .val = 'a' },
        { .name = "version", .has_arg = no_argument, .flag = NULL, .val = 'V' },
        { .name = "help", .has_arg = no_argument, .flag = NULL, .val = 'h' },
        { 0 }
    };

    struct orange_rpc_config rpc_config = {
        .acl_path = default_acl_dir,
        .plugin_path = "",
        .num_threads = 0
    };

    int c;
    while ((c = getopt_long(argc, argv, "a:p:l:s:t:Vvqh", options, NULL)) != -1) {
        switch(c) {
            case 'a': {
                rpc_config.acl_path = optarg;
                break;
            }
            case 'V': {
                fprintf(stdout, "neo-orangerpcd terminal UI version %s\n"
                    "\n", ORANGE_VERSION);
                return 0;
            }
            case 'h': {
                print_usage(executable_name);
                return 0;
            }
            default: {
                print_usage(executable_name);
                return 1;
            }
        }
    }

    ctx = orange_new(&rpc_config);
    if (ctx == NULL) {
        return 1;
    }

    orange_hashmap_for_each_not_empty(&ctx->users, i) {
        struct orange_user * user = orange_hashmap_get_index_value(&ctx->users, i, struct orange_user);
        build_user_menu(user);
    }

    build_main_menu();
    build_users_menu();

    tui_render_loop(main_menu, tui_renderer_default_key_callback);
    main_menu->e.free(&main_menu->e);
    users_menu->e.free(&users_menu->e);
    struct tui_user_menu * user_menu;
    list_for_each_entry(user_menu, &user_menu_list, list) {
        user_menu->menu->e.free(&user_menu->menu->e);
    }
    return 0;
}
