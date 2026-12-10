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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fnmatch.h>
#include <pthread.h>
#include <sys/types.h>

#include "utils/utype/list.h"
#include "utils/utype/utils.h"

#include "blobpack/orange_blob.h"

#include "orange_acl.h"
#include "orange_session.h"

#include "utils/string.h"
#include "utils/internal.h"

struct orange_session_data {
	struct avl_node avl;
	struct orange_blob_field * attr;
};

int orange_session_init(struct orange_user * user, const uint64_t timeout_s, struct orange_session * self, const struct orange_string * sid) {
	if (user == NULL || self == NULL || sid == NULL) {
		ERROR("Param is null!\n");
		return -1;
	}

	self->user = user;
	memcpy(&self->sid, sid, sizeof(struct orange_string));

	self->expires_at = (uint64_t)(time(NULL)) + timeout_s;
	self->timeout = timeout_s;

	pthread_mutex_init(&self->lock, NULL);

	return 0;
}

void orange_session_free(struct orange_session * self) {
	if (self == NULL) {
		return;
	}

	free(self->sid.ptr);
	self->sid.ptr = NULL;

	pthread_mutex_destroy(&self->lock);
}

int orange_session_access(struct orange_session * self, const char * scope, const char * object_name, const char * method_name, const char * permissions_required, bool * result) {
	if (self == NULL || scope == NULL || object_name == NULL || method_name == NULL || permissions_required == NULL || result == NULL) {
		ERROR("Param is null!\n");
		return -1;
	}

	const size_t permissions_required_length = strlen(permissions_required);
	if (permissions_required_length == 0) {
		ERROR("Length of required permissions list is 0!\n");
		return -1;
	}

	pthread_mutex_lock(&self->lock);
	pthread_mutex_lock(&self->user->lock);

	self->expires_at = (uint64_t)(time(NULL)) + self->timeout;

	struct orange_acl * acl = NULL;
	struct orange_acl_scope * acl_scope = NULL;

	acl_scope = avl_find_element(&self->user->acl_scopes, scope, acl_scope, avl);

	if (acl_scope == NULL) {
		ERROR("Failed to find acl scope '%s'!\n", scope);
		goto error;
	}

	uint8_t * matching_permissions = calloc(permissions_required_length, sizeof(uint8_t));

	if (matching_permissions == NULL) {
		ERROR("Failed to allocate memory on heap for matching permissions list!\n");
		goto error;
	}

	memset(matching_permissions, 0x00, permissions_required_length);

	uh_foreach_matching_acl(acl, &acl_scope->acls, object_name, method_name) {
		const size_t acl_permissions_length = strlen(acl->perms);

		if (acl_permissions_length == 0) {
			ERROR("acl permissions list length for method %s from object %s is 0!\n", method_name, object_name);
			continue;
		}

		for (size_t required_permission_index = 0; required_permission_index < permissions_required_length; ++required_permission_index) {
			for (size_t acl_permission_index = 0; acl_permission_index < acl_permissions_length; ++acl_permission_index) {
				if (permissions_required[required_permission_index] == acl->perms[acl_permission_index]) {
					matching_permissions[required_permission_index] = 0x01;
					break;
				}
			}
		}
	}

	for (size_t required_permission_index = 0; required_permission_index < permissions_required_length; ++required_permission_index) {
		if (matching_permissions[required_permission_index] == 0x00) {
			free(matching_permissions);
			*result = false;
			goto success;
		}
	}

	free(matching_permissions);

	*result = true;

success:
	pthread_mutex_unlock(&self->user->lock);
	pthread_mutex_unlock(&self->lock);
	return 0;
error:
	pthread_mutex_unlock(&self->user->lock);
	pthread_mutex_unlock(&self->lock);
	return -1;
}

int orange_session_expired(struct orange_session * self, bool * result) {
	if (self == NULL || result == NULL) {
		ERROR("Param is null!\n");
		return -1;
	}

	pthread_mutex_lock(&self->lock);

	const uint64_t current_timestamp = (uint64_t)(time(NULL));
	*result = current_timestamp >= self->expires_at;

	pthread_mutex_unlock(&self->lock);

	return 0;
}

int orange_session_to_blob(struct orange_session * self, struct orange_blob * buf) {
	if (self == NULL || buf == NULL) {
		ERROR("Param is null!\n");
		return -1;
	}

	pthread_mutex_lock(&self->lock);
	pthread_mutex_lock(&self->user->lock);

	orange_blob_reset(buf);
	const orange_blob_offset_t table = orange_blob_open_table(buf);

	struct orange_acl_scope * acl_scope = NULL;
	struct orange_acl_scope * temp_acl_scope = NULL;

    avl_for_each_element_safe(&self->user->acl_scopes, acl_scope, avl, temp_acl_scope) {
    	if (acl_scope == NULL || acl_scope->avl.key == NULL) {
    		ERROR("acl scope is null!\n");
    		continue;
    	}

		orange_blob_put_string(buf, acl_scope->avl.key);
		const orange_blob_offset_t scope_table = orange_blob_open_table(buf);

    	struct orange_acl * acl = NULL;
    	struct orange_acl * temp_acl = NULL;

        avl_for_each_element(&acl_scope->acls, acl, avl){
        	if (acl == NULL || acl->object == NULL || acl->function == NULL || acl->perms == NULL) {
        		ERROR("acl in scope %s is null!\n", acl_scope->avl.key);
        		continue;
        	}

			orange_blob_put_string(buf, acl->avl.key);
			const orange_blob_offset_t acl_table = orange_blob_open_table(buf);

			orange_blob_put_string(buf, "object");
			orange_blob_put_string(buf, acl->object);
			orange_blob_put_string(buf, "method");
			orange_blob_put_string(buf, acl->function);
			orange_blob_put_string(buf, "perms");
			orange_blob_put_string(buf, acl->perms);

			orange_blob_close_table(buf, acl_table);
		}

		orange_blob_close_table(buf, scope_table);
    }

	orange_blob_close_table(buf, table);

	pthread_mutex_unlock(&self->user->lock);
	pthread_mutex_unlock(&self->lock);

	return 0;
}

