/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 libarchive Contributors
 * All rights reserved.
 */
#include "test.h"

/*
 * The per-entry lines contain local timestamps, so only check that
 * the listing ends with the expected summary footer.  The output is
 * read in binary mode, so drop the carriage returns that text mode
 * stdout writes on Windows.
 */
static void
assert_listing_footer(const char *footer)
{
	char *p;
	size_t i, s, flen;

	flen = strlen(footer);
	p = slurpfile(&s, "test.out");
	assert(p != NULL);
	if (p == NULL)
		return;
	for (i = 0; i < s; ) {
		if (p[i] == '\r' && i + 1 < s && p[i + 1] == '\n') {
			memmove(p + i, p + i + 1, s - i - 1);
			p[--s] = '\0';
		} else
			++i;
	}
	assert(s >= flen);
	if (s >= flen)
		assertEqualString(footer, p + s - flen);
	free(p);
}

/* Test l arg - List files with totals */
DEFINE_TEST(test_list_l)
{
	const char *reffile = "test_basic.zip";
	int r;

	extract_reference_file(reffile);
	r = systemf("%s -l %s >test.out 2>test.err", testprog, reffile);
	assertEqualInt(0, r);
	assertNonEmptyFile("test.out");
	assertEmptyFile("test.err");
	assert_listing_footer(
	    " --------                   -------\n"
	    "       47                   5 files\n");
}

/* Test v arg - Verbose listing with totals */
DEFINE_TEST(test_list_v)
{
	const char *reffile = "test_basic.zip";
	int r;

	extract_reference_file(reffile);
	r = systemf("%s -v %s >test.out 2>test.err", testprog, reffile);
	assertEqualInt(0, r);
	assertNonEmptyFile("test.out");
	assertEmptyFile("test.err");
	assert_listing_footer(
	    "--------          -------  ---                            -------\n"
	    "      47               47   0%                            5 files\n");
}

/* Test listing an archive with an extreme NTFS timestamp (year 60056). */
DEFINE_TEST(test_list_extreme_mtime)
{
	/*
	 * Minimal valid ZIP containing "a" (0 bytes) with an NTFS extra field
	 * (0x000a) setting mtime = 0xFFFFFFFFFFFFFFFF (~year 60056).
	 */
	static const unsigned char zip_data[] = {
		0x50, 0x4b, 0x03, 0x04, 0x14, 0x00, 0x00, 0x00,
		0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
		0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
		0x00, 0x00, 0x01, 0x00, 0x24, 0x00, 0x61, 0x0a,
		0x00, 0x20, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01,
		0x00, 0x18, 0x00, 0xff, 0xff, 0xff, 0xff, 0xff,
		0xff, 0xff, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00,
		0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
		0x00, 0x00, 0x00, 0x50, 0x4b, 0x01, 0x02, 0x14,
		0x00, 0x14, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
		0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
		0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01,
		0x00, 0x24, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
		0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
		0x00, 0x61, 0x0a, 0x00, 0x20, 0x00, 0x00, 0x00,
		0x00, 0x00, 0x01, 0x00, 0x18, 0x00, 0xff, 0xff,
		0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00, 0x00,
		0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
		0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x50, 0x4b,
		0x05, 0x06, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00,
		0x01, 0x00, 0x53, 0x00, 0x00, 0x00, 0x43, 0x00,
		0x00, 0x00, 0x00, 0x00
	};
	FILE *f;
	int r;

	f = fopen("extreme_mtime.zip", "wb");
	assert(f != NULL);
	if (f == NULL)
		return;
	assertEqualInt((int)sizeof(zip_data),
	    (int)fwrite(zip_data, 1, sizeof(zip_data), f));
	fclose(f);

	r = systemf("%s -l extreme_mtime.zip >test.out 2>test.err", testprog);
	assertEqualInt(0, r);
	assertNonEmptyFile("test.out");
	assertEmptyFile("test.err");
	assert_listing_footer(
	    " --------                   -------\n"
	    "        0                   1 file\n");

	r = systemf("%s -l -y extreme_mtime.zip >test.out 2>test.err", testprog);
	assertEqualInt(0, r);
	assertNonEmptyFile("test.out");
	assertEmptyFile("test.err");
}
