/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 Adham Momen
 * All rights reserved.
 */
#include "test.h"

/*
 * A directory that can't be read is reported and makes bsdtar exit
 * with failure, but everything else is still archived.
 */
DEFINE_TEST(test_unreadable_dir)
{
#if defined(_WIN32) && !defined(__CYGWIN__)
	skipping("Can't make a directory unreadable with chmod on Windows");
#else
	const char *list[] = { "d/", "d/a/", "d/a/f", "d/b/", "d/c/",
	    "d/c/f", "d/e/", "d/e/f", "d/g/", "d/g/f", NULL };

	if (geteuid() == 0) {
		skipping("root can read any directory");
		return;
	}

	assertMakeDir("d", 0755);
	assertMakeDir("d/a", 0755);
	assertMakeFile("d/a/f", 0644, "a");
	assertMakeDir("d/b", 0755);
	assertMakeFile("d/b/f", 0644, "b");
	assertMakeDir("d/c", 0755);
	assertMakeFile("d/c/f", 0644, "c");
	assertMakeDir("d/e", 0755);
	assertMakeFile("d/e/f", 0644, "e");
	assertMakeDir("d/g", 0755);
	assertMakeFile("d/g/f", 0644, "g");
	assertChmod("d/b", 0);

	assert(0 != systemf("%s -cf archive.tar d 2>stderr", testprog));
	assertNonEmptyFile("stderr");
	/* Let the test harness remove the directory again. */
	assertChmod("d/b", 0755);

	assertEqualInt(0, systemf("%s -tf archive.tar >list 2>stderr2",
	    testprog));
	assertEmptyFile("stderr2");
	assertFileContainsLinesAnyOrder("list", list);
#endif
}
