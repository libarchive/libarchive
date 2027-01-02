/*-
 * Copyright (c) 2026 Tim Kientzle
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR(S) ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR(S) BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
 * NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */
#include "test.h"

/*
 * Metadata that bsdtar defers to the end of the extraction gets
 * skipped if a later entry redirected the pathname to some other
 * object.  Verify that bsdtar says so.
 */
DEFINE_TEST(test_extract_redirected_fixup)
{
#if defined(_WIN32) && !defined(__CYGWIN__)
	skipping("Symlink redirection is not relevant on Windows");
#else
	if (!canSymlink()) {
		skipping("Can't test symlinks on this filesystem");
		return;
	}
	assertUmask(022);

	/* An archive with "link" -> r1, "link/d", and "link" -> r2. */
	assertMakeDir("in1", 0755);
	assertMakeSymlink("in1/link", "r1", 1);
	assertMakeDir("in2", 0755);
	assertMakeDir("in2/link", 0755);
	assertMakeDir("in2/link/d", 0555);
	assertMakeDir("in3", 0755);
	assertMakeSymlink("in3/link", "r2", 1);
	assertEqualInt(0, systemf("%s -cf test.tar -C in1 link"
	    " -C ../in2 link/d -C ../in3 link >pack.out 2>pack.err",
	    testprog));
	assertEmptyFile("pack.err");

	assertMakeDir("out", 0755);
	assertMakeDir("out/r1", 0755);
	assertMakeDir("out/r2", 0755);
	assertMakeDir("out/r2/d", 0755);
	failure("bsdtar should exit with an error");
	assert(0 != systemf("%s -xPf test.tar -C out >unpack.out"
	    " 2>unpack.err", testprog));
	assertNonEmptyFile("unpack.err");
	assertIsDir("out/r1/d", -1);
	assertFileMode("out/r2/d", 0755);
#endif
}
