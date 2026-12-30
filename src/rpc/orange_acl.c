//
// Created by Riley J. Theriault (she/her) on 12/17/26.
// Email: rileyjtheriault@gmail.com
//
// Based on code by:
//	 Copyright (C) 2013 Felix Fietkau <nbd@openwrt.org>
//	 Copyright (C) 2013-2014 Jo-Philipp Wich <jow@openwrt.org>

#include "rpc/orange_acl.h"

#include <glob.h>
#include <stdlib.h>
#include <string.h>
#include <fnmatch.h>
#include <sys/stat.h>
#include <linux/limits.h>

#include "internal.h"
#include "utils/utype/avl-cmp.h"

struct orange_acl_scope {
	struct avl_node avl;
	struct avl_tree acls;
};

struct orange_acl_item {
	struct avl_node avl;
	const char * object;
	const char * method;
	char * perms;
	int sort_len;
};

/*
 * Keys in the AVL tree contain all pattern characters up to the first wildcard.
 * To look up entries, start with the last entry that has a key less than or
 * equal to the method name, then work backwards as long as the AVL key still
 * matches its counterpart in the object name
 */
#define uh_foreach_matching_acl_prefix(_acl, _avl, _obj, _func)     \
    for (_acl = avl_find_le_element(_avl, _obj, _acl, avl);         \
         _acl;                                                      \
         _acl = avl_is_first(_avl, &(_acl)->avl) ? NULL :           \
            avl_prev_element((_acl), avl))

#define uh_foreach_matching_acl(_acl, _avl, _obj, _func)            \
    uh_foreach_matching_acl_prefix(_acl, _avl, _obj, _func)         \
        if (!strncmp((_acl)->object, _obj, (_acl)->sort_len) &&     \
            !fnmatch((_acl)->object, (_obj), FNM_NOESCAPE) &&       \
            !fnmatch((_acl)->method, (_func), FNM_NOESCAPE))

void orange_acl_init(struct orange_acl * self) {
	avl_init(&self->acl_scopes, avl_strcmp, false, NULL);
}

void orange_acl_free(struct orange_acl * self) {
	struct orange_acl_scope * acl_scope;
	struct orange_acl_scope * temp_acl_scope;
	avl_for_each_element_safe(&self->acl_scopes, acl_scope, avl, temp_acl_scope) {
		struct orange_acl_item * acl;
		struct orange_acl_item * temp_acl;
		avl_remove_all_elements(&acl_scope->acls, acl, avl, temp_acl) {
			free(acl);
		}
		avl_delete(&self->acl_scopes, &acl_scope->avl);
		free(acl_scope);
	}
}

static struct orange_acl_scope * _new_acl_scope(const char * name) {
	char * new_name = NULL;
	struct orange_acl_scope * scope = calloc_a(sizeof(struct orange_acl_scope), &new_name, strlen(name) + 1);
	if (scope == NULL) {
		ERROR("Failed to allocate memory for new acl scope!\n");
		return NULL;
	}
	scope->avl.key = strcpy(new_name, name);
	avl_init(&scope->acls, avl_strcmp, true, NULL);
	return scope;
}

int orange_acl_grant(struct orange_acl * self, const char * scope, const char * object,
					 const char * method, const char * permissions) {
	const size_t object_len = strlen(object);
	const size_t method_len = strlen(method);
	const size_t permissions_len = strlen(permissions);

    struct orange_acl_scope * acl_scope = avl_find_element(&self->acl_scopes, scope, acl_scope, avl);
	if (acl_scope == NULL) {
		acl_scope = _new_acl_scope(scope);
		if (acl_scope == NULL) {
			return -1;
		}
		avl_insert(&self->acl_scopes, &acl_scope->avl);
	}

    const size_t id_len = strcspn(object, "*?[");

	char * new_object_name = NULL;
	char * new_method_name = NULL;
	char * new_id = NULL;
	char * new_permissions = NULL;

    struct orange_acl_item * acl = calloc_a(sizeof(struct orange_acl_item),
        &new_object_name, object_len + 1,
        &new_method_name, method_len + 1,
        &new_id, id_len + 1,
		&new_permissions, permissions_len + 1);

    if (acl == NULL) {
    	ERROR("Failed to allocate acl!\n");
        return -1;
	}

    acl->object = strcpy(new_object_name, object);
    acl->method = strcpy(new_method_name, method);
	acl->perms = strcpy(new_permissions, permissions);
    acl->avl.key = strncpy(new_id, object, id_len);

    avl_insert(&acl_scope->acls, &acl->avl);

    return 0;
}

