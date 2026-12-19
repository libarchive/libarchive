/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 manav4u
 * All rights reserved.
 */
#include "test.h"

/*
 * A substitution that cannot be applied is reported on stderr, the entry is
 * dropped, and bsdtar exits 0, so a run that lost files looks clean. The
 * failure branches of apply_substitution() must set the exit status, the way
 * edit_pathname() already does for a hardlink target that becomes empty.
 *
 * A substitution that deliberately empties the name is not an error and must
 * still exit 0.
 */
DEFINE_TEST(test_invalid_substitution)
{
	char *p;
	size_t s;

#if defined(_WIN32) && !defined(__CYGWIN__)
	/*
	 * These cases drive bsdtar through the platform shell, and the
	 * Windows command shell does not pass the -s argument through the way
	 * a POSIX shell does, so they only run where that is well defined.
	 */
	skipping("bsdtar -s is driven through a POSIX shell here");
	return;
#endif

	assertMakeFile("a.txt", 0644, "hello\n");
	assertEqualInt(0, systemf("%s -cf in.tar a.txt", testprog));
	assertMakeSymlink("link", "a.txt", 0);
	assertEqualInt(0, systemf("%s -cf link.tar link", testprog));
	assertMakeHardlink("hl", "a.txt");
	assertEqualInt(0, systemf("%s -cf hl.tar a.txt hl", testprog));

	assertMakeDir("out", 0755);
	assertEqualInt(0, chdir("out"));

	/* An invalid backreference is an error and must fail the run. */
	assert(0 != systemf("%s -xf ../in.tar -s '/\\(a\\)/\\9/' "
	    ">subst.out 2>subst.err", testprog));
	assertFileNotExists("a.txt");
	p = slurpfile(&s, "subst.err");
	assert(p != NULL);
	assert(strstr(p, "Invalid substitution, skipping entry") != NULL);
	free(p);

	/* The symlink target goes through the same rewrite: it must fail too. */
	assert(0 != systemf("%s -xf ../link.tar -s '/\\(a\\)/\\9/' "
	    ">sym.out 2>sym.err", testprog));
	assertFileNotExists("link");
	p = slurpfile(&s, "sym.err");
	assert(p != NULL);
	assert(strstr(p, "Invalid substitution, skipping entry") != NULL);
	free(p);

	/* A hard-link target is rewritten as well, and fails the same way. */
	assert(0 != systemf("%s -xf ../hl.tar -s '/\\(a\\)/\\9/' hl "
	    ">hl.out 2>hl.err", testprog));
	assertFileNotExists("hl");
	p = slurpfile(&s, "hl.err");
	assert(p != NULL);
	assert(strstr(p, "Invalid substitution, skipping entry") != NULL);
	free(p);

	/* A substitution that deliberately empties the name still exits 0. */
	assertEqualInt(0, systemf("%s -xf ../in.tar -s /a.txt// "
	    ">drop.out 2>drop.err", testprog));
	assertFileNotExists("a.txt");

	/* A normal substitution still exits 0 and extracts the new name. */
	assertEqualInt(0, systemf("%s -xf ../in.tar -s /a/Z/ "
	    ">ok.out 2>ok.err", testprog));
	assertFileExists("Z.txt");

	/* Creating an archive with the same bad substitution fails too. */
	assertMakeFile("b.txt", 0644, "hello\n");
	assert(0 != systemf("%s -cf ../c.tar -s '/\\(b\\)/\\9/' b.txt "
	    ">cr.out 2>cr.err", testprog));
	p = slurpfile(&s, "cr.err");
	assert(p != NULL);
	assert(strstr(p, "Invalid substitution, skipping entry") != NULL);
	free(p);
}
