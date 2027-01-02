/*-
 * Copyright (c) 2009 Michihiro NAKAJIMA
 * Copyright (c) 2003-2008 Tim Kientzle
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
 * Verify our ability to read sample files compatibly with unxz.
 *
 * In particular:
 *  * unxz will read multiple xz streams, concatenating the output
 */

/*
 * All of the sample files have the same contents; they're just
 * compressed in different ways.
 */
static void
compat_xz(const char *name)
{
	const char *n[7] = { "f1", "f2", "f3", "d1/f1", "d1/f2", "d1/f3", NULL };
	struct archive_entry *ae;
	struct archive *a;
	int i, r;

	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_filter_all(a));
	r = archive_read_support_filter_xz(a);
	if (r == ARCHIVE_WARN) {
		skipping("xz reading not fully supported on this platform");
		assertEqualInt(ARCHIVE_OK, archive_read_free(a));
		return;
	}
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_all(a));
	extract_reference_file(name);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_open_filename(a, name, 2));

	/* Read entries, match up names with list above. */
	for (i = 0; i < 6; ++i) {
		failure("Could not read file %d (%s) from %s", i, n[i], name);
		assertEqualIntA(a, ARCHIVE_OK,
		    archive_read_next_header(a, &ae));
		assertEqualString(n[i], archive_entry_pathname(ae));
	}

	/* Verify the end-of-archive. */
	assertEqualIntA(a, ARCHIVE_EOF, archive_read_next_header(a, &ae));

	/* Verify that the format detection worked. */
	assertEqualInt(archive_filter_code(a, 0), ARCHIVE_FILTER_XZ);
	assertEqualString(archive_filter_name(a, 0), "xz");
	assertEqualInt(archive_format(a), ARCHIVE_FORMAT_TAR_USTAR);

	assertEqualIntA(a, ARCHIVE_OK, archive_read_close(a));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
}


DEFINE_TEST(test_compat_xz)
{
	compat_xz("test_compat_xz_1.txz");
}


DEFINE_TEST(test_read_filter_xz_memory_limit)
{
	static const unsigned char data[] = {
		0xfd, 0x37, 0x7a, 0x58, 0x5a, 0x00, 0x00, 0x00,
		0xff, 0x12, 0xd9, 0x41, 0x02, 0x00, 0x21, 0x01,
		0x28, 0x00, 0x00, 0x00, 0xe6, 0xa0, 0x11, 0xb3
	};
	struct archive *a;

	assert((a = archive_read_new()) != NULL);
	if (archive_read_support_filter_xz(a) != ARCHIVE_OK) {
		skipping("xz reading not fully supported on this platform");
		assertEqualInt(ARCHIVE_OK, archive_read_free(a));
		return;
	}
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_all(a));
	assertEqualIntA(a, ARCHIVE_FATAL,
	    archive_read_open_memory(a, data, sizeof(data)));
	assertEqualInt(ENOMEM, archive_errno(a));
	assertEqualString("Lzma library error: Out of memory",
	    archive_error_string(a));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
}

/*
 * An xz stream with "dictionary\n", whose header declares a dictionary of
 * 1 GiB.  This is the largest dictionary which we accept.
 */
#define XZ_1GIB_DICTIONARY \
		0xfd, 0x37, 0x7a, 0x58, 0x5a, 0x00, 0x00, 0x01, \
		0x69, 0x22, 0xde, 0x36, 0x02, 0x00, 0x21, 0x01, \
		0x24, 0x00, 0x00, 0x00, 0x5e, 0x1f, 0xc7, 0xf9, \
		0x01, 0x00, 0x0a, 0x64, 0x69, 0x63, 0x74, 0x69, \
		0x6f, 0x6e, 0x61, 0x72, 0x79, 0x0a, 0x00, 0x00, \
		0x8b, 0x23, 0xc5, 0xe0, 0x00, 0x01, 0x1f, 0x0b, \
		0x3d, 0x62, 0x0e, 0x7a, 0x90, 0x42, 0x99, 0x0d, \
		0x01, 0x00, 0x00, 0x00, 0x00, 0x01, 0x59, 0x5a

static int
have_memory_for_1gib_dictionary(void)
{
	void *volatile p = malloc(((size_t)1 << 30) + (1 << 20));

	if (p == NULL) {
		skipping("Not enough memory for a dictionary of 1 GiB");
		return (0);
	}
	free(p);
	return (1);
}

static void
verify_1gib_dictionary(struct archive *a, const void *data, size_t size)
{
	struct archive_entry *ae;
	char buff[32];

	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_open_memory(a, data, size));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualIntA(a, 11, archive_read_data(a, buff, sizeof(buff)));
	assertEqualMem(buff, "dictionary\n", 11);
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
}

DEFINE_TEST(test_read_filter_xz_1gib_dictionary)
{
	static const unsigned char data[] = {
XZ_1GIB_DICTIONARY
	};
	struct archive *a;

	if (!have_memory_for_1gib_dictionary())
		return;
	assert((a = archive_read_new()) != NULL);
	if (archive_read_support_filter_xz(a) != ARCHIVE_OK) {
		skipping("xz reading not fully supported on this platform");
		assertEqualInt(ARCHIVE_OK, archive_read_free(a));
		return;
	}
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_raw(a));
	verify_1gib_dictionary(a, data, sizeof(data));
}

DEFINE_TEST(test_read_format_zip_xz_1gib_dictionary)
{
	static const unsigned char data[] = {
		/* Local file header of the entry "a". */
		0x50, 0x4b, 0x03, 0x04, 0x3f, 0x00, 0x00, 0x00,
		0x5f, 0x00, 0x00, 0x00, 0x21, 0x00, 0x8b, 0x23,
		0xc5, 0xe0, 0x40, 0x00, 0x00, 0x00, 0x0b, 0x00,
		0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x61,
XZ_1GIB_DICTIONARY
	};
	struct archive *a;

	if (!have_memory_for_1gib_dictionary())
		return;
	assert((a = archive_read_new()) != NULL);
	if (archive_read_support_filter_xz(a) != ARCHIVE_OK) {
		skipping("xz reading not fully supported on this platform");
		assertEqualInt(ARCHIVE_OK, archive_read_free(a));
		return;
	}
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_support_format_zip_streamable(a));
	verify_1gib_dictionary(a, data, sizeof(data));
}
