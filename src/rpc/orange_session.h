/** :ms-top-comment
*
* REWRITTEN BY: Riley J. Theriault (she/her) in 2026
* EMAIL: rileyjtheriault@gmail.com
*
*          Copyright (C) 2014-2019 Martin Schröder. All rights reserved.
*
* Permission is hereby granted, free of charge, to any person obtaining a copy of
* this software and associated documentation files (the "Software"), to deal in
* the Software without restriction, including without limitation the rights to
* use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
* the Software, and to permit persons to whom the Software is furnished to do so,
* subject to the following conditions:
*
* The above copyright notice and this text, in full, shall be included in all
* copies or substantial portions of the Software.
*
* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
* IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
* FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
* COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
* IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
* CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
**/

#ifndef ORANGERPCD_ORANGE_SESSION_H
#define ORANGERPCD_ORANGE_SESSION_H

// ReSharper disable once CppUnusedIncludeDirective
#include <pthread.h>

#include "orange.h"
#include "orange_user.h"

#include "utils/string.h"
#include "blobpack/orange_blob.h"

struct orange_session {
	struct orange_string sid;

	uint64_t expires_at;
	uint64_t timeout;

	pthread_mutex_t lock;
	pthread_cond_t deref_signal;
	size_t refs;

	struct orange * ctx;
	struct orange_user /* nullable */ * user;
	struct orange_group /* nullable */ * group;
};

int orange_session_init(struct orange_session * self, struct orange_user /* nullable */ * user,
						struct orange_group * /* nullable */ group, struct orange * ctx,
						uint64_t timeout_s, const struct orange_string /* nullable */ * sid);
void orange_session_free(struct orange_session * self);

void orange_session_inc_refs(struct orange_session * self);
void orange_session_dec_refs(struct orange_session * self);

int orange_session_access(struct orange_session * self, const char * scope, const char * object,
						  const char * method, const char * permissions, bool * result);

bool orange_session_expired(struct orange_session * self);
void orange_session_to_blob(struct orange_session * self, struct orange_blob * blob);

#endif