//
// Created by Riley J. Theriault (she/her) on 12/20/26.
// Email: rileyjtheriault@gmail.com
//

#include <errno.h>
#include <getopt.h>
#include <unistd.h>

#include "orange_usock_client.h"
#include "client_logging.h"
#include "blobpack/orange_blob.h"
#include "blobpack/orange_blob_policy.h"
#include "blobpack/orange_blob_json_dec.h"
#include "blobpack/orange_blob_json_enc.h"
#include "system/unix.h"

static const char default_socket_path[] = ORANGE_SOCKET_PATH;

static size_t indent = 2;
static bool raw_mode = false;

static void print_usage(const char * executable_name) {
    fprintf(stderr,
        "Usage: %s [<options>] <command> [args...]\n"
        "Options:\n"
        "  -s, --socket-path <path>\n"
        "         Path to orangerpcd server UNIX socket. Default: %s\n"
        "  -i, --indent <chars>\n"
        "         JSON indent characters. Default: %zu\n"
        "  -r, --raw\n"
        "         Output raw json.\n"
        "  -V, --version\n"
        "         Get build version.\n"
        "  -v, --verbose\n"
        "         Increase logging verbosity level by 1. Default: %i\n"
        "  -q, --quiet\n"
        "         Disable logging by setting verbosity to -1.\n"
        "  -h, --help\n"
        "         Display this message and exit.\n"
        "\n"
        "Commands:\n"
        "  - call <object> <method> [<json_args>]\n"
        "  - list [<filter>]\n"
        "  - useradd <username>\n"
        "  - userdel <username>\n"
        "\n"
        "Supported logging verbosity levels:\n"
        "  |     Level     |     Name     |     Description                        |\n"
        "  |---------------|--------------|----------------------------------------|\n"
        "  |      -1       |     Quiet    |     No logging                         |\n"
        "  |       0       |   Important  |     Only errors and important logs     |\n"
        "  |       1       |     Info     |     Additional information logged      |\n"
        "  |       2       |     Debug    |     Verbose debug logging              |\n"
        "  |       3       |     Trace    |     Trace logging                      |\n"
        "\n", executable_name,
        default_socket_path,
        indent,
        g_orange_debug_level);
}

struct orange_cli_method {
    const char * name;
    int (*callback)(struct orange_usock_client * client, const char * executable_name, int argc, char ** argv);
    bool connect;
};

static int print_error(const struct orange_blob_field * error) {
    struct orange_blob_policy policy[] = {
        { .name = "message", .type = ORANGE_BLOB_FIELD_STRING, .flags = ORANGE_BLOB_POLICY_REQUIRED },
        { .name = "code", .type = ORANGE_BLOB_FIELD_INT32, .flags = ORANGE_BLOB_POLICY_REQUIRED }
    };
    if (orange_blob_field_parse_table_values(error, policy, 2, NULL) != 0) {
        ERROR("Failed to parse error response!\n\n");
        return 1;
    }
    fprintf(stdout,
        "Server returned an error!\n"
        "Code: %i\n"
        "Message: %s\n\n",
        orange_blob_field_get_i32(policy[1].value),
        orange_blob_field_get_string(policy[0].value));
    return 0;
}

static int print_response_json(const struct orange_usock_response * res) {
    if (res == NULL) {
        return 1;
    }
    if (raw_mode) {
        char * json = NULL;
        size_t json_len = 0;
        if (orange_blob_field_to_json(res->message, &json, &json_len) != 0) {
            ERROR("Failed to convert response to JSON!\n\n");
            return 1;
        }
        fprintf(stdout, "%s\n", json);
        free(json);
        return 0;
    }
    struct orange_blob_policy policy[] = {
        { .name = "result", .type = ORANGE_BLOB_FIELD_TABLE, .flags = ORANGE_BLOB_POLICY_OPTIONAL },
        { .name = "error", .type = ORANGE_BLOB_FIELD_TABLE, .flags = ORANGE_BLOB_POLICY_OPTIONAL }
    };
    if (orange_blob_field_parse_table_values(res->message, policy, 2, NULL) != 0) {
        ERROR("Failed to parse response!\n\n");
        return 1;
    }
    if (policy[1].value != NULL) {
        return print_error(policy[1].value);
    }
    if (policy[0].value == NULL) {
        ERROR("No result found in response message!\n\n");
        return 1;
    }
    char * json = NULL;
    size_t json_len = 0;
    if (orange_blob_field_to_formatted_json(policy[0].value, indent, &json, &json_len) != 0) {
        ERROR("Failed to convert response to JSON!\n\n");
        return 1;
    }
    fprintf(stdout, "%s\n", json);
    free(json);
    return 0;
}

static int orange_call(struct orange_usock_client * client, const char * executable_name,
                       const int argc, char ** argv) {
    if (argc < 2 || argc > 3) {
        ERROR("Expected 2 - 3 arguments to 'call' method, got %i.\n\n", argc);
        print_usage(executable_name);
        return 1;
    }

    const char * object = argv[0];
    const char * method = argv[1];

    struct orange_blob args_blob = { 0 };
    const struct orange_blob_field * args = NULL;
    if (argc == 3) {
        if (orange_blob_init(&args_blob, 0) != 0) {
            ERROR("Failed to initialize buffer for arguments!\n\n");
            return 1;
        }
        const int parse_ret = orange_blob_put_json(&args_blob, argv[2], strlen(argv[2]));
        if (parse_ret < 0) {
            orange_blob_free(&args_blob);
            ERROR("Failed to parse JSON args!\n");
            return 1;
        }
        args = orange_blob_field_first_child(orange_blob_head(&args_blob));
        if (parse_ret > 0) {
            ERROR("Failed to parse JSON args! Error: %s\n\n", orange_blob_field_get_string(args));
            orange_blob_free(&args_blob);
            return 1;
        }
    }

    const struct orange_usock_response * res = orange_usock_client_call(client, object, method, args);
    if (args != NULL) {
        orange_blob_free(&args_blob);
    }

    return print_response_json(res);
}

