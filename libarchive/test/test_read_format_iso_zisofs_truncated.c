/*-
 * Copyright (c) 2026 OneCircuitForge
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

static uint32_t
le32(const unsigned char *p)
{
	return ((uint32_t)p[0] | ((uint32_t)p[1] << 8) |
	    ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24));
}

static void
set_le32(unsigned char *p, uint32_t v)
{
	p[0] = v & 0xff;
	p[1] = (v >> 8) & 0xff;
	p[2] = (v >> 16) & 0xff;
	p[3] = (v >> 24) & 0xff;
}

/*
 * A zisofs block whose compressed bytes end before its zlib stream
 * does must be reported as an error.  It used to be returned short,
 * with no error, so extraction silently produced a truncated file.
 *
 * The image is made with the zisofs writer, then the single block
 * and the file are both cut in half.
 */
DEFINE_TEST(test_read_format_iso_zisofs_truncated)
{
	static const unsigned char zisofs_magic[8] = {
	    0x37, 0xE4, 0x53, 0x96, 0xC9, 0xDB, 0xD6, 0x07
	};
	const size_t bufsize = 1024 * 1024;
	const size_t datasize = 32768;
	struct archive *a;
	struct archive_entry *ae;
	unsigned char *buff, *data, *hdr = NULL, *back;
	size_t used, i, total = 0;
	uint32_t seed = 1, p0, p1, cut;
	int records = 0;
	la_ssize_t r;

	assert((buff = malloc(bufsize)) != NULL);
	assert((data = malloc(datasize)) != NULL);
	assert((back = malloc(datasize)) != NULL);
	for (i = 0; i < datasize; i++) {
		seed = seed * 1103515245 + 12345;
		data[i] = 'a' + ((seed >> 16) & 0x0f);
	}

	/* Write a one-file zisofs image. */
	assert((a = archive_write_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_write_set_format_iso9660(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_write_add_filter_none(a));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_write_set_option(a, NULL, "zisofs", "1"));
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

	/* Find the zisofs header and shorten the only block. */
	for (i = 0; i + 24 <= used; i++) {
		if (memcmp(buff + i, zisofs_magic, 8) == 0) {
			hdr = buff + i;
			break;
		}
	}
	if (!assert(hdr != NULL))
		goto done;
	assertEqualInt(15, hdr[13]);	/* 32 KiB blocks: one block */
	p0 = le32(hdr + 16);
	p1 = le32(hdr + 20);
	assert(p1 > p0 + 64);
	cut = (p1 - p0) / 2;
	set_le32(hdr + 20, p1 - cut);
	/*
	 * The last pointer is also the file's stored size.  Shrink the
	 * size in the directory records the same way, so the file ends
	 * where the cut block ends, as it does in a real damaged image.
	 */
	for (i = 0; i + 8 <= used; i++) {
		if (le32(buff + i) == p1 && buff[i + 4] == (p1 >> 24) &&
		    buff[i + 5] == ((p1 >> 16) & 0xff) &&
		    buff[i + 6] == ((p1 >> 8) & 0xff) &&
		    buff[i + 7] == (p1 & 0xff)) {
			set_le32(buff + i, p1 - cut);
			buff[i + 4] = ((p1 - cut) >> 24) & 0xff;
			buff[i + 5] = ((p1 - cut) >> 16) & 0xff;
			buff[i + 6] = ((p1 - cut) >> 8) & 0xff;
			buff[i + 7] = (p1 - cut) & 0xff;
			records++;
		}
	}
	assert(records > 0);

	/* Reading it back must fail, not return short data. */
	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_iso9660(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_open_memory(a, buff, used));
	do {
		assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	} while (strcmp(archive_entry_pathname(ae), "file") != 0);
	while ((r = archive_read_data(a, back + total,
	    datasize - total)) > 0)
		total += r;
	assertEqualInt(ARCHIVE_FATAL, r);
	assert(total < datasize);
	archive_read_free(a);
done:
	free(back);
	free(data);
	free(buff);
}
