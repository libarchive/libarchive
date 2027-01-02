/*-
 * Copyright (c) 2020 Ben Wagner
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
 * The pax size attribute can be used to override the size.
 * It should be validated the same way the normal size is validated.
 * The test data is fuzzer output from
 * https://bugs.chromium.org/p/oss-fuzz/issues/detail?id=48467 .
 */
DEFINE_TEST(test_read_format_tar_invalid_pax_size)
{
	/*
	 * An archive that contains a PAX 'size' record with a large negative value.
	 */
	struct archive_entry *ae;
	struct archive *a;
	const char *refname = "test_read_format_tar_invalid_pax_size.tar";

	extract_reference_file(refname);
	assert((a = archive_read_new()) != NULL);
	assertEqualInt(ARCHIVE_OK, archive_read_support_filter_all(a));
	assertEqualInt(ARCHIVE_OK, archive_read_support_format_all(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_open_filename(a, refname, 10240));
	/* This assert will pass a normal debug build without the pax size check. */
	/* Run this test with `-fsanitize=undefined` to verify.                   */
	assertEqualIntA(a, ARCHIVE_FATAL, archive_read_next_header(a, &ae));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_close(a));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
}

#define TAR_BLOCK_SIZE 512

/* Build a ustar header in a zeroed block. */
static void
make_tar_header(char *h, const char *name, char typeflag, unsigned int size)
{
	unsigned int sum;
	size_t i;

	strcpy(h, name);
	strcpy(h + 100, "0000644");
	strcpy(h + 108, "0000000");
	strcpy(h + 116, "0000000");
	snprintf(h + 124, 12, "%011o", size);
	strcpy(h + 136, "00000000000");
	memset(h + 148, ' ', 8);
	h[156] = typeflag;
	memcpy(h + 257, "ustar", 6);
	memcpy(h + 263, "00", 2);
	for (sum = 0, i = 0; i < TAR_BLOCK_SIZE; ++i)
		sum += (unsigned char)h[i];
	snprintf(h + 148, 8, "%06o", sum);
}

DEFINE_TEST(test_read_format_tar_pax_numeric_too_long)
{
	char buff[6 * TAR_BLOCK_SIZE];
	struct archive_entry *ae;
	struct archive *a;
	int value_length, record_length;

	/* Both values represent 1. Only the length of the value changes. */
	for (value_length = 64; value_length <= 65; ++value_length) {
		memset(buff, 0, sizeof(buff));
		record_length = value_length + sizeof("00 size=\n") - 1;
		make_tar_header(buff, "PaxHeader/file", 'x', record_length);
		snprintf(buff + TAR_BLOCK_SIZE, TAR_BLOCK_SIZE,
		    "%d size=%0*d\n", record_length, value_length, 1);
		/* The pax record overrides the regular header's size of zero. */
		make_tar_header(buff + 2 * TAR_BLOCK_SIZE, "file", '0', 0);
		buff[3 * TAR_BLOCK_SIZE] = 'x';

		assert((a = archive_read_new()) != NULL);
		assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_tar(a));
		assertEqualIntA(a, ARCHIVE_OK,
		    archive_read_open_memory(a, buff, sizeof(buff)));
		if (value_length == 64) {
			assertEqualIntA(a, ARCHIVE_OK,
			    archive_read_next_header(a, &ae));
			assertEqualInt(1, archive_entry_size(ae));
			assertEqualIntA(a, ARCHIVE_EOF,
			    archive_read_next_header(a, &ae));
		} else {
			assertEqualIntA(a, ARCHIVE_FATAL,
			    archive_read_next_header(a, &ae));
			assertEqualString("Numeric pax attribute is too long",
			    archive_error_string(a));
		}
		assertEqualIntA(a, ARCHIVE_OK, archive_read_close(a));
		assertEqualInt(ARCHIVE_OK, archive_read_free(a));
	}
}
