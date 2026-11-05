/*
	JUCI Backend Server

	Copyright (C) 2016 Martin K. Schröder <mkschreder.uk@gmail.com>

	Based on code by: 
	Copyright (C) 2013 Felix Fietkau <nbd@openwrt.org>
	Copyright (C) 2013-2014 Jo-Philipp Wich <jow@openwrt.org>

	Rewritten by Riley J. Theriault (she/her) in 2026
	Email: rileyjtheriault@gmail.com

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


#include <stdlib.h>
#include <string.h>

#include "../blobpack/blobpack.h"
#include <utype/avl-cmp.h>
#include <pthread.h>

#include "orange_user.h"

#include <glob.h>

#include "../utils/internal.h"
#include "../utils/string.h"

// WIP

/*
static int _load_acl_file(const char * path, char ** results) {
	if (path == NULL || results == NULL) {
		ERROR("_load_acl_file: Param is null!\n");
		return -1;
	}

	FILE * file = fopen(path, "r");
	if (file == NULL) {
		ERROR("_load_acl_file: Failed to open acl file: %s!\n", path);
		return -1;
	}

	if (fseek(file, 0l, SEEK_END) != 0) {
		ERROR("_load_acl_file: Failed to seek acl file: %s!\n", path);
		fclose(file);
		return -1;
	}

	const long ftell_size = ftell(file);
	if (ftell_size < 0) {
		ERROR("_load_acl_file: Failed to get acl file size for: %s!\n", path);
		fclose(file);
		return -1;
	}
	const size_t size = (size_t)(ftell_size);

	if (fseek(file, 0l, SEEK_SET) != 0) {
		ERROR("_load_acl_file: Failed to seek acl file: %s!\n", path);
		fclose(file);
		return -1;
	}

	char * buffer = calloc(1, size + 1);
	if (buffer == NULL) {
		ERROR("_load_acl_file: Failed to allocate buffer for acl file: %s!\n", path);
		fclose(file);
		return -1;
	}

	const size_t read_bytes = fread(buffer, 1, size, file);
	if (read_bytes != size) {
		ERROR("_load_acl_file: Failed to read full acl file: %s!\n", path);

		if (buffer != NULL) {
			free(buffer);
			buffer = NULL;
		}

		fclose(file);

		return -1;
	}
}

static int _load_user_acls(struct orange_user * user, const char * directory, const char * acl_name) {
	if (user == NULL || directory == NULL || acl_name == NULL) {
		ERROR("_load_user_acls: Param is null!\n");
		return -1;
	}

	char glob_path[PATH_MAX + 1];
	if (strlen(directory) + strlen(acl_name) + 5 > sizeof(glob_path)) {
		ERROR("_load_user_acls: Glob path too long for buffer!\n");
		return -1;
	}

	const int snprintf_ret = snprintf(glob_path, sizeof(glob_path), "%s/%s.acl", directory, acl_name);
	if (snprintf_ret < 0 || snprintf_ret >= sizeof(glob_path)) {
		ERROR("_load_user_acls: Failed to format acl path!\n");
		return -1;
	}

	glob_t glob_result = { 0 };
	if (glob(glob_path, 0, NULL, &glob_result) != 0) {
		ERROR("_load_user_acls: Failed to glob for acls!\n");
		return -1;
	}

	for (size_t i = 0; i < glob_result.gl_pathc; ++i) {
		const char * acl_path = glob_result.gl_pathv[i];
		if (acl_path == NULL) {
			ERROR("_load_user_acls: Globed path is null!\n");

			globfree(&glob_result);

			return -1;
		}


	}

	return 0;
}*/

int orange_user_new(struct orange_string * username, struct orange_user * self) {
	if (username == NULL || self == NULL) {
		ERROR("orange_user_new: Param was null!\n");
		return -1;
	}

	self->username = username;

	if (self->username == NULL) {
		ERROR("orange_user_new: self->username is null!\n");
		return -1;
	}

	avl_init(&self->acl_lists, avl_strcmp, false, NULL);

	pthread_mutex_init(&self->lock, NULL);

	return 0;
}

int orange_user_delete(struct orange_user * self) {
	if (self == NULL) {
		ERROR("orange_user_delete: Self is null!\n");
		return -1;
	}

	struct orange_user_acl * acl;
	struct orange_user_acl * nacl;
    avl_remove_all_elements(&self->acl_lists, acl, avl, nacl) {
    	if (acl != NULL) {
    		free(acl);
    	}
    }


	pthread_mutex_destroy(&self->lock);

	return 0;
}

int orange_user_add_acl(struct orange_user * self, const char * acl) {
	pthread_mutex_lock(&self->lock);

	char * name = NULL;
	struct orange_user_acl * node = calloc_a(sizeof(struct orange_user_acl), &name, (strlen(acl) + 1));

	if (node == NULL) {
		ERROR("orange_user_add_acl: Failed to allocate user acl node!\n");
		return -1;
	}

	node->avl.key = strcpy(name, acl);

	if (node->avl.key == NULL) {
		ERROR("orange_user_add_acl: strcopy of acl returned null!\n");
		return -1;
	}

	avl_insert(&self->acl_lists, &node->avl);

	pthread_mutex_unlock(&self->lock);

	return 0;
}


