/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 ScriptKittenss
 * All rights reserved.
 */
#include "test.h"

static void
test_update(const char *format)
{
	/* The times have a fraction that most formats do not store. */
	assertUtimes("d/f1", 100000, 500000000, 100000, 500000000);
	assertUtimes("d/f2", 100000, 500000000, 100000, 500000000);
	assertUtimes("d", 100000, 500000000, 100000, 500000000);

	failure("format %s", format);
	assertEqualInt(0,
	    systemf("%s -cf a.tar --format=%s -n d d/f1 d/f2 "
	    ">c.out 2>c.err", testprog, format));
	assertEmptyFile("c.out");
	assertEmptyFile("c.err");

	/* Nothing has changed, so nothing is added. */
	failure("format %s", format);
	assertEqualInt(0,
	    systemf("%s -uf a.tar d >u1.out 2>u1.err", testprog));
	assertEmptyFile("u1.out");
	assertEmptyFile("u1.err");
	assertEqualInt(0,
	    systemf("%s -tf a.tar >t1.out 2>t1.err", testprog));
	assertEmptyFile("t1.err");
	failure("format %s", format);
	assertTextFileContents("d/\nd/f1\nd/f2\n", "t1.out");

	/* Only the newer file is added, also from an unchanged directory. */
	assertUtimes("d/f2", 100001, 0, 100001, 0);
	assertEqualInt(0,
	    systemf("%s -uf a.tar d >u2.out 2>u2.err", testprog));
	assertEmptyFile("u2.out");
	assertEmptyFile("u2.err");
	assertEqualInt(0,
	    systemf("%s -tf a.tar >t2.out 2>t2.err", testprog));
	assertEmptyFile("t2.err");
	failure("format %s", format);
	assertTextFileContents("d/\nd/f1\nd/f2\nd/f2\n", "t2.out");
}

DEFINE_TEST(test_option_u)
{
	assertMakeDir("d", 0755);
	assertMakeFile("d/f1", 0644, "1");
	assertMakeFile("d/f2", 0644, "2");

	test_update("ustar");
	test_update("gnutar");
	test_update("pax");
	test_update("paxr");
}
