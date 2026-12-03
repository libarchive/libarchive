/*-
 * Copyright (c) 2026 Denis V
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
 * Solid RAR 4 (RAR 2.9 format) archives.  Each entry continues the
 * decoder state of the previous one: the window, the Huffman tables,
 * the PPMd model and the filters.
 *
 * The archives were made with RAR 6.24 for macOS (arm64), with the
 * commands given at each test.  -ds keeps the order of the files on
 * the command line.  The input files were generated: text files hold
 * numbered lines of eight pseudo-words chosen by a linear congruential
 * generator (x = (x * 1103515245 + 12345) mod 2^31) with fixed seeds,
 * and binary files come from the same generator or from a formula.
 * All files have mode 644.
 *
 * Every archive is read four times: reading every entry, skipping all
 * entries but the last with archive_read_data_skip(), listing the
 * entries without reading any data, and reading only the start of
 * every other entry.
 */

struct solid_entry {
	const char *name;
	int64_t size;
	uint32_t crc;
};

enum { READ_ALL, SKIP_TO_LAST, LIST_ONLY, READ_PART };

/* Read the data of the current entry and return the last result. */
static la_ssize_t
read_entry(struct archive *a, int64_t *total, uint32_t *crc)
{
	char buf[8192];
	la_ssize_t r;

	*total = 0;
	*crc = 0;
	while ((r = archive_read_data(a, buf, sizeof(buf))) > 0) {
		*crc = bitcrc32(*crc, buf, (size_t)r);
		*total += r;
	}
	return (r);
}

static void
verify_solid(const char **reffiles, const struct solid_entry *e, int count,
    int how)
{
	struct archive_entry *ae;
	struct archive *a;
	char buf[100];
	int64_t total;
	uint32_t crc;
	la_ssize_t r;
	int i;

	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_filter_all(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_all(a));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_open_filenames(a, reffiles, 10240));

	for (i = 0; i < count; i++) {
		assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
		assertEqualString(e[i].name, archive_entry_pathname(ae));
		assertEqualInt(e[i].size, archive_entry_size(ae));
		if (how == LIST_ONLY)
			continue;
		if (how == SKIP_TO_LAST && i < count - 1) {
			assertEqualIntA(a, ARCHIVE_OK, archive_read_data_skip(a));
			continue;
		}
		if (how == READ_PART && i % 2 == 0) {
			/* archive_read_next_header() skips the rest. */
			r = archive_read_data(a, buf, sizeof(buf));
			assertEqualInt(e[i].size < 100 ? e[i].size : 100, r);
			continue;
		}
		r = read_entry(a, &total, &crc);
		failure("%s", e[i].name);
		assertEqualIntA(a, 0, r);
		assertEqualInt(e[i].size, total);
		failure("%s", e[i].name);
		assertEqualInt(e[i].crc, crc);
	}
	assertEqualIntA(a, ARCHIVE_EOF, archive_read_next_header(a, &ae));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_close(a));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
}

static void
test_solid(const char **reffiles, const struct solid_entry *e, int count)
{
	int i;

	for (i = 0; reffiles[i] != NULL; i++)
		extract_reference_file(reffiles[i]);
	verify_solid(reffiles, e, count, READ_ALL);
	verify_solid(reffiles, e, count, SKIP_TO_LAST);
	verify_solid(reffiles, e, count, LIST_ONLY);
	verify_solid(reffiles, e, count, READ_PART);
}

/*
 * LZ only.  solid2.txt and solid3.txt repeat the lines of solid1.txt,
 * so they are mostly matches into earlier entries.  The empty files
 * still have packed data: empty1.txt has Huffman tables and the
 * end-of-file marker, and empty2.txt has the marker alone, which tells
 * whether solid2.txt starts with new tables.
 *
 *   rar a -idq -ma4 -s -m3 -ds test_read_format_rar4_solid_lz.rar
 *       empty1.txt solid1.txt empty2.txt solid2.txt solid3.txt
 *
 * solid1.txt has 300 lines, solid2.txt has the same lines in reverse
 * order, and solid3.txt has every other line of solid1.txt and of
 * solid2.txt in turn.
 */
static const struct solid_entry lz_entries[] = {
	{ "empty1.txt", 0, 0x00000000 },
	{ "solid1.txt", 19800, 0x251677c7 },
	{ "empty2.txt", 0, 0x00000000 },
	{ "solid2.txt", 19800, 0xa2550337 },
	{ "solid3.txt", 19800, 0xb83f7f55 },
};

DEFINE_TEST(test_read_format_rar4_solid_lz)
{
	const char *reffiles[] = {
		"test_read_format_rar4_solid_lz.rar",
		NULL
	};

	test_solid(reffiles, lz_entries, 5);
}

