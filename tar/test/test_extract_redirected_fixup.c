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

#if !defined(_WIN32) || defined(__CYGWIN__)
/* Write a ustar header for an entry with no body. */
static void
write_header(FILE *f, const char *name, int mode, char type,
    const char *linkname)
{
	char h[512];
	unsigned int i, sum = 0;

	memset(h, 0, sizeof(h));
	snprintf(h, 100, "%s", name);
	snprintf(h + 100, 8, "%07o", mode);
	snprintf(h + 108, 8, "%07o", 0);
	snprintf(h + 116, 8, "%07o", 0);
	snprintf(h + 124, 12, "%011o", 0);
	snprintf(h + 136, 12, "%011o", 1);
	memset(h + 148, ' ', 8);
	h[156] = type;
	snprintf(h + 157, 100, "%s", linkname);
	memcpy(h + 257, "ustar\00000", 8);
	for (i = 0; i < sizeof(h); i++)
		sum += (unsigned char)h[i];
	snprintf(h + 148, 8, "%06o", sum);
	assertEqualInt(sizeof(h), fwrite(h, 1, sizeof(h), f));
}
#endif

/*
 * The same, but with the symlink checks enabled.  An entry that fails
 * after removing what was there lets a symlink take its place.
 */
DEFINE_TEST(test_extract_redirected_fixup_secure)
{
#if defined(_WIN32) && !defined(__CYGWIN__)
	skipping("Symlink redirection is not relevant on Windows");
#else
	static const char zeros[1024];
	FILE *f;
	char *err;
	size_t s;

	if (!canSymlink()) {
		skipping("Can't test symlinks on this filesystem");
		return;
	}
	assertUmask(022);
	assert((f = fopen("test.tar", "wb")) != NULL);
	write_header(f, "d/s", 0777, '5', "");
	write_header(f, "d/s", 0644, '1', "nonexistent");
	write_header(f, "d", 0755, '2', "victim");
	assertEqualInt(sizeof(zeros), fwrite(zeros, 1, sizeof(zeros), f));
	fclose(f);

	assertMakeDir("out", 0755);
	assertMakeDir("out/victim", 0755);
	assertMakeDir("out/victim/s", 0700);
	assert(0 != systemf("%s -xUpf test.tar -C out >unpack.out"
	    " 2>unpack.err", testprog));
	assertIsSymlink("out/d", "victim", 1);
	assert((err = slurpfile(&s, "unpack.err")) != NULL);
	failure("bsdtar should report the skipped metadata");
	assert(err != NULL && strstr(err, "Skipped restoring") != NULL);
	free(err);
	assertFileMode("out/victim/s", 0700);
#endif
}
