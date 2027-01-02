/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2012 Michihiro NAKAJIMA
 * All rights reserved.
 */
#include "test.h"

DEFINE_TEST(test_extract_cpio_lrz)
{
	const char *reffile = "test_extract.cpio.lrz";
	char *err, *line;
	size_t len;
	int f;

	extract_reference_file(reffile);
	f = systemf("%s -it < %s >test.out 2>test.err", testprog, reffile);
	if (f == 0 || canLrzip()) {
		assertEqualInt(0, systemf("%s -i < %s >test.out 2>test.err",
		    testprog, reffile));

		assertFileExists("file1");
		assertTextFileContents("contents of file1.\n", "file1");
		assertFileExists("file2");
		assertTextFileContents("contents of file2.\n", "file2");
		assertEmptyFile("test.out");

		/* Since lrzip 0.650, statistics may precede the block count. */
		err = slurpfile(&len, "test.err");
		if (assert(err != NULL && len > 0 && err[len - 1] == '\n')) {
			err[--len] = '\0';
			if (len > 0 && err[len - 1] == '\r')
				err[len - 1] = '\0';
			line = strrchr(err, '\n');
			assertEqualString("1 block", line ? line + 1 : err);
		}
		free(err);
	} else {
		skipping("It seems lrzip is not supported on this platform");
	}
}
