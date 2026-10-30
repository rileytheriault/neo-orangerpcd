/*
	JUCI Backend Server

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

	REWRITTEN BY: Riley J. Theriault (she/her)
	EMAIL: rileyjtheriault@gmail.com
*/

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>

#include <utype/utils.h>
#include "../blobpack/blobpack.h"
#include <utype/avl-cmp.h>
#include <utype/list.h>
#include <fnmatch.h>
#include <glob.h>
#include <limits.h>
#include <ctype.h>
#include <crypt.h>

#ifdef HAVE_SHADOW
#include <shadow.h>
#else 
#include <sys/types.h>
#include <pwd.h>
#endif


#include "../utils/internal.h"
#include "../utils/util.h"

#include "orange_session.h"

struct orange_session_data {
	struct avl_node avl;
	struct blob_field * attr;
};

struct orange_session_acl_scope {
	struct avl_node avl;
	struct avl_tree acls;
};

struct orange_session_acl {
	struct avl_node avl;
	const char * object;
	const char * function;
	char * perms;
	int sort_len;
};

static int _generate_sid(struct orange_sid * sid) {
	unsigned char buf[16] = { 0 };

	if (sid == NULL) {
		ERROR("_generate_sid: Session ID param is null!\n");
		return -1;
	}

	FILE * urandom = fopen("/dev/urandom", "r");
	if (urandom == NULL) {
		ERROR("_generate_sid: Failed to open /dev/urandom!\n");
		return -1;
	}

	const int ret = fread(buf, 1, sizeof(buf), urandom);
	fclose(urandom);

	if (ret < 0) {
		ERROR("_generate_sid: fread returned a status code of %u\n", ret);
		return ret;
	}

	for (uint32_t i = 0; i < sizeof(buf); ++i) {
		snprintf(&sid->hash[i * 2], 3, "%02x", buf[i]);
	}

	return 0;
}

int orange_session_new(struct orange_user * user, const uint64_t timeout_s, struct orange_session ** out) {
	if (user == NULL || out == NULL) {
		ERROR("orange_session_new: Param is null!\n");
		return -1;
	}

	struct orange_session * self = calloc(1, sizeof(struct orange_session));

	if (self == NULL) {
		ERROR("orange_session_new: Failed to allocate new orange_session!\n");
		return -1;
	}

	if (_generate_sid(&self->sid) != 0) {
		ERROR("orange_session_new: Failed to generate session ID!\n");

		if (self != NULL) {
			free(self);
		}

		return -1;
	}

	self->avl.key = self->sid.hash; 

	avl_init(&self->acl_scopes, avl_strcmp, false, NULL);
	avl_init(&self->data, avl_strcmp, false, NULL);

	self->user = user;

	timespec_from_now_us(&self->ts_expired, timeout_s * 1000000UL); 
	self->timeout_s = timeout_s;

	pthread_mutex_init(&self->lock, NULL);

	*out = self;

	return 0;
}

int orange_session_delete(struct orange_session ** _self) {
	if (_self == NULL || *_self == NULL) {
		ERROR("orange_session_delete: Self is null!\n");
		return -1;
	}

	struct orange_session * self = *_self;

	struct orange_session_acl * acl = NULL;
	struct orange_session_acl * nacl = NULL;

    struct orange_session_acl_scope * acl_scope = NULL;
	struct orange_session_acl_scope * nacl_scope = NULL;

    struct orange_session_data * data = NULL;
	struct orange_session_data * ndata = NULL;

    avl_for_each_element_safe(&self->acl_scopes, acl_scope, avl, nacl_scope) {
    	if (acl_scope == NULL) {
    		ERROR("orange_session_delete: acl scope is null!\n");
    		continue;
    	}

        avl_remove_all_elements(&acl_scope->acls, acl, avl, nacl) {
	        if (acl != NULL) {
	        	free(acl);
	        }
        }

        avl_delete(&self->acl_scopes, &acl_scope->avl);

    	if (acl_scope != NULL) {
    		free(acl_scope);
    	}
    }

    avl_remove_all_elements(&self->data, data, avl, ndata) {
	    if (data != NULL) {
		    free(data);
	    }
    }

	pthread_mutex_destroy(&self->lock); 

	if (self != NULL) {
		free(self);
	}

	*_self = NULL;

	return 0;
}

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
            !fnmatch((_acl)->function, (_func), FNM_NOESCAPE))