/*
 * The same files as above in three volumes.  solid1.txt and solid3.txt
 * continue from one volume into the next.
 *
 *   rar a -idq -ma4 -s -m3 -ds -v3k test_read_format_rar4_solid_multivolume.rar
 *       empty1.txt solid1.txt empty2.txt solid2.txt solid3.txt
 */
DEFINE_TEST(test_read_format_rar4_solid_multivolume)
{
	const char *reffiles[] = {
		"test_read_format_rar4_solid_multivolume.part01.rar",
		"test_read_format_rar4_solid_multivolume.part02.rar",
		"test_read_format_rar4_solid_multivolume.part03.rar",
		NULL
	};

	test_solid(reffiles, lz_entries, 5);
}

/*
 * PPMd and LZ in one solid stream.  RAR picks PPMd for text1.txt and
 * text2.txt, LZ for data.bin and text3.txt, and PPMd again for
 * text4.txt.  empty.txt has LZ tables and the end-of-file marker.
 * text2.txt and text4.txt continue the PPMd model without a reset,
 * and keep the escape character that text1.txt sets.
 *
 *   rar a -idq -ma4 -s -m5 -mct -ds test_read_format_rar4_solid_ppmd.rar
 *       text1.txt empty.txt text2.txt data.bin text3.txt text4.txt
 *
 * text1.txt has 150 lines, text2.txt and text4.txt have 100 other
 * lines each, and text3.txt has the lines of text1.txt starting at
 * line 50.  data.bin is 4096 bytes with frequent E8 and E9 bytes,
 * each followed by a small 32-bit value.
 */
DEFINE_TEST(test_read_format_rar4_solid_ppmd)
{
	const char *reffiles[] = {
		"test_read_format_rar4_solid_ppmd.rar",
		NULL
	};
	static const struct solid_entry e[] = {
		{ "text1.txt", 9946, 0x9c317269 },
		{ "empty.txt", 0, 0x00000000 },
		{ "text2.txt", 6570, 0xd7377650 },
		{ "data.bin", 4096, 0x0e7a7de6 },
		{ "text3.txt", 9946, 0xaf8205a8 },
		{ "text4.txt", 6656, 0xb381a4e0 },
	};

	test_solid(reffiles, e, 6);
}

/*
 * A new PPMd model in the middle of a solid stream.  data.bin sets a new
 * escape character, and text3.txt starts a new model that keeps it.
 * again.txt, appended later with LZ, repeats text1.txt from before the
 * new model, so the window has to keep its data when the model is
 * allocated.
 *
 *   rar a -idq -ma4 -s -m5 -mct+ -ds test_read_format_rar4_solid_ppmd_reset.rar
 *       text1.txt data.bin text3.txt
 *   rar a -idq -ma4 -s -m3 -mct- -ds test_read_format_rar4_solid_ppmd_reset.rar
 *       again.txt
 *
 * text1.txt, data.bin and text3.txt are the same as above, and again.txt
 * is a copy of text1.txt.
 */
DEFINE_TEST(test_read_format_rar4_solid_ppmd_reset)
{
	const char *reffiles[] = {
		"test_read_format_rar4_solid_ppmd_reset.rar",
		NULL
	};
	static const struct solid_entry e[] = {
		{ "text1.txt", 9946, 0x9c317269 },
		{ "data.bin", 4096, 0x0e7a7de6 },
		{ "text3.txt", 9946, 0xaf8205a8 },
		{ "again.txt", 9946, 0x9c317269 },
	};

	test_solid(reffiles, e, 4);
}

/*
 * The x86 (E8) filter in a later entry.  The filter counts positions
 * from the start of the entry.  The filtered block ends with the
 * entry, so the end-of-file marker is still unread after the last
 * byte of code.bin.
 *
 *   rar a -idq -ma4 -s -m3 -ds test_read_format_rar4_solid_e8.rar
 *       text.txt code.bin tail.txt
 *
 * text.txt has 40 lines and tail.txt 20.  code.bin is 6000 bytes of
 * x86-like code: calls to six fixed addresses, moves, pushes and
 * returns in random order.
 */
DEFINE_TEST(test_read_format_rar4_solid_e8)
{
	const char *reffiles[] = {
		"test_read_format_rar4_solid_e8.rar",
		NULL
	};
	static const struct solid_entry e[] = {
		{ "text.txt", 2592, 0xafd372a1 },
		{ "code.bin", 6000, 0xdca91524 },
		{ "tail.txt", 1328, 0xa212e881 },
	};

	test_solid(reffiles, e, 3);
}

