/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2012 Michihiro NAKAJIMA
 * All rights reserved.
 */
#include "test.h"

DEFINE_TEST(test_format_newc)
{

	assertMakeFile("file1", 0644, "file1");
	assertMakeFile("file2", 0644, "file2");
	assertMakeHardlink("file3", "file1");

	/* Test 1: Create an archive file with a newc format. */
	assertEqualInt(0,
	    systemf("%s -cf test1.cpio --format newc file1 file2 file3",
	    testprog));
	assertMakeDir("test1", 0755);
	assertChdir("test1");
	assertEqualInt(0,
	    systemf("%s -xf ../test1.cpio >test.out 2>test.err", testprog));
	assertFileContents("file1", 5, "file1");
	assertFileContents("file2", 5, "file2");
	assertFileContents("file1", 5, "file3");
	assertEmptyFile("test.out");
	assertEmptyFile("test.err");
	assertChdir("..");

	/* Test 2: Exclude one of hardlinked files. */
	assertEqualInt(0,
	    systemf("%s -cf test2.cpio --format newc file1 file2",
	    testprog));
	assertMakeDir("test2", 0755);
	assertChdir("test2");
	assertEqualInt(0,
	    systemf("%s -xf ../test2.cpio >test.out 2>test.err", testprog));
	assertFileContents("file1", 5, "file1");
	assertFileContents("file2", 5, "file2");
	assertFileNotExists("file3");
	assertEmptyFile("test.out");
	assertEmptyFile("test.err");
	assertChdir("..");

	/*
	 * Test 3: A file with a link that is not archived is read from its
	 * own directory, also after another -C.
	 */
	assertMakeDir("d1", 0755);
	assertMakeDir("d2", 0755);
	assertMakeDir("d3", 0755);
	assertMakeFile("d1/a", 0644, "right");
	assertMakeHardlink("d1/other", "d1/a");
	assertMakeFile("d2/a", 0644, "WRONG");
	assertMakeFile("d2/b", 0644, "b");
	assertMakeFile("d3/c", 0644, "c");
	assertEqualInt(0,
	    systemf("%s -cf test3.cpio --format newc -C d1 a -C ../d2 b"
	    " >test3.out 2>test3.err", testprog));
	assertEmptyFile("test3.out");
	assertEmptyFile("test3.err");
	assertMakeDir("test3", 0755);
	assertChdir("test3");
	assertEqualInt(0,
	    systemf("%s -xf ../test3.cpio >test.out 2>test.err", testprog));
	assertFileContents("right", 5, "a");
	assertFileContents("b", 1, "b");
	assertEmptyFile("test.out");
	assertEmptyFile("test.err");
	assertChdir("..");

	/* Test 4: The same with no file of that name in the last directory. */
	assertEqualInt(0,
	    systemf("%s -cf test4.cpio --format newc -C d1 a -C ../d3 c"
	    " >test4.out 2>test4.err", testprog));
	assertEmptyFile("test4.out");
	assertEmptyFile("test4.err");
	assertMakeDir("test4", 0755);
	assertChdir("test4");
	assertEqualInt(0,
	    systemf("%s -xf ../test4.cpio >test.out 2>test.err", testprog));
	assertFileContents("right", 5, "a");
	assertFileContents("c", 1, "c");
	assertEmptyFile("test.out");
	assertEmptyFile("test.err");
	assertChdir("..");

	/* Test 5: The same with -C lines in a file list. */
	assertMakeFile("list", 0644, "-C\nd1\na\n-C\n../d2\nb\n");
	assertEqualInt(0,
	    systemf("%s -cf test5.cpio --format newc -T list"
	    " >test5.out 2>test5.err", testprog));
	assertEmptyFile("test5.out");
	assertEmptyFile("test5.err");
	assertMakeDir("test5", 0755);
	assertChdir("test5");
	assertEqualInt(0,
	    systemf("%s -xf ../test5.cpio >test.out 2>test.err", testprog));
	assertFileContents("right", 5, "a");
	assertFileContents("b", 1, "b");
	assertEmptyFile("test.out");
	assertEmptyFile("test.err");
	assertChdir("..");
}

/*
 * A file with a link that is not archived must not need more than its
 * relative path if that still names the same file in the end.
 */
DEFINE_TEST(test_format_newc_unsearchable_parent)
{
#if defined(_WIN32) && !defined(__CYGWIN__)
	skipping("Directory permissions work differently on Windows");
#else
	/* Not geteuid(): the programs run with the real user ID. */
	if (getuid() == 0) {
		skipping("root can search every directory");
		return;
	}

	assertMakeDir("top", 0755);
	assertMakeDir("top/work", 0755);
	assertMakeDir("top/work/sub", 0755);
	assertMakeDir("top/work/sub2", 0755);
	assertMakeFile("top/work/a", 0644, "right");
	assertMakeHardlink("top/work/other", "top/work/a");
	assertMakeFile("top/work/b", 0644, "b");
	assertMakeFile("top/work/sub/c", 0644, "c");
	assertChdir("top/work");
	assertChmod("..", 0);

	/* Without -C. */
	assertEqualInt(0,
	    systemf("%s -cf test1.cpio --format newc a >test1.out 2>test1.err",
	    testprog));
	assertEmptyFile("test1.out");
	assertEmptyFile("test1.err");

	/* With -C options that lead back to the same directory. */
	assertEqualInt(0,
	    systemf("%s -cf test2.cpio --format newc a -C sub c -C .. b"
	    " >test2.out 2>test2.err", testprog));
	assertEmptyFile("test2.out");
	assertEmptyFile("test2.err");

	/* With a path that names the same file in both directories. */
	assertChdir("sub");
	assertEqualInt(0,
	    systemf("%s -cf ../test3.cpio --format newc ../a -C ../sub2 ../b"
	    " >../test3.out 2>../test3.err", testprog));
	assertChdir("..");
	assertEmptyFile("test3.out");
	assertEmptyFile("test3.err");

	assertChmod("..", 0755);
	assertEqualInt(0, systemf("%s -xOf test1.cpio a >test1.a", testprog));
	assertFileContents("right", 5, "test1.a");
	assertEqualInt(0, systemf("%s -xOf test2.cpio a >test2.a", testprog));
	assertFileContents("right", 5, "test2.a");
	assertEqualInt(0, systemf("%s -xOf test3.cpio ../a >test3.a", testprog));
	assertFileContents("right", 5, "test3.a");
#endif
}
