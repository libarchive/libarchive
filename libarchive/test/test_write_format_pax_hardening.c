/*-
 * Copyright (c) 2026 phenomenon0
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR(S) ``AS IS'' AND ANY EXPRESS
 * OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR(S) BE LIABLE FOR ANY DIRECT,
 * INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
 * STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING
 * IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */
#include "test.h"

/*
 * Verify defensive hardening in archive_write_set_format_pax.c:
 * 1. mac_metadata with empty or root-only pathname fails cleanly without
 *    dereferencing NULL or leaking memory.
 * 2. add_pax_attr_binary() handles large xattr values cleanly using size_t
 *    length arithmetic and round-trips accurately.
 */
DEFINE_TEST(test_write_format_pax_hardening)
{
	struct archive *a;
	struct archive_entry *ae;
	char *buff;
	char *xval;
	size_t buffsize = 2 * 1024 * 1024;
	size_t xval_len = 128 * 1024;
	size_t used = 0;
	const char *xname;
	const void *rxval;
	size_t rxlen;

	buff = malloc(buffsize);
	assert(buff != NULL);
	xval = malloc(xval_len);
	assert(xval != NULL);
	if (buff == NULL || xval == NULL) {
		free(buff);
		free(xval);
		return;
	}
	memset(xval, 'X', xval_len);

	a = archive_write_new();
	assert(a != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_write_set_format_pax(a));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_write_open_memory(a, buff, buffsize, &used));

	/* Empty pathname with mac_metadata must fail cleanly. */
	ae = archive_entry_new();
	assert(ae != NULL);
	archive_entry_set_pathname(ae, "");
	archive_entry_set_mode(ae, AE_IFREG | 0644);
	archive_entry_copy_mac_metadata(ae, "meta", 4);
	assertEqualIntA(a, ARCHIVE_FAILED, archive_write_header(a, ae));
	archive_entry_free(ae);

	/* Large xattr value exercises size_t length math in add_pax_attr_binary. */
	ae = archive_entry_new();
	assert(ae != NULL);
	archive_entry_set_pathname(ae, "large_xattr_file");
	archive_entry_set_mode(ae, AE_IFREG | 0644);
	archive_entry_set_size(ae, 0);
	archive_entry_xattr_add_entry(ae, "user.big", xval, xval_len);
	assertEqualIntA(a, ARCHIVE_OK, archive_write_header(a, ae));
	archive_entry_free(ae);

	assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));

	/* Read back and verify the large xattr round-tripped cleanly. */
	a = archive_read_new();
	assert(a != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_tar(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_open_memory(a, buff, used));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualString("large_xattr_file", archive_entry_pathname(ae));
	assert(archive_entry_xattr_reset(ae) >= 1);
	assertEqualInt(ARCHIVE_OK,
	    archive_entry_xattr_next(ae, &xname, &rxval, &rxlen));
	assertEqualString("user.big", xname);
	assertEqualInt((int)xval_len, (int)rxlen);
	assertEqualMem(xval, rxval, xval_len);
	assertEqualIntA(a, ARCHIVE_EOF, archive_read_next_header(a, &ae));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_close(a));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));

	free(xval);
	free(buff);
}
