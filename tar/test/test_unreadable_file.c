/*-
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include "test.h"

/*
 * An unreadable file inside a directory tree must not stop bsdtar
 * from archiving the rest of that tree.  bsdtar should skip the
 * file, keep going, and exit with a failure status.
 */
DEFINE_TEST(test_unreadable_file)
{
	FILE *f;

	assertMakeDir("d", 0755);
	assertMakeDir("d/sub", 0755);
	assertMakeFile("d/a", 0644, "a");
	assertMakeFile("d/b", 0644, "b");
	assertMakeFile("d/c", 0644, "c");
	assertMakeFile("d/e", 0644, "e");
	assertMakeFile("d/sub/x", 0644, "x");
	assertChmod("d/c", 0);

	/* Root, or a platform without such permissions, can still read. */
	f = fopen("d/c", "rb");
	if (f != NULL) {
		fclose(f);
		assertChmod("d/c", 0644);
		skipping("Can't make a file unreadable on this platform/user");
		return;
	}

	assert(0 != systemf("%s -cf archive.tar d >stdout1 2>stderr1",
	    testprog));
	assertEmptyFile("stdout1");
	assertNonEmptyFile("stderr1");

	/* Everything except the unreadable file must be in the archive. */
	assertMakeDir("out", 0755);
	assertEqualInt(0, systemf("%s -xf archive.tar -C out "
	    ">stdout2 2>stderr2", testprog));
	assertEmptyFile("stderr2");
	assertFileExists("out/d/a");
	assertFileExists("out/d/b");
	assertFileExists("out/d/e");
	assertFileExists("out/d/sub/x");
	assertFileNotExists("out/d/c");

	assertChmod("d/c", 0644);
}