/*
 * The delta filter on every entry.  Each filtered block ends with its
 * entry, so the end-of-file marker is still unread after the data.
 * In ramp.bin new Huffman tables come before that marker.
 *
 *   rar a -idq -ma4 -s -m3 -mc4D+ -ds test_read_format_rar4_solid_delta.rar
 *       text.txt calls.bin ramp.bin tail.txt
 *
 * text.txt and tail.txt are the same as above.  calls.bin is 8000
 * bytes with a call every 16 bytes, padded with NOPs.  ramp.bin is
 * 40000 bytes in four byte channels that grow by 1, 2, 3 and 4.
 */
DEFINE_TEST(test_read_format_rar4_solid_delta)
{
	const char *reffiles[] = {
		"test_read_format_rar4_solid_delta.rar",
		NULL
	};
	static const struct solid_entry e[] = {
		{ "text.txt", 2592, 0xafd372a1 },
		{ "calls.bin", 8000, 0x2e4f1418 },
		{ "ramp.bin", 40000, 0xf3c1b362 },
		{ "tail.txt", 1328, 0xa212e881 },
	};

	test_solid(reffiles, e, 4);
}

static struct archive *
open_patched(const char *data, size_t size)
{
	struct archive *a;

	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_rar(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_open_memory(a, data, size));
	return (a);
}

/*
 * A failure to decompress an entry of a solid archive is fatal, because
 * every later entry continues the decoder state.  A CRC error is not:
 * the decoder state is still good, and skipping does not check the CRC.
 * Both cases are test_read_format_rar4_solid_lz.rar with one change.
 */
DEFINE_TEST(test_read_format_rar4_solid_errors)
{
	const char *reffile = "test_read_format_rar4_solid_lz.rar";
	struct archive_entry *ae;
	struct archive *a;
	char *orig, *data;
	size_t size;
	int64_t total;
	uint32_t crc;
	int i;

	extract_reference_file(reffile);
	orig = slurpfile(&size, "%s", reffile);
	data = malloc(size);
	assert(orig != NULL && data != NULL && size == 6730);
	if (orig == NULL || data == NULL || size != 6730) {
		free(orig);
		free(data);
		return;
	}

	/*
	 * One bit of the CRC of solid1.txt, at offset 88, is changed, and
	 * the CRC of its header, at offset 72, is updated to match.
	 */
	memcpy(data, orig, size);
	data[88] ^= 1;
	crc = bitcrc32(0, data + 74, 42);
	data[72] = (char)(crc & 0xff);
	data[73] = (char)((crc >> 8) & 0xff);

	a = open_patched(data, size);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualIntA(a, 0, read_entry(a, &total, &crc));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualString("solid1.txt", archive_entry_pathname(ae));
	assertEqualIntA(a, ARCHIVE_FAILED, read_entry(a, &total, &crc));
	assertEqualString("File CRC error", archive_error_string(a));
	for (i = 2; i < 5; i++) {
		assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
		assertEqualIntA(a, 0, read_entry(a, &total, &crc));
		assertEqualInt(lz_entries[i].crc, crc);
	}
	assertEqualIntA(a, ARCHIVE_EOF, archive_read_next_header(a, &ae));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_close(a));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));

	a = open_patched(data, size);
	for (i = 0; i < 4; i++) {
		assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
		assertEqualIntA(a, ARCHIVE_OK, archive_read_data_skip(a));
	}
	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualIntA(a, 0, read_entry(a, &total, &crc));
	assertEqualInt(lz_entries[4].crc, crc);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_close(a));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));

	/*
	 * The Huffman tables at the start of the data of solid2.txt, at
	 * offset 5135, are broken.
	 */
	memcpy(data, orig, size);
	memset(data + 5135, 0xff, 4);

	a = open_patched(data, size);
	for (i = 0; i < 3; i++) {
		assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
		assertEqualIntA(a, 0, read_entry(a, &total, &crc));
		assertEqualInt(lz_entries[i].crc, crc);
	}
	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualString("solid2.txt", archive_entry_pathname(ae));
	assertEqualIntA(a, ARCHIVE_FATAL, read_entry(a, &total, &crc));
	assertEqualIntA(a, ARCHIVE_FATAL, archive_read_next_header(a, &ae));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));

	a = open_patched(data, size);
	for (i = 0; i < 3; i++) {
		assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
		assertEqualIntA(a, ARCHIVE_OK, archive_read_data_skip(a));
	}
	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualIntA(a, ARCHIVE_FATAL, archive_read_data_skip(a));
	assertEqualIntA(a, ARCHIVE_FATAL, archive_read_next_header(a, &ae));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));

	free(data);
	free(orig);
}
