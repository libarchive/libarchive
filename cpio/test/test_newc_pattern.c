/*-
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include "test.h"

DEFINE_TEST(test_newc_pattern)
{
	const char *name = "test_gcpio_compat_ref_nosym.newc";
	int r;

	extract_reference_file(name);
	/* Only linkfile carries the data for file. */
	r = systemf("%s -i --quiet -F %s file 2>err", testprog, name);
	assertEqualInt(0, r);
	assertEmptyFile("err");
	assertFileContents("123456789\n", 10, "file");
	assertFileNotExists("linkfile");

	/* Skipping the entire hardlink group is not an error. */
	r = systemf("%s -i --quiet -F %s dir 2>err", testprog, name);
	assertEqualInt(0, r);
	assertEmptyFile("err");
	assertIsDir("dir", 0775);

	/* Groups a/b/c and x/y are interleaved. Only c and y have data. */
	name = "test_newc_interleaved.cpio";
	extract_reference_file(name);
	r = systemf("%s -i --quiet -F %s b x 2>err", testprog, name);
	assertEqualInt(0, r);
	assertEmptyFile("err");
	assertFileContents("ABC", 3, "b");
	assertFileContents("YYY", 3, "x");
	assertFileNotExists("a");
	assertFileNotExists("c");
	assertFileNotExists("y");
	assertFileNotExists("z");
}