int orange_acl_revoke(const struct orange_acl * self, const char * scope, const char * object,
					  const char * method, const char * permissions) {
	const size_t permissions_len = strlen(permissions);
	if (permissions_len == 0) {
		ERROR("Permissions length is 0!\n");
		return -1;
	}

	struct orange_acl_scope * acl_scope = avl_find_element(&self->acl_scopes, scope, acl_scope, avl);
	if (acl_scope == NULL) {
		return 0;
	}

	struct orange_acl_item * acl;
	uh_foreach_matching_acl(acl, &acl_scope->acls, object, method) {
		const size_t acl_permissions_length = strlen(acl->perms);

		for (size_t permission_index = 0; permission_index < permissions_len; ++permission_index) {
			for (size_t acl_permission_index = 0; acl_permission_index < acl_permissions_length; ++acl_permission_index) {
				if (permissions[permission_index] == acl->perms[acl_permission_index]) {
					acl->perms[acl_permission_index] = '-';
				}
			}
		}
	}

	return 0;
}

int orange_acl_access(const struct orange_acl * self, const char * scope, const char * object,
					  const char * method, const char * permissions, bool * result) {
	struct orange_acl_scope * acl_scope = avl_find_element(&self->acl_scopes, scope, acl_scope, avl);
	if (acl_scope == NULL) {
		*result = false;
		return 0;
	}

	const size_t permissions_len = strlen(permissions);
	uint8_t buf[256] = { 0 };
	uint8_t * matching = buf;
	if (permissions_len > sizeof(buf)) {
		matching = calloc(1, permissions_len);
		if (matching == NULL) {
			ERROR("Failed to allocate buffer for permission matches!\n");
			return -1;
		}
	}

	struct orange_acl_item * acl;
	uh_foreach_matching_acl(acl, &acl_scope->acls, object, method) {
		const size_t acl_permissions_length = strlen(acl->perms);

		for (size_t required_idx = 0; required_idx < permissions_len; ++required_idx) {
			for (size_t acl_idx = 0; acl_idx < acl_permissions_length; ++acl_idx) {
				if (permissions[required_idx] == acl->perms[acl_idx]) {
					matching[required_idx] = 0x01;
					break;
				}
			}
		}
	}

	for (size_t required_idx = 0; required_idx < permissions_len; ++required_idx) {
		if (matching[required_idx] == 0x00) {
			*result = false;
			goto success;
		}
	}

	*result = true;

success:
	if (permissions_len > sizeof(buf)) {
		free(matching);
	}
	return 0;
}

static bool _is_whitespace(const char c) {
	switch (c) {
		case ' ': {
			return true;
		} case '\t': {
			return true;
		}
		default: {
			return false;
		}
	}
}

static bool _is_valid_character(const char c) {
	return c >= '!' && c <= '~';
}

int orange_acl_load_file(struct orange_acl * self, const char * acl_path) {
	FILE * acl_file = fopen(acl_path, "r");
	if (acl_file == NULL) {
		ERROR("Failed to open acl file: %s!\n", acl_path);
		return -1;
	}

	char line[1024];
	size_t line_number = 0;
	char * line_copy = NULL;

	while (fgets(line, sizeof(line), acl_file) != NULL) {
		line[strcspn(line, "\r\n")] = '\0';

		line_number++;

		line_copy = strdup(line);
		if (line_copy == NULL) {
			ERROR("Failed to strdup line!\n");
			fclose(acl_file);
			return -1;
		}

		char * c = line_copy;
		for (; _is_whitespace(*c); ++c) {

		}

		if (*c == '\0') {
			free(line_copy);
			continue;
		}

		// Skip comments
		if (*c == '/' && *(c + 1) == '/') {
			free(line_copy);
			continue;
		}

		if (!_is_valid_character(*c)) {
			ERROR("Failed to parse acl scope on line %zu of acl file %s!\n", line_number, acl_path);
			goto parse_error;
		}

		char * scope = c;
		c++;

		for (; _is_valid_character(*c); ++c) {

		}

		if (!_is_whitespace(*c)) {
			ERROR("Failed to parse acl scope on line %zu of acl file %s!\n", line_number, acl_path);
			goto parse_error;
		}

		*c = '\0';
		c++;

		for (; _is_whitespace(*c); ++c) {

		}

		if (!_is_valid_character(*c)) {
			ERROR("Failed to parse object name on line %zu of acl file %s!\n", line_number, acl_path);
			goto parse_error;
		}

		char * object = c;
		c++;

		for (; _is_valid_character(*c); ++c) {

		}

		if (!_is_whitespace(*c)) {
			ERROR("Failed to parse object name on line %zu of acl file %s!\n", line_number, acl_path);
			goto parse_error;
		}

		*c = '\0';
		c++;

		for (; _is_whitespace(*c); ++c) {

		}

		if (!_is_valid_character(*c)) {
			ERROR("Failed to parse method name on line %zu of acl file %s!\n", line_number, acl_path);
			goto parse_error;
		}

		char * method = c;
		c++;

		for (; _is_valid_character(*c); ++c) {

		}

		if (!_is_whitespace(*c)) {
			ERROR("Failed to parse method name on line %zu of acl file %s!\n", line_number, acl_path);
			goto parse_error;
		}

		*c = '\0';
		c++;

		for (; _is_whitespace(*c); ++c) {

		}

		if (!_is_valid_character(*c)) {
			ERROR("Failed to parse permissions on line %zu of acl file %s!\n", line_number, acl_path);
			goto parse_error;
		}

		char * permissions = c;
		c++;

		for (; _is_valid_character(*c); ++c) {

		}

		bool valid = false;

		if (_is_whitespace(*c)) {
			*c = '\0';
			c++;

			for (; _is_whitespace(*c); ++c) {

			}

			valid = true;
		}

		if (*c == '/') {
			if (*(c + 1) != '/') {
				if (valid) {
					ERROR("Trailing garbage on line %zu of acl file %s! Comments require two '/' characters.\n", line_number, acl_path);
					goto parse_error;
				}

				ERROR("Failed to parse permissions on line %zu of acl file %s! Comments require two '/' characters.\n", line_number, acl_path);
				goto parse_error;
			}
			*c = '\0';
		} else if (*c != '\0') {
			if (valid) {
				ERROR("Trailing garbage on line %zu of acl file %s! Comment it out with '//' and it will be ignored.\n", line_number, acl_path);
				goto parse_error;
			}

			ERROR("Failed to parse permissions on line %zu of acl file %s!\n", line_number, acl_path);
			goto parse_error;
		}

		if (*scope == '!') {
			TRACE("Revoking acl '%s %s %s %s' from acl file %s\n", scope, object, method, permissions, acl_path);
			if (orange_acl_revoke(self, scope, object, method, permissions) != 0) {
				ERROR("Failed to revoke session acl '%s %s %s %s' from acl file %s!\n", scope, object, method, permissions, acl_path);
				goto parse_error;
			}
		} else {
			TRACE("Granting acl '%s %s %s %s' from acl file %s\n", scope, object, method, permissions, acl_path);
			if (orange_acl_grant(self, scope, object, method, permissions) != 0) {
				ERROR("Failed to grant user acl '%s %s %s %s' from acl file %s!\n", scope, object, method, permissions, acl_path);
				goto parse_error;
			}
		}

		free(line_copy);
	}

	fclose(acl_file);
	return 0;
parse_error:
	free(line_copy);
	fclose(acl_file);
	return -1;
}

