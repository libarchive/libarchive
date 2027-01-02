/*-
 * Copyright (c) 2026 Tobias Stoeckmann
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

DEFINE_TEST(test_read_filter_lz4_raw_skip)
{
	struct archive *a;

	const char *name = "test_read_filter_lz4_raw_skip";

	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_filter_all(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_raw(a));
	extract_reference_file(name);
	assertEqualIntA(a, ARCHIVE_FATAL,
	    archive_read_open_filename(a, name, 200));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
}

static void
verify_lz4_raw(const unsigned char *in, size_t in_len, const char *expected)
{
	struct archive *a;
	struct archive_entry *ae;
	char out[64];
	size_t expected_len = strlen(expected);
	la_ssize_t n;

	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_filter_lz4(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_raw(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_open_memory(a, in, in_len));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	n = archive_read_data(a, out, sizeof(out));
	assertEqualInt((int)expected_len, (int)n);
	assertEqualMem(out, expected, expected_len);
	assertEqualInt(0, (int)archive_read_data(a, out, sizeof(out)));
	assertEqualIntA(a, ARCHIVE_EOF, archive_read_next_header(a, &ae));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
}

/*
 * A block may hold no data, and so may a frame. Neither ends the stream.
 */
DEFINE_TEST(test_read_filter_lz4_empty_block_and_frame)
{
	/* An uncompressed block of size 0 (0x80000000) between two blocks. */
	static const unsigned char empty_uncompressed_block[] = {
		0x04, 0x22, 0x4d, 0x18, 0x60, 0x40, 0x82,
		0x02, 0x00, 0x00, 0x80, 'A', 'B',
		0x00, 0x00, 0x00, 0x80,
		0x02, 0x00, 0x00, 0x80, 'C', 'D',
		0x00, 0x00, 0x00, 0x00
	};
	/* A compressed block that decodes to nothing between two blocks. */
	static const unsigned char empty_compressed_block[] = {
		0x04, 0x22, 0x4d, 0x18, 0x60, 0x40, 0x82,
		0x02, 0x00, 0x00, 0x80, 'A', 'B',
		0x01, 0x00, 0x00, 0x00, 0x00,
		0x02, 0x00, 0x00, 0x80, 'C', 'D',
		0x00, 0x00, 0x00, 0x00
	};
	/* A frame without blocks between two frames. */
	static const unsigned char empty_frame[] = {
		0x04, 0x22, 0x4d, 0x18, 0x60, 0x40, 0x82,
		0x02, 0x00, 0x00, 0x80, 'A', 'B',
		0x00, 0x00, 0x00, 0x00,
		0x04, 0x22, 0x4d, 0x18, 0x60, 0x40, 0x82,
		0x00, 0x00, 0x00, 0x00,
		0x04, 0x22, 0x4d, 0x18, 0x60, 0x40, 0x82,
		0x02, 0x00, 0x00, 0x80, 'C', 'D',
		0x00, 0x00, 0x00, 0x00
	};
	struct archive *a;

	assert((a = archive_read_new()) != NULL);
	if (archive_read_support_filter_lz4(a) != ARCHIVE_OK) {
		skipping("lz4 reading not fully supported on this platform");
		assertEqualInt(ARCHIVE_OK, archive_read_free(a));
		return;
	}
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));

	verify_lz4_raw(empty_uncompressed_block,
	    sizeof(empty_uncompressed_block), "ABCD");
	verify_lz4_raw(empty_compressed_block,
	    sizeof(empty_compressed_block), "ABCD");
	verify_lz4_raw(empty_frame, sizeof(empty_frame), "ABCD");
}

/*
 * In a block-dependent frame a block may refer to any of the last 64 KiB,
 * not only to the block right before it.
 */
DEFINE_TEST(test_read_filter_lz4_linked_blocks_history)
{
	/* Third block copies "ABCDEFGH" from 16 bytes back, past the second. */
	static const unsigned char uncompressed_then_match[] = {
		0x04, 0x22, 0x4d, 0x18, 0x40, 0x40, 0xc0,
		0x08, 0x00, 0x00, 0x80, 'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H',
		0x08, 0x00, 0x00, 0x80, '1', '2', '3', '4', '5', '6', '7', '8',
		0x09, 0x00, 0x00, 0x00,
		    0x04, 0x10, 0x00, 0x50, 'T', 'A', 'I', 'L', '!',
		0x00, 0x00, 0x00, 0x00
	};
	/* The same data with the first two blocks stored as literal runs. */
	static const unsigned char compressed_then_match[] = {
		0x04, 0x22, 0x4d, 0x18, 0x40, 0x40, 0xc0,
		0x09, 0x00, 0x00, 0x00,
		    0x80, 'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H',
		0x09, 0x00, 0x00, 0x00,
		    0x80, '1', '2', '3', '4', '5', '6', '7', '8',
		0x09, 0x00, 0x00, 0x00,
		    0x04, 0x10, 0x00, 0x50, 'T', 'A', 'I', 'L', '!',
		0x00, 0x00, 0x00, 0x00
	};
	/* A compressed block, an uncompressed one, then the match. */
	static const unsigned char mixed_then_match[] = {
		0x04, 0x22, 0x4d, 0x18, 0x40, 0x40, 0xc0,
		0x09, 0x00, 0x00, 0x00,
		    0x80, 'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H',
		0x08, 0x00, 0x00, 0x80, '1', '2', '3', '4', '5', '6', '7', '8',
		0x09, 0x00, 0x00, 0x00,
		    0x04, 0x10, 0x00, 0x50, 'T', 'A', 'I', 'L', '!',
		0x00, 0x00, 0x00, 0x00
	};
	static const char expected[] = "ABCDEFGH12345678ABCDEFGHTAIL!";
	struct archive *a;

	assert((a = archive_read_new()) != NULL);
	if (archive_read_support_filter_lz4(a) != ARCHIVE_OK) {
		skipping("lz4 reading not fully supported on this platform");
		assertEqualInt(ARCHIVE_OK, archive_read_free(a));
		return;
	}
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));

	verify_lz4_raw(uncompressed_then_match,
	    sizeof(uncompressed_then_match), expected);
	verify_lz4_raw(compressed_then_match,
	    sizeof(compressed_then_match), expected);
	verify_lz4_raw(mixed_then_match, sizeof(mixed_then_match), expected);
}
