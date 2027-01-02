/*-
 * Copyright (c) 2026
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in
 *    the documentation and/or other materials provided with the
 *    distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR(S) ``AS IS'' AND ANY EXPRESS
 * OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR(S) BE LIABLE FOR ANY
 * DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE
 * GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER
 * IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
 * OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN
 * IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */
#include "test.h"

/*
 * Malformed cpio headers with maximum/overflowing numeric fields must be
 * rejected cleanly without producing negative sizes or reading out of bounds.
 * Each case uses a valid (non-TRAILER) filename plus the required padding so
 * that header parsing reaches the filesize arithmetic under test.
 */
static void
check_header(const void *buf, size_t size, int expected_result,
    int64_t expected_size, const char *expected_error)
{
	struct archive *a;
	struct archive_entry *ae;
	int r;

	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_cpio(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_open_memory(a, buf, size));
	r = archive_read_next_header(a, &ae);
	if (expected_result == ARCHIVE_FATAL) {
		assertEqualInt(r, ARCHIVE_FATAL);
		if (expected_error != NULL) {
			assert(archive_error_string(a) != NULL);
			assert(strstr(archive_error_string(a), expected_error) != NULL);
		}
	} else {
		assertEqualInt(r, expected_result);
		assertEqualInt(archive_entry_size(ae), expected_size);
	}
	assertEqualIntA(a, ARCHIVE_OK, archive_read_close(a));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
}

DEFINE_TEST(test_read_format_cpio_integer_overflow)
{
	unsigned char buf[116 + 12 + 4];

	/* 1. SVR4 newc (110-byte header): maximum 32-bit filesize
	 * 0xffffffff fits in int64_t; name is 12 bytes with 2 bytes of
	 * 4-byte alignment padding, so filesize parsing is reached. */
	memset(buf, 0, sizeof(buf));
	memcpy(buf, "070701", 6);
	memset(buf + 6, '0', 8 * 13);
	memcpy(buf + 14, "00000644", 8); /* mode */
	memset(buf + 54, 'f', 8); /* filesize = 0xffffffff */
	memcpy(buf + 94, "0000000c", 8); /* namesize = 12 */
	memcpy(buf + 110, "testfile123", 11);
	buf[121] = 0;
	check_header(buf, 110 + 12 + 2, ARCHIVE_OK, 0xffffffffLL, NULL);

	/* 2. SWUpdate 64-bit size: filesize = 0xffffffff,
	 * rdevmajor (high 32 bits) = 0xffffffff -> 0xffffffffffffffff,
	 * which exceeds INT64_MAX - 3 and must be rejected. */
	memset(buf + 78, 'f', 8); /* rdevmajor = 0xffffffff */
	memcpy(buf, "070704", 6);
	check_header(buf, 110 + 12 + 2, ARCHIVE_FATAL, 0,
	    "cpio archive has invalid file size");

	/* 3. afio large ASCII header (116 bytes) with 16-hex-digit
	 * filesize = UINT64_MAX, which must be rejected rather than
	 * wrapped into a negative int64_t. */
	memset(buf, 0, sizeof(buf));
	memcpy(buf, "070727", 6);
	memset(buf + 6, '0', 24);
	memset(buf + 14, 'f', 16); /* ino */
	buf[30] = 'm';
	memcpy(buf + 31, "100644", 6);
	memset(buf + 37, '0', 32);
	memset(buf + 53, '0', 8);
	memset(buf + 61, '0', 8);
	memset(buf + 69, '0', 16);
	buf[85] = 'n';
	memcpy(buf + 86, "000c", 4); /* namesize = 12 */
	memcpy(buf + 90, "00000000", 8);
	buf[98] = 's';
	memset(buf + 99, 'f', 16); /* filesize = UINT64_MAX */
	buf[115] = ':';
	memcpy(buf + 116, "testfile123", 11);
	buf[127] = 0;
	check_header(buf, 116 + 12, ARCHIVE_FATAL, 0, "Nonsensical file size");

	/* 4. POSIX odc (76-byte header): namesize at offset 59 (6 octal
	 * digits), filesize at offset 65 (11 octal digits).  The maximum
	 * 33-bit octal filesize 0o77777777777 = 8589934591 must decode
	 * as a positive size. */
	memset(buf, 0, sizeof(buf));
	memcpy(buf, "070707", 6);
	memset(buf + 6, '7', 53); /* dev..mtime */
	memcpy(buf + 59, "000014", 6); /* namesize = 12 (octal) */
	memcpy(buf + 65, "77777777777", 11); /* filesize = 8589934591 */
	memcpy(buf + 76, "testfile123", 11);
	buf[87] = 0;
	check_header(buf, 76 + 12, ARCHIVE_OK, INT64_C(8589934591), NULL);
}
