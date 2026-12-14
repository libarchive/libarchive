/*-
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include "test.h"

DEFINE_TEST(test_copy_newc)
{
	const char *formats[] = { "pax", "ustar", "gnutar", NULL };
	const char *name = "test_newc_interleaved.cpio";
	int i;

	/* Only c and y carry data in groups a/b/c and x/y. */
	extract_reference_file(name);
	for (i = 0; formats[i] != NULL; ++i) {
		assertEqualInt(0, systemf("%s -cf out.tar --format %s "
		    "@%s 2>err", testprog, formats[i], name));
		assertEmptyFile("err");
		assertEqualInt(0, systemf("%s -xOf out.tar a >out", testprog));
		assertFileContents("ABC", 3, "out");
		assertEqualInt(0, systemf("%s -xOf out.tar x >out", testprog));
		assertFileContents("YYY", 3, "out");
		assertEqualInt(0, systemf("%s -xOf out.tar z >out", testprog));
		assertFileContents("zz", 2, "out");
	}

	/* Promote the first included name, even if the last is excluded. */
	assertEqualInt(0, systemf("%s -cf out.tar --format pax "
	    "--exclude a --exclude c @%s 2>err", testprog, name));
	assertEmptyFile("err");
	assertEqualInt(0, systemf("%s -xOf out.tar b >out", testprog));
	assertFileContents("ABC", 3, "out");
}
