/*
 * Copyright (c) 2011, Joerg Sonnenberger
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR(S) ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR(S) BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
 * NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include "test.h"

/*
 * A /set line with far more distinct keys than there are mtree
 * keywords must be rejected instead of copying the whole list
 * into every following entry.  A single unrecognized key is
 * still only a warning.
 */
DEFINE_TEST(test_read_format_mtree_many_options)
{
	struct archive_entry *ae;
	struct archive *a;
	char *buf, *p;
	int i, r;

	buf = malloc(8192);
	assert(buf != NULL);
	p = buf;
	p += sprintf(p, "#mtree\n/set");
	for (i = 0; i < 200; i++)
		p += sprintf(p, " k%03d=1", i);
	p += sprintf(p, "\nfile type=file\n");

	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_mtree(a));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_open_memory(a, buf, p - buf));
	r = archive_read_next_header(a, &ae);
	assert(r < ARCHIVE_WARN);
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));

	p = buf;
	p += sprintf(p, "#mtree\n/set unknown=1\nfile type=file\n");
	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_mtree(a));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_open_memory(a, buf, p - buf));
	r = archive_read_next_header(a, &ae);
	assert(r == ARCHIVE_OK || r == ARCHIVE_WARN);
	assertEqualString(archive_entry_pathname(ae), "file");
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));

	/* Setting the same key again replaces the old value, so
	 * repeated /set lines for later groups still work. */
	p = buf;
	p += sprintf(p, "#mtree\n");
	for (i = 0; i < 100; i++)
		p += sprintf(p, "/set type=file\n");
	p += sprintf(p, "file\n");
	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_support_format_mtree(a));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_open_memory(a, buf, p - buf));
	r = archive_read_next_header(a, &ae);
	assert(r == ARCHIVE_OK || r == ARCHIVE_WARN);
	assertEqualString(archive_entry_pathname(ae), "file");
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
	free(buf);
}
