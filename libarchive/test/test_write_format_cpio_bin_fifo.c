/*-
 * Copyright (c) 2026 GuguguYun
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
 * The binary cpio formats can't store a fifo or a socket, and PWB can't
 * store a symlink. Such an entry must be skipped (ARCHIVE_FAILED) like
 * any other entry a format can't represent: returning ARCHIVE_FATAL made
 * bsdtar stop, so the rest of the tree was missing and the archive ended
 * in the middle of the previous file's data.
 */
static void
add_entry(struct archive *a, const char *name, int type, int expected)
{
	struct archive_entry *ae;

	assert((ae = archive_entry_new()) != NULL);
	archive_entry_copy_pathname(ae, name);
	archive_entry_set_mode(ae, type | 0644);
	if (type == AE_IFLNK)
		archive_entry_copy_symlink(ae, "file1");
	archive_entry_set_size(ae, type == AE_IFREG ? 5 : 0);
	assertEqualIntA(a, expected, archive_write_header(a, ae));
	archive_entry_free(ae);
	if (expected == ARCHIVE_OK && type == AE_IFREG)
		assertEqualIntA(a, 5, archive_write_data(a, "12345", 5));
}

static void
test_format(int (*set_format)(struct archive *), int pwb)
{
	struct archive *a;
	struct archive_entry *ae;
	char buff[4096];
	char data[5];
	size_t used;

	assert((a = archive_write_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, set_format(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_write_add_filter_none(a));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_write_open_memory(a, buff, sizeof(buff), &used));

	add_entry(a, "file1", AE_IFREG, ARCHIVE_OK);
	add_entry(a, "fifo", AE_IFIFO, ARCHIVE_FAILED);
	add_entry(a, "socket", AE_IFSOCK, ARCHIVE_FAILED);
	add_entry(a, "symlink", AE_IFLNK, pwb ? ARCHIVE_FAILED : ARCHIVE_OK);
	add_entry(a, "file2", AE_IFREG, ARCHIVE_OK);

	assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));

	/* Everything after the skipped entries is there, with its data. */
	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_all(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_open_memory(a, buff, used));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualString("file1", archive_entry_pathname(ae));
	assertEqualIntA(a, 5, archive_read_data(a, data, sizeof(data)));
	assertEqualMem(data, "12345", 5);
	if (!pwb) {
		assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
		assertEqualString("symlink", archive_entry_pathname(ae));
		assertEqualString("file1", archive_entry_symlink(ae));
	}
	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualString("file2", archive_entry_pathname(ae));
	assertEqualIntA(a, 5, archive_read_data(a, data, sizeof(data)));
	assertEqualMem(data, "12345", 5);
	assertEqualIntA(a, ARCHIVE_EOF, archive_read_next_header(a, &ae));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_close(a));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
}

DEFINE_TEST(test_write_format_cpio_bin_fifo)
{
	test_format(archive_write_set_format_cpio_bin, 0);
	test_format(archive_write_set_format_cpio_pwb, 1);
}