int orange_acl_load(struct orange_acl * self, const char * directory,
					const size_t directory_len, const char * acl_name) {
	char glob_path[PATH_MAX + 1] = { 0 };
	const int snprintf_ret = directory[directory_len - 1] == '/' ?
		snprintf(glob_path, sizeof(glob_path), "%s%s.acl", directory, acl_name) :
		snprintf(glob_path, sizeof(glob_path), "%s/%s.acl", directory, acl_name);
	if (snprintf_ret < 0 || snprintf_ret >= sizeof(glob_path)) {
		ERROR("Failed to format acl path!\n");
		return -1;
	}

	glob_t glob_result = { 0 };
	const int glob_ret = glob(glob_path, 0, NULL, &glob_result);
	if (glob_ret == GLOB_NOMATCH) {
		return 0;
	}
	if (glob_ret != 0) {
		ERROR("Failed to glob for acls with pattern '%s' in acl directory: %s!\n", acl_name, directory);
	}
	int ret = 0;
	for (size_t i = 0; i < glob_result.gl_pathc; ++i) {
		const char * acl_path = glob_result.gl_pathv[i];

		struct stat st = { 0 };
		if (stat(acl_path, &st) != 0) {
			ERROR("Failed to get permissions for acl file: %s!\n", acl_path);
			ret |= -1;
			continue;
		}

		if ((st.st_mode & 0777) != 0600) {
			ERROR("Acl file %s must have 0600 permissions! Not loading!\n", acl_path);
			ret |= -1;
			continue;
		}

		if (orange_acl_load_file(self, acl_path) != 0) {
			ERROR("Failed to load acls from file: %s!\n", acl_path);
			ret |= -1;
		}
	}

	globfree(&glob_result);
	return ret;
}

void orange_acl_to_blob(const struct orange_acl * self, struct orange_blob * blob) {
	struct orange_acl_scope * acl_scope;
	struct orange_acl_scope * temp_acl_scope;
	avl_for_each_element_safe(&self->acl_scopes, acl_scope, avl, temp_acl_scope) {
		orange_blob_put_string(blob, acl_scope->avl.key);
		const orange_blob_offset_t scope_table = orange_blob_open_table(blob);

		struct orange_acl_item * acl;
		avl_for_each_element(&acl_scope->acls, acl, avl){
			orange_blob_put_string(blob, acl->avl.key);
			const orange_blob_offset_t acl_table = orange_blob_open_table(blob);

			orange_blob_put_string(blob, "object");
			orange_blob_put_string(blob, acl->object);
			orange_blob_put_string(blob, "method");
			orange_blob_put_string(blob, acl->method);
			orange_blob_put_string(blob, "perms");
			orange_blob_put_string(blob, acl->perms);

			orange_blob_close_table(blob, acl_table);
		}

		orange_blob_close_table(blob, scope_table);
	}
}