int orange_session_grant(struct orange_session * self, const char * scope, const char * object_name, const char * method_name, const char * permissions) {
	if (self == NULL) {
		ERROR("orange_session_grant: Self is null!\n");
		return -1;
	}

	if (scope == NULL || object_name == NULL || method_name == NULL || permissions == NULL) {
		ERROR("orange_session_grant: Param is null!\n");
		return -1;
	}

	const size_t object_name_length = strlen(object_name);
	if (object_name_length == 0) {
		ERROR("orange_session_grant: Object name length is 0!\n");
		return -1;
	}

	const size_t method_name_length = strlen(method_name);
	if (method_name_length == 0) {
		ERROR("orange_session_grant: Method name length is 0\n");
		return -1;
	}

	const size_t permissions_length = strlen(permissions);
	if (permissions_length == 0) {
		ERROR("orange_session_grant: Permissions length is 0!\n");
		return -1;
	}

	const size_t id_length = strcspn(object_name, "*?[");

    struct orange_session_acl * acl = NULL;
    struct orange_session_acl_scope * acl_scope = NULL;

	char * new_scope = NULL;
	char * new_object_name = NULL;
	char * new_method_name = NULL;
	char * new_id = NULL;
	char * new_permissions = NULL;

	pthread_mutex_lock(&self->lock); 

    acl_scope = avl_find_element(&self->acl_scopes, scope, acl_scope, avl);

    if (acl_scope == NULL) {
        acl_scope = calloc_a(sizeof(*acl_scope), &new_scope, strlen(scope) + 1);
		
        if (acl_scope == NULL) {
        	ERROR("orange_session_grant: acl scope is null!\n");

			pthread_mutex_unlock(&self->lock);

            return -1;
		}

        acl_scope->avl.key = strcpy(new_scope, scope);

    	if (acl_scope->avl.key == NULL) {
    		ERROR("orange_session_grant: Failed to strcpy scope string!\n");

    		pthread_mutex_unlock(&self->lock);

    		return -1;
    	}

        avl_init(&acl_scope->acls, avl_strcmp, true, NULL);
        avl_insert(&self->acl_scopes, &acl_scope->avl);
    }

    const size_t id_len = strcspn(object_name, "*?[");

    acl = calloc_a(sizeof(struct orange_session_acl),
        &new_object_name, object_name_length + 1,
        &new_method_name, method_name_length + 1,
        &new_id, id_len + 1, 
		&new_permissions, permissions_length + 1);

    if (acl == NULL) {
    	ERROR("orange_session_grant: Failed to allocate acl!\n");

		pthread_mutex_unlock(&self->lock);

        return -1;
	}

    acl->object = strcpy(new_object_name, object_name);
    acl->function = strcpy(new_method_name, method_name);
	acl->perms = strcpy(new_permissions, permissions);
    acl->avl.key = strncpy(new_id, object_name, id_len);

	if (acl->object == NULL || acl->function == NULL || acl->perms == NULL || acl->avl.key == NULL ) {
		ERROR("orange_session_grant: strcpy returned null!\n");

		pthread_mutex_unlock(&self->lock);

		return -1;
	}

    avl_insert(&acl_scope->acls, &acl->avl);

	pthread_mutex_unlock(&self->lock);

    return 0;
}

//! New revoke marks permissions as '-' without actually deleting any nodes. 
int orange_session_revoke(struct orange_session * self, const char * scope, const char * object_name, const char * method_name, const char * permissions) {
	if (self == NULL) {
		ERROR("orange_session_revoke: Self is null!\n");
		return -1;
	}

	if (scope == NULL || object_name == NULL || method_name == NULL || permissions == NULL) {
		ERROR("orange_session_revoke: Param is null!\n");
		return -1;
	}

	const size_t permissions_len = strlen(permissions);
	if (permissions_len == 0) {
		ERROR("orange_session_revoke: Permissions length is null!\n");
		return -1;
	}

	struct orange_session_acl * acl = NULL;
	struct orange_session_acl_scope * acl_scope = NULL;

	pthread_mutex_lock(&self->lock); 

	acl_scope = avl_find_element(&self->acl_scopes, scope, acl_scope, avl);

	if (acl_scope == NULL) {
		ERROR("orange_session_access: Failed to find acl scope '%s'!\n", scope);

		pthread_mutex_unlock(&self->lock);

		return -1;
	}
	
	uh_foreach_matching_acl(acl, &acl_scope->acls, object_name, method_name) {
		const size_t acl_permissions_length = strlen(acl->perms);
		if (acl_permissions_length == 0) {
			ERROR("orange_session_revoke: acl permissions list length for method %s from object %s is 0!\n", method_name, object_name);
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

	pthread_mutex_unlock(&self->lock);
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

	struct orange_session_acl * acl = NULL;
	struct orange_session_acl_scope * acl_scope = NULL;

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

int orange_session_to_blob(struct orange_session * self, struct blob * buf) {
	if (self == NULL) {
		ERROR("orange_session_to_blob: Self is null!\n");
		return -1;
	}

	if (buf == NULL) {
		ERROR("orange_session_to_blob: Param is null!\n");
		return -1;
	}

	struct orange_session_acl * acl = NULL;
    struct orange_session_acl_scope * acl_scope = NULL;

	pthread_mutex_lock(&self->lock); 

	blob_reset(buf); 
	const blob_offset_t table = blob_open_table(buf);

    avl_for_each_element(&self->acl_scopes, acl_scope, avl) {
    	if (acl_scope == NULL || acl_scope->avl.key == NULL) {
    		ERROR("orange_session_to_blob: acl scope is null!\n");
    		continue;
    	}

		blob_put_string(buf, acl_scope->avl.key); 
		const blob_offset_t scope_table = blob_open_table(buf);

        avl_for_each_element(&acl_scope->acls, acl, avl){
        	if (acl == NULL || acl->object == NULL || acl->function == NULL || acl->perms == NULL) {
        		ERROR("orange_session_to_blob: acl in scope %s is null!\n", acl_scope->avl.key);
        		continue;
        	}

			blob_put_string(buf, acl->avl.key); 
			const blob_offset_t acl_table = blob_open_table(buf);

			blob_put_string(buf, "object"); 
			blob_put_string(buf, acl->object); 	
			blob_put_string(buf, "method"); 
			blob_put_string(buf, acl->function); 	
			blob_put_string(buf, "perms"); 
			blob_put_string(buf, acl->perms);

			blob_close_table(buf, acl_table);
		}

		blob_close_table(buf, scope_table);
    }

	blob_close_table(buf, table);

	pthread_mutex_unlock(&self->lock);

	return 0;
}

