/*-
 * Copyright (c) 2026 mizuki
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
 * A zisofs file ending in empty blocks used to come back short.
 * An empty block is 32 KiB of zeros and takes no space in the
 * image, so once the compressed data ran out the reader returned
 * EOF even though blocks were still owed.  Only the first 32 KiB
 * of the file below came back, with no error.
 */
DEFINE_TEST(test_read_format_iso_zisofs_trailing_empty)
{
	const size_t bufsize = 1024 * 1024;
	const size_t datasize = 3 * 32768;
	struct archive *a;
	struct archive_entry *ae;
	unsigned char *buff, *data, *back;
	size_t used, total = 0;
	la_ssize_t r;

	assert((buff = malloc(bufsize)) != NULL);
	assert((data = malloc(datasize)) != NULL);
	assert((back = malloc(datasize)) != NULL);
	memset(data, 'A', 32768);
	memset(data + 32768, 0, datasize - 32768);

	assert((a = archive_write_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_write_set_format_iso9660(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_write_add_filter_none(a));
	if (archive_write_set_option(a, NULL, "zisofs", "1") != ARCHIVE_OK) {
		skipping("zisofs option not supported on this platform");
		assertEqualInt(ARCHIVE_OK, archive_write_free(a));
		goto done;
	}
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_write_open_memory(a, buff, bufsize, &used));
	assert((ae = archive_entry_new()) != NULL);
	archive_entry_copy_pathname(ae, "file");
	archive_entry_set_mode(ae, AE_IFREG | 0644);
	archive_entry_set_size(ae, datasize);
	assertEqualIntA(a, ARCHIVE_OK, archive_write_header(a, ae));
	assertEqualIntA(a, datasize, archive_write_data(a, data, datasize));
	archive_entry_free(ae);
	assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));

	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_iso9660(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_open_memory(a, buff, used));
	do {
		assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	} while (strcmp(archive_entry_pathname(ae), "file") != 0);
	assertEqualInt(datasize, archive_entry_size(ae));
	while ((r = archive_read_data(a, back + total,
	    datasize - total)) > 0)
		total += r;
	assertEqualInt(0, r);
	assertEqualInt(datasize, total);
	assert(memcmp(data, back, datasize) == 0);
	archive_read_free(a);
done:
	free(back);
	free(data);
	free(buff);
}
