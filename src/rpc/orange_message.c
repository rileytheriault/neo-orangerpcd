/** :ms-top-comment
*
* REWRITTEN BY: Riley J. Theriault (she/her)
* EMAIL: rileyjtheriault@gmail.com
*
* FILE ............... src/orange_message.c
* AUTHOR ............. Martin K. Schröder
* VERSION ............ Not tagged
* DATE ............... 2019-05-26
* GIT ................ https://github.com/mkschreder/orangerpcd
* WEBSITE ............ http://swedishembedded.com
* LICENSE ............ Swedish Embedded Open Source License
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

#include "orange_message.h"

#include "../utils/internal.h"

int orange_message_new(struct orange_message ** out) {
	if (out == NULL) {
		ERROR("orange_message_new: Param was null!\n");
		return -1;
	}

	struct orange_message * self = calloc(1, sizeof(struct orange_message));

	if (self == NULL) {
		ERROR("orange_message_new: Failed to allocate new orange_message!\n");
		return -1;
	}

	if (orange_blob_init(&self->buf, NULL, 0) != 0) {
		ERROR("orange_message_new: Blob init failed!\n");
		return -1;
	}

	INIT_LIST_HEAD(&self->list);

	*out = self;

	return 0;
}

int orange_message_clone(const struct orange_message * in, struct orange_message ** out) {
	if (in == NULL || out == NULL || in->buf.buf == NULL) {
		ERROR("orange_message_new: Param was null!\n");
		return -1;
	}

	struct orange_message * self = calloc(1, sizeof(struct orange_message));

	if (self == NULL) {
		ERROR("orange_message_new: Failed to allocate new orange_message!\n");
		return -1;
	}

	orange_blob_init(&self->buf, in->buf.buf, in->buf.memlen);
	INIT_LIST_HEAD(&self->list);
	self->peer = in->peer;

	*out = self;

	return 0;
}

int orange_message_delete(struct orange_message ** self) {
	if (self == NULL || *self == NULL) {
		ERROR("orange_message_delete: Cannot free orange_message because self is null!\n");
		return -1;
	}

	if ((*self)->buf.buf != NULL) {
		orange_blob_free(&(*self)->buf);
		(*self)->buf.buf = NULL;
	} else {
		ERROR("orange_message_delete: Could not free blob buffer because it is null!\n");
	}

	if (*self != NULL) {
		free(*self);
		*self = NULL;
	}

	return 0;
}
