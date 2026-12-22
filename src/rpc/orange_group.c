//
// Created by Riley J. Theriault (she/her) on 12/17/26.
// Email: rileyjtheriault@gmail.com
//

#include "orange_group.h"

#include <errno.h>
#include <string.h>
#include <unistd.h>

#include "internal.h"

int orange_group_name_to_gid(const char * group_name, gid_t * out) {
    const long sysconf_size = sysconf(_SC_GETGR_R_SIZE_MAX);
    size_t bufsize = sysconf_size > 0 ? sysconf_size : 4096;
    char * buf = malloc(bufsize);
    if (buf == NULL) {
        ERROR("Failed to allocate a %zu byte buffer for getgrgid_r()!\n", bufsize);
        return -1;
    }

    struct group grp = { 0 };
    struct group * result = NULL;

    int ret = 0;
    while ((ret = getgrnam_r(group_name, &grp, buf, bufsize, &result)) == ERANGE) {
        bufsize *= 2;
        char * resized = realloc(buf, bufsize);
        if (resized == NULL) {
            free(buf);
            ERROR("Failed to resize buffer to %zu bytes for getgrgid_r()!\n", bufsize);
            return -1;
        }
        buf = resized;
    }

    if (ret != 0) {
        free(buf);
        char errbuf[256];
        ERROR("getgrgid_r failed! Error: %s\n", strerror_r(ret, errbuf, sizeof(errbuf)));
        return -1;
    }

    if (result == NULL) {
        free(buf);
        return ENOENT;
    }

    *out = grp.gr_gid;
    free(buf);
    return 0;
}

int orange_group_init(struct orange_group * self, const gid_t gid, const char * name) {
    if (pthread_mutex_init(&self->lock, NULL) != 0) {
        ERROR("Failed to init pthread mutex!\n");
        return -1;
    }
    self->gid = gid;
    self->group_name = strdup(name);
    if (self->group_name == NULL) {
        ERROR("Failed to strdup group name!\n");
        return -1;
    }
    orange_acl_init(&self->permissions);
    return 0;
}

void orange_group_free(struct orange_group * self) {
    if (self == NULL) {
        return;
    }
    free(self->group_name);
    self->group_name = NULL;
    orange_acl_free(&self->permissions);
}

int orange_group_load_config(struct orange_group * self, const struct uci_section * section, const char * acl_directory) {
    pthread_mutex_lock(&self->lock);
    const size_t acl_directory_len = strlen(acl_directory);
    struct uci_element * element = NULL;
    uci_foreach_element(&section->options, element) {
        const struct uci_option * option = uci_to_option(element);
        switch (option->type) {
            case UCI_TYPE_STRING: {
                ERROR("Unknown string type UCI config option: %s.%s.%s!", ORANGE_CONFIG_NAME,
                    section->e.name, option->e.name);
                goto error;
            }
            case UCI_TYPE_LIST: {
                if (strcmp(option->e.name, "acls") == 0) {
                    const struct uci_element * list_item = NULL;
                    uci_foreach_element(&option->v.list, list_item) {
                        INFO("Loading acl '%s' for group %s\n", list_item->name, self->group_name);
                        if (orange_acl_load(&self->permissions, acl_directory, acl_directory_len, list_item->name) != 0) {
                            goto error;
                        }
                    }
                    break;
                }
                ERROR("Unknown list type UCI config option: %s.%s.%s!", ORANGE_CONFIG_NAME,
                    section->e.name, option->e.name);
                goto error;
            }
        }
    }
    pthread_mutex_unlock(&self->lock);
    return 0;
error:
    pthread_mutex_unlock(&self->lock);
    return -1;
}