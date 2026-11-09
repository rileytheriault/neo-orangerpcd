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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fnmatch.h>
#include <pthread.h>
#include <sys/types.h>

#include <utype/list.h>
#include <utype/utils.h>
#include <utype/avl-cmp.h>
#include "../blobpack/blobpack.h"

#include "orange_acl.h"
#include "orange_session.h"

#include "../utils/util.h"
#include "../utils/string.h"
#include "../utils/internal.h"

struct orange_session_data {
	struct avl_node avl;
	struct orange_blob_field * attr;
};

int orange_session_generate_sid(const struct orange_string * sid, const size_t sid_buf_size) {
	unsigned char buf[32] = { 0 };

	if (sid == NULL || sid->ptr == NULL) {
		ERROR("_generate_sid: Session ID param is null!\n");
		return -1;
	}

	if (sid_buf_size <= sizeof(buf) * 2) {
		ERROR("_generate_sid: Session ID buffer too small!\n");
		return -1;
	}

	FILE * urandom = fopen("/dev/urandom", "r");
	if (urandom == NULL) {
		ERROR("_generate_sid: Failed to open /dev/urandom!\n");
		return -1;
	}

	const int ret = fread(buf, 1, sizeof(buf), urandom);
	fclose(urandom);

	if (ret != sizeof(buf)) {
		ERROR("_generate_sid: fread returned error: %u\n", ret);
		return ret;
	}

	for (uint32_t i = 0; i < sizeof(buf); ++i) {
		snprintf(&sid->ptr[i * 2], 3, "%02x", buf[i]);
	}

	return 0;
}

int orange_session_new(struct orange_user * user, const uint64_t timeout_s, struct orange_session * self, const struct orange_string * sid) {
	if (user == NULL || self == NULL || sid == NULL) {
		ERROR("orange_session_new: Param is null!\n");
		return -1;
	}

	memcpy(&self->acl_scopes, &user->acl_scopes, sizeof(struct avl_tree));
	avl_init(&self->data, avl_strcmp, false, NULL);

	self->user = user;
	memcpy(&self->sid, sid, sizeof(struct orange_string));

	timespec_from_now_us(&self->ts_expired, timeout_s * 1000000UL); 
	self->timeout_s = timeout_s;

	pthread_mutex_init(&self->lock, NULL);

	return 0;
}

int orange_session_delete(struct orange_session * self) {
	if (self == NULL) {
		ERROR("orange_session_delete: Self is null!\n");
		return -1;
	}

    struct orange_session_data * data = NULL;
	struct orange_session_data * ndata = NULL;

    avl_remove_all_elements(&self->data, data, avl, ndata) {
	    if (data != NULL) {
		    free(data);
	    }
    }

	if (self->sid.ptr != NULL) {
		free(self->sid.ptr);
		self->sid.ptr = NULL;
	}

	pthread_mutex_destroy(&self->lock);

	return 0;
}

int orange_session_access(struct orange_session * self, const char * scope, const char * object_name, const char * method_name, const char * permissions_required, bool * result) {
	if (self == NULL) {
		ERROR("orange_session_access: Self is null!\n");
		return -1;
	}

	if (scope == NULL || object_name == NULL || method_name == NULL || permissions_required == NULL || result == NULL) {
		ERROR("orange_session_access: Param is null!\n");
		return -1;
	}

	const size_t permissions_required_length = strlen(permissions_required);
	if (permissions_required_length == 0) {
		ERROR("orange_session_access: Length of required permissions list is 0!\n");
		return -1;
	}

	pthread_mutex_lock(&self->lock);

	// update the timeout
	timespec_from_now_us(&self->ts_expired, self->timeout_s * 1000000ull);

	struct orange_acl * acl = NULL;
	struct orange_acl_scope * acl_scope = NULL;

	acl_scope = avl_find_element(&self->acl_scopes, scope, acl_scope, avl);

	if (acl_scope == NULL) {
		ERROR("orange_session_access: Failed to find acl scope '%s'!\n", scope);

		pthread_mutex_unlock(&self->lock);

		return -1;
	}

	uint8_t * matching_permissions = calloc(permissions_required_length, sizeof(uint8_t));

	if (matching_permissions == NULL) {
		ERROR("orange_session_access: Failed to allocate memory on heap for matching permissions list!\n");

		pthread_mutex_unlock(&self->lock);

		return -1;
	}

	memset(matching_permissions, 0x00, permissions_required_length);

	uh_foreach_matching_acl(acl, &acl_scope->acls, object_name, method_name) {
		const size_t acl_permissions_length = strlen(acl->perms);

		if (acl_permissions_length == 0) {
			ERROR("orange_session_access: acl permissions list length for method %s from object %s is 0!\n", method_name, object_name);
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
			if (matching_permissions != NULL) {
				free(matching_permissions);
			}

			*result = false;

			pthread_mutex_unlock(&self->lock);

			return 0;
		}
	}

	if (matching_permissions != NULL) {
		free(matching_permissions);
	}

	*result = true;
	
	pthread_mutex_unlock(&self->lock);

	return 0;
}

int orange_session_expired(struct orange_session * self, bool * result) {
	if (self == NULL) {
		ERROR("orange_session_expired: Self is null!\n");
		return -1;
	}

	if (result == NULL) {
		ERROR("orange_session_expired: Param is null!\n");
		return -1;
	}

	struct timespec ts_now; 
	timespec_now(&ts_now);

	pthread_mutex_lock(&self->lock);

	*result = timespec_before(&self->ts_expired, &ts_now);

	pthread_mutex_unlock(&self->lock);

	return 0;
}

int orange_session_to_blob(struct orange_session * self, struct orange_blob * buf) {
	if (self == NULL) {
		ERROR("orange_session_to_blob: Self is null!\n");
		return -1;
	}

	if (buf == NULL) {
		ERROR("orange_session_to_blob: Param is null!\n");
		return -1;
	}

	pthread_mutex_lock(&self->lock);

	orange_blob_reset(buf);
	const orange_blob_offset_t table = orange_blob_open_table(buf);

	struct orange_acl_scope * acl_scope = NULL;
	struct orange_acl_scope * temp_acl_scope = NULL;

    avl_for_each_element_safe(&self->acl_scopes, acl_scope, avl, temp_acl_scope) {
    	if (acl_scope == NULL || acl_scope->avl.key == NULL) {
    		ERROR("orange_session_to_blob: acl scope is null!\n");
    		continue;
    	}

		orange_blob_put_string(buf, acl_scope->avl.key);
		const orange_blob_offset_t scope_table = orange_blob_open_table(buf);

    	struct orange_acl * acl = NULL;
    	struct orange_acl * temp_acl = NULL;

        avl_for_each_element(&acl_scope->acls, acl, avl){
        	if (acl == NULL || acl->object == NULL || acl->function == NULL || acl->perms == NULL) {
        		ERROR("orange_session_to_blob: acl in scope %s is null!\n", acl_scope->avl.key);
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

	pthread_mutex_unlock(&self->lock);

	return 0;
}