static int orange_list(struct orange_usock_client * client, const char * executable_name,
                       const int argc, char ** argv) {
    if (argc > 1) {
        ERROR("Expected 0 - 1 arguments to 'list' method, got %i.\n\n", argc);
        print_usage(executable_name);
        return 1;
    }

    const char * filter = argc == 1 ? argv[0] : NULL;

    const struct orange_usock_response * res = orange_usock_client_list(client, filter);
    return print_response_json(res);
}

static int orange_useradd(struct orange_usock_client * client, const char * executable_name,
                          const int argc, char ** argv) {
    if (argc != 1) {
        ERROR("Expected 1 argument to 'useradd' method, got %i.\n\n", argc);
        print_usage(executable_name);
        return 1;
    }
    if (geteuid() != 0) {
        ERROR("The '%s useradd' command must be ran as root to modify system accounts!\n\n", executable_name);
        return 1;
    }
    const char * username = argv[0];
    if (orange_unix_add_account(username, ORANGE_USER_DB_FILE,
        ORANGE_GROUP_DB_FILE, ORANGE_SHADOW_FILE) != 0) {
        return 1;
    }
    fprintf(stdout, "Successfully added user '%s'. Set password using 'passwd %s'.\n\n", username, username);
    return 0;
}

static int orange_userdel(struct orange_usock_client * client, const char * executable_name,
                          const int argc, char ** argv) {
    if (argc != 1) {
        ERROR("Expected 1 argument to 'userdel' method, got %i.\n\n", argc);
        print_usage(executable_name);
        return 1;
    }
    if (geteuid() != 0) {
        ERROR("The '%s userdel' command must be ran as root to modify system accounts!\n\n", executable_name);
        return 1;
    }
    const char * username = argv[0];
    if (orange_unix_delete_account(username, ORANGE_USER_DB_FILE,
        ORANGE_GROUP_DB_FILE, ORANGE_SHADOW_FILE) != 0) {
        return 1;
        }
    fprintf(stdout, "Successfully removed user '%s'.\n\n", username);
    return 0;
}

static const struct orange_cli_method cli_methods[] = {
    { .name = "call", .callback = orange_call, .connect = true },
    { .name = "list", .callback = orange_list, .connect = true },
    { .name = "useradd", .callback = orange_useradd, .connect = false },
    { .name = "userdel", .callback = orange_userdel, .connect = false }
};

int main(int argc, char ** argv) {
    const char * executable_name = argv[0];

    const struct option options[] = {
        { .name = "socket-path", .has_arg = required_argument, .flag = NULL, .val = 's' },
        { .name = "indent", .has_arg = required_argument, .flag = NULL, .val = 'i' },
        { .name = "raw", .has_arg = no_argument, .flag = NULL, .val = 'r' },
        { .name = "version", .has_arg = no_argument, .flag = NULL, .val = 'V' },
        { .name = "verbose", .has_arg = no_argument, .flag = NULL, .val = 'v' },
        { .name = "quiet", .has_arg = no_argument, .flag = NULL, .val = 'q' },
        { .name = "help", .has_arg = no_argument, .flag = NULL, .val = 'h' },
        { 0 }
    };

    const char * socket_path = default_socket_path;

    int c;
    while ((c = getopt_long(argc, argv, "s:i:rVvqh", options, NULL)) != -1) {
        switch(c) {
            case 's': {
                socket_path = optarg;
                break;
            }
            case 'i': {
                errno = 0;
                char * end;
                const long l = strtol(optarg, &end, 10);
                if (l < 0 || optarg == end || errno == ERANGE) {
                    ERROR("Failed to parse indent level!\n");
                    return 1;
                }
                indent = l;
                break;
            }
            case 'r': {
                raw_mode = true;
                g_orange_debug_level = -1;
                break;
            }
            case 'V': {
                fprintf(stdout, "neo-orangerpcd CLI version %s\n"
                    "\n", ORANGE_VERSION);
                return 0;
            }
            case 'v': {
                g_orange_debug_level++;
                break;
            }
            case 'q': {
                g_orange_debug_level = -1;
                break;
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

    argc -= optind;
    argv += optind;

    if (argc < 1) {
        print_usage(executable_name);
        return 1;
    }

    struct orange_usock_client client = { 0 };

    const char * cli_method = argv[0];
    argc--;
    argv++;

    int ret = -1;
    for (size_t i = 0; i < ARRAY_SIZE(cli_methods); ++i) {
        if (strcmp(cli_method, cli_methods[i].name) != 0) {
            continue;
        }
        if (cli_methods[i].connect) {
            if (orange_usock_client_connect(&client, socket_path) != 0) {
                return 1;
            }
        }
        ret = cli_methods[i].callback(&client, executable_name, argc, argv);
        if (cli_methods[i].connect) {
            orange_usock_client_disconnect(&client);
        }
        break;
    }

    if (ret == -1) {
        print_usage(executable_name);
        ret = 1;
    }

    return ret;
}