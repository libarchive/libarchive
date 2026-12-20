/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 Manav
 * All rights reserved.
 */

#include "test.h"

/*
 * When the format refuses an entry, the entry is skipped but the archive
 * itself is still written.  The run must not look like a clean run: the
 * exit status has to report the skipped entry.
 *
 * v7tar cannot store pathnames longer than 99 bytes, so a 100 byte name
 * is rejected with ARCHIVE_FAILED.
 */
DEFINE_TEST(test_write_header_failed)
{
	char name[101];
	int r;

	memset(name, 'v', sizeof(name));
	memcpy(name + 96, ".txt", 5); /* 96 + 4 = 100 bytes */
	assertMakeFile(name, 0644, "100 bytes");

	r = systemf("%s -cf archive.tar --format v7tar %s >out 2>err",
	    testprog, name);
	failure("A skipped entry must be reported in the exit status");
	assert(r != 0);
	assertNonEmptyFile("err");

	/* The archive is still created; it just has no entries in it. */
	assertFileExists("archive.tar");
	r = systemf("%s -tf archive.tar >list 2>list.err", testprog);
	assertEqualInt(0, r);
	assertEmptyFile("list");
}
