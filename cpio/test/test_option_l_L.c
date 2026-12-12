/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 Maha-ait
 * All rights reserved.
 */
#include "test.h"

DEFINE_TEST(test_option_l_L)
{
	int r;

	if (!canSymlink()) {
		skipping("Symlink tests");
		return;
	}

	/* Create a regular file and a symlink pointing at it. */
	assertMakeFile("real", 0644, "hello_world");
	assertMakeSymlink("sym", "real", 0);

	/*
	 * Pass through with both -l (hard link) and -L (dereference):
	 * the destination must hard-link the symlink's target file,
	 * not the symlink inode itself.  See GitHub issue #3969.
	 */
	r = systemf("echo sym | %s -pdlL dest >dest.out 2>dest.err",
	    testprog);
	assertEqualInt(r, 0);

	/* dest/sym must share an inode with the real file. */
	failure("dest/sym must be a hard link to the target file, "
	    "not a dangling link to the symlink.");
	assertIsHardlink("real", "dest/sym");

	/* The file's data must be readable through the new link. */
	assertTextFileContents("hello_world", "dest/sym");
}
