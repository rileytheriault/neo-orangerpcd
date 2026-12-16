/*
	Rewritten by Riley J. Theriault (she/her) in 2026
	Email: rileyjtheriault@gmail.com

	Copyright (C) 2016 Martin K. Schröder <mkschreder.uk@gmail.com>

	Based on code by: 
	Copyright (C) 2013 Felix Fietkau <nbd@openwrt.org>
	Copyright (C) 2013-2014 Jo-Philipp Wich <jow@openwrt.org>

	This program is free software: you can redistribute it and/or modify
	it under the terms of the GNU General Public License as published by
	the Free Software Foundation, either version 3 of the License, or
	(at your option) any later version.

	This program is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
	GNU General Public License for more details.

	You should have received a copy of the GNU General Public License
	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#include "orange_user.h"

#include <glob.h>
#include <stdlib.h>
#include <string.h>
#include <fnmatch.h>
#include <pthread.h>
#include <sys/stat.h>
#include <linux/limits.h>

#include "orange_acl.h"

#include "blobpack/orange_blob.h"
#include "utils/base32.h"

#include "utils/internal.h"
#include "utils/string.h"
#include "utils/crypto/sha256.h"
#include "utils/utype/avl-cmp.h"

static int _grant_acl(struct orange_user * self, const char * scope, const char * object_name, const char * method_name, const char * permissions) {
	const size_t object_name_length = strlen(object_name);
	if (object_name_length == 0) {
		ERROR("Object name length is 0!\n");
		return -1;
	}

	const size_t method_name_length = strlen(method_name);
	if (method_name_length == 0) {
		ERROR("Method name length is 0\n");
		return -1;
	}

	const size_t permissions_length = strlen(permissions);
	if (permissions_length == 0) {
		ERROR("Permissions length is 0!\n");
		return -1;
	}

	const size_t id_length = strcspn(object_name, "*?[");

    struct orange_acl * acl = NULL;
    struct orange_acl_scope * acl_scope = NULL;

	char * new_scope = NULL;
	char * new_object_name = NULL;
	char * new_method_name = NULL;
	char * new_id = NULL;
	char * new_permissions = NULL;

    acl_scope = avl_find_element(&self->acl_scopes, scope, acl_scope, avl);

    if (acl_scope == NULL) {
        acl_scope = calloc_a(sizeof(*acl_scope), &new_scope, strlen(scope) + 1);

        if (acl_scope == NULL) {
        	ERROR("acl scope is null!\n");
            return -1;
		}

        acl_scope->avl.key = strcpy(new_scope, scope);

    	if (acl_scope->avl.key == NULL) {
    		ERROR("Failed to strcpy scope string!\n");
    		return -1;
    	}

        avl_init(&acl_scope->acls, avl_strcmp, true, NULL);
        avl_insert(&self->acl_scopes, &acl_scope->avl);
    }

    const size_t id_len = strcspn(object_name, "*?[");

    acl = calloc_a(sizeof(struct orange_acl),
        &new_object_name, object_name_length + 1,
        &new_method_name, method_name_length + 1,
        &new_id, id_len + 1,
		&new_permissions, permissions_length + 1);

    if (acl == NULL) {
    	ERROR("Failed to allocate acl!\n");
        return -1;
	}

    acl->object = strcpy(new_object_name, object_name);
    acl->function = strcpy(new_method_name, method_name);
	acl->perms = strcpy(new_permissions, permissions);
    acl->avl.key = strncpy(new_id, object_name, id_len);

	if (acl->object == NULL || acl->function == NULL || acl->perms == NULL || acl->avl.key == NULL ) {
		ERROR("strcpy returned null!\n");
		return -1;
	}

    avl_insert(&acl_scope->acls, &acl->avl);

    return 0;
}

static int _revoke_acl(const struct orange_user * self, const char * scope, const char * object_name, const char * method_name, const char * permissions) {
	const size_t permissions_len = strlen(permissions);
	if (permissions_len == 0) {
		ERROR("Permissions length is null!\n");
		return -1;
	}

	struct orange_acl * acl = NULL;
	struct orange_acl_scope * acl_scope = NULL;

	acl_scope = avl_find_element(&self->acl_scopes, scope, acl_scope, avl);

	if (acl_scope == NULL) {
		ERROR("Failed to find acl scope '%s'!\n", scope);
		return -1;
	}

	uh_foreach_matching_acl(acl, &acl_scope->acls, object_name, method_name) {
		const size_t acl_permissions_length = strlen(acl->perms);
		if (acl_permissions_length == 0) {
			ERROR("acl permissions list length for method %s from object %s is 0!\n", method_name, object_name);
			continue;
		}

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

static int _load_acl_file(struct orange_user * user, const char * acl_path) {
	if (user == NULL || acl_path == NULL) {
		ERROR("Param is null!\n");
		return -1;
	}

	FILE * acl_file = fopen(acl_path, "r");
	if (acl_file == NULL) {
		ERROR("Failed to open acl file: %s!\n", acl_path);
		return -1;
	}

	char line[1024];
	size_t line_number = 0;

	while (fgets(line, sizeof(line), acl_file) != NULL) {
		line[strcspn(line, "\r\n")] = '\0';

		line_number++;

		char * line_copy = strdup(line);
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
			free(line_copy);
			continue;
		}

		char * scope = c;
		c++;

		for (; _is_valid_character(*c); ++c) {

		}

		if (!_is_whitespace(*c)) {
			ERROR("Failed to parse acl scope on line %zu of acl file %s!\n", line_number, acl_path);
			free(line_copy);
			continue;
		}

		*c = '\0';
		c++;

		for (; _is_whitespace(*c); ++c) {

		}

		if (!_is_valid_character(*c)) {
			ERROR("Failed to parse object name on line %zu of acl file %s!\n", line_number, acl_path);
			free(line_copy);
			continue;
		}

		char * object = c;
		c++;

		for (; _is_valid_character(*c); ++c) {

		}

		if (!_is_whitespace(*c)) {
			ERROR("Failed to parse object name on line %zu of acl file %s!\n", line_number, acl_path);
			free(line_copy);
			continue;
		}

		*c = '\0';
		c++;

		for (; _is_whitespace(*c); ++c) {

		}

		if (!_is_valid_character(*c)) {
			ERROR("Failed to parse method name on line %zu of acl file %s!\n", line_number, acl_path);
			free(line_copy);
			continue;
		}

		char * method = c;
		c++;

		for (; _is_valid_character(*c); ++c) {

		}

		if (!_is_whitespace(*c)) {
			ERROR("Failed to parse method name on line %zu of acl file %s!\n", line_number, acl_path);
			free(line_copy);
			continue;
		}

		*c = '\0';
		c++;

		for (; _is_whitespace(*c); ++c) {

		}

		if (!_is_valid_character(*c)) {
			ERROR("Failed to parse permissions on line %zu of acl file %s!\n", line_number, acl_path);
			free(line_copy);
			continue;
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
					free(line_copy);
					continue;
				}

				ERROR("Failed to parse permissions on line %zu of acl file %s! Comments require two '/' characters.\n", line_number, acl_path);
				free(line_copy);
				continue;
			}
			*c = '\0';
		} else if (*c != '\0' && !valid) {
			if (valid) {
				ERROR("Trailing garbage on line %zu of acl file %s! Comment it out with '//' and it will be ignored.\n", line_number, acl_path);
				free(line_copy);
				continue;
			}

			ERROR("Failed to parse permissions on line %zu of acl file %s!\n", line_number, acl_path);
			free(line_copy);
			continue;
		}

		if (*scope == '!') {
			TRACE("Revoking acl '%s %s %s %s' from acl file %s\n", scope, object, method, permissions, acl_path);
			if (_revoke_acl(user, scope, object, method, permissions) != 0) {
				ERROR("Failed to revoke session acl '%s %s %s %s' from acl file %s!\n", scope, object, method, permissions, acl_path);
			}
		} else {
			TRACE("Granting acl '%s %s %s %s' from acl file %s\n", scope, object, method, permissions, acl_path);
			if (_grant_acl(user, scope, object, method, permissions) != 0) {
				ERROR("Failed to grant user acl '%s %s %s %s' from acl file %s!\n", scope, object, method, permissions, acl_path);
			}
		}

		free(line_copy);
	}

	fclose(acl_file);

	return 0;
}

static int _load_user_acls(struct orange_user * user, const char * directory, const char * acl_name) {
	if (user == NULL || directory == NULL || acl_name == NULL) {
		ERROR("Param is null!\n");
		return -1;
	}

	char glob_path[PATH_MAX + 1] = { 0 };
	const size_t dir_path_len = strlen(directory);
	const size_t acl_name_len = strlen(acl_name);
	if (dir_path_len + acl_name_len + 5 > sizeof(glob_path)) {
		ERROR("Glob path too long for buffer!\n");
		return -1;
	}

	int snprintf_ret;
	if (directory[dir_path_len - 1] == '/') {
		snprintf_ret = snprintf(glob_path, sizeof(glob_path), "%s%s.acl", directory, acl_name);
	} else {
		snprintf_ret = snprintf(glob_path, sizeof(glob_path), "%s/%s.acl", directory, acl_name);
	}

	if (snprintf_ret < 0 || snprintf_ret >= sizeof(glob_path)) {
		ERROR("Failed to format acl path!\n");
		return -1;
	}

	glob_t glob_result = { 0 };
	if (glob(glob_path, 0, NULL, &glob_result) != 0) {
		ERROR("Failed to glob for acls: %s!\n", acl_name);
		return -1;
	}

	for (size_t i = 0; i < glob_result.gl_pathc; ++i) {
		const char * acl_path = glob_result.gl_pathv[i];

		struct stat st = { 0 };
		if (stat(acl_path, &st) != 0) {
			ERROR("Failed to get permissions for acl file: %s!\n", acl_path);
			continue;
		}

		if ((st.st_mode & 0777) != 0600) {
			ERROR("acl file %s must have 0600 permissions! Not loading!\n", acl_path);
			continue;
		}

		if (_load_acl_file(user, acl_path) != 0) {
			ERROR("Failed to load acls from file: %s!\n", acl_path);
		}
	}

	globfree(&glob_result);

	return 0;
}

int orange_user_init(struct orange_user * self, const struct orange_string * username) {
	sha256_explicit_bzero(self, sizeof(struct orange_user));
	if (pthread_mutex_init(&self->lock, NULL) != 0) {
		ERROR("Failed to init pthread mutex!\n");
		return -1;
	}
	memcpy(&self->username, username, sizeof(struct orange_string));
	avl_init(&self->acl_scopes, avl_strcmp, false, NULL);
	return 0;
}

void orange_user_free(struct orange_user * self) {
	pthread_mutex_lock(&self->lock);
	pthread_mutex_lock(&self->active_session_lock);

	struct orange_acl_scope * acl_scope = NULL;
	struct orange_acl_scope * temp_acl_scope = NULL;
	avl_for_each_element_safe(&self->acl_scopes, acl_scope, avl, temp_acl_scope) {
		struct orange_acl * acl = NULL;
		struct orange_acl * temp_acl = NULL;

		avl_remove_all_elements(&acl_scope->acls, acl, avl, temp_acl) {
			free(acl);
		}

		avl_delete(&self->acl_scopes, &acl_scope->avl);
		free(acl_scope);
	}

	free(self->username.ptr);
	if (self->totp_secret != NULL) {
		sha256_explicit_bzero(self->totp_secret, self->totp_secret_len);
		free(self->totp_secret);
		self->totp_secret = NULL;
	}

	pthread_mutex_unlock(&self->lock);
	pthread_mutex_destroy(&self->lock);
	pthread_mutex_unlock(&self->active_session_lock);
	pthread_mutex_destroy(&self->active_session_lock);
}

int orange_user_add_acl(struct orange_user * self, const char * acl, const char * acl_directory) {
	return _load_user_acls(self, acl_directory, acl);
}

int orange_user_add_totp(struct orange_user * self, const char * totp_secret, const uint32_t time_step) {
	pthread_mutex_lock(&self->lock);
	self->has_totp = true;
	self->totp_time_step = time_step;
	if (base32_decode(totp_secret, strlen(totp_secret), &self->totp_secret, &self->totp_secret_len) != 0) {
		ERROR("TOTP secret must be base32 formatted string!\n");
		return -1;
	}
	pthread_mutex_unlock(&self->lock);
	return 0;
}