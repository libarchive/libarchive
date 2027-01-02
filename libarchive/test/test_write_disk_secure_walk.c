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
 * Verify which symlinks we're willing to extract through, and that
 * the answer for one entry doesn't depend on the entries before it.
 */

#if !defined(_WIN32) || defined(__CYGWIN__)

/* Write an entry with no body. */
static int
write_entry(struct archive *a, const char *path, int mode,
    const char *symlink, const char *hardlink)
{
	struct archive_entry *ae;
	int r;

	assert((ae = archive_entry_new()) != NULL);
	archive_entry_copy_pathname(ae, path);
	archive_entry_set_mode(ae, mode);
	if (symlink != NULL)
		archive_entry_copy_symlink(ae, symlink);
	if (hardlink != NULL)
		archive_entry_copy_hardlink(ae, hardlink);
	archive_entry_set_size(ae, 0);
	r = archive_write_header(a, ae);
	archive_entry_free(ae);
	(void)archive_write_finish_entry(a);
	return (r);
}

static int
is_symlink(const char *path)
{
	struct stat st;
	return (lstat(path, &st) == 0 && S_ISLNK(st.st_mode));
}

#endif

/*
 * Without ARCHIVE_EXTRACT_SECURE_SYMLINKS, extracting through any
 * symlink succeeds silently, whether or not the archive created it.
 * (bsdtar -P documents that it disables the symlink checks.)
 *
 * With ARCHIVE_EXTRACT_SECURE_SYMLINKS, extracting through any
 * symlink fails, including through a hardlink to a symlink.
 */
DEFINE_TEST(test_write_disk_secure_walk_policy)
{
#if defined(_WIN32) && !defined(__CYGWIN__)
	skipping("archive_write_disk security checks not supported on Windows");
#else
	struct archive *a;
	int have_hl_ext;

	if (!canSymlink()) {
		skipping("Can't test symlinks on this filesystem");
		return;
	}
	assertUmask(022);
	assertMakeDir("real", 0755);
	assertMakeDir("real2", 0755);
	/* A symlink that exists before extraction starts. */
	assertMakeSymlink("pre", "real", 1);

	/* Without SECURE_SYMLINKS, everything is followed silently. */
	assert((a = archive_write_disk_new()) != NULL);
	archive_write_disk_set_options(a, 0);
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "pre/f1", AE_IFREG | 0644, NULL, NULL));
	assertIsReg("real/f1", -1);
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "ext", AE_IFLNK | 0755, "real", NULL));
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "ext/f2", AE_IFREG | 0644, NULL, NULL));
	assertIsReg("real/f2", -1);
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "real/sub", AE_IFLNK | 0755, "../real2", NULL));
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "pre/sub/f3", AE_IFREG | 0644, NULL, NULL));
	assertIsReg("real2/f3", -1);
	/* A hardlink whose target goes through a symlink. */
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "hl_f1", AE_IFREG | 0644, NULL, "ext/f1"));
	assertIsReg("hl_f1", -1);
	/* A hardlink to the archive's symlink (if link() doesn't
	 * follow symlinks on this platform). */
	have_hl_ext = (write_entry(a, "hl_ext", AE_IFREG | 0644, NULL,
	    "ext") == ARCHIVE_OK && is_symlink("hl_ext"));
	if (have_hl_ext) {
		assertEqualIntA(a, ARCHIVE_OK,
		    write_entry(a, "hl_ext/f4", AE_IFREG | 0644, NULL, NULL));
		assertIsReg("real/f4", -1);
	}
	assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));

	/* With SECURE_SYMLINKS, all of these fail. */
	assert((a = archive_write_disk_new()) != NULL);
	archive_write_disk_set_options(a, ARCHIVE_EXTRACT_SECURE_SYMLINKS);
	assertEqualIntA(a, ARCHIVE_FAILED,
	    write_entry(a, "pre/f5", AE_IFREG | 0644, NULL, NULL));
	assertFileNotExists("real/f5");
	assertEqualIntA(a, ARCHIVE_FAILED,
	    write_entry(a, "ext/f6", AE_IFREG | 0644, NULL, NULL));
	assertFileNotExists("real/f6");
	if (have_hl_ext) {
		assertEqualIntA(a, ARCHIVE_FAILED,
		    write_entry(a, "hl_ext/f7", AE_IFREG | 0644, NULL, NULL));
		assertFileNotExists("real/f7");
	}
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "ext2", AE_IFLNK | 0755, "real", NULL));
	assertEqualIntA(a, ARCHIVE_FAILED,
	    write_entry(a, "ext2/f8", AE_IFREG | 0644, NULL, NULL));
	assertFileNotExists("real/f8");
	assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));
#endif
}

/*
 * Consecutive entries often share a long pathname prefix, so it's
 * tempting for the symlink checks to reuse what they learned from the
 * previous entry.  Make sure that never changes a verdict.
 */
DEFINE_TEST(test_write_disk_secure_walk_reuse)
{
#if defined(_WIN32) && !defined(__CYGWIN__)
	skipping("archive_write_disk security checks not supported on Windows");
#else
	struct archive *a;
	char buff[64];
	int i;

	if (!canSymlink()) {
		skipping("Can't test symlinks on this filesystem");
		return;
	}
	assertUmask(022);
	assertMakeDir("outside", 0755);

	assert((a = archive_write_disk_new()) != NULL);
	archive_write_disk_set_options(a, ARCHIVE_EXTRACT_SECURE_SYMLINKS);

	/* Many entries under one deep symlink, interleaved with others. */
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "a/b/c/d/f0", AE_IFREG | 0644, NULL, NULL));
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "a/b/c/d/evil", AE_IFLNK | 0755,
		"../../../../outside", NULL));
	for (i = 0; i < 200; i++) {
		snprintf(buff, sizeof(buff), "a/b/c/d/evil/x%d", i);
		assertEqualIntA(a, ARCHIVE_FAILED,
		    write_entry(a, buff, AE_IFREG | 0644, NULL, NULL));
		if (i % 10 == 0) {
			snprintf(buff, sizeof(buff), "a/b/q%d", i);
			assertEqualIntA(a, ARCHIVE_OK,
			    write_entry(a, buff, AE_IFREG | 0644, NULL, NULL));
			snprintf(buff, sizeof(buff), "z%d/y", i);
			assertEqualIntA(a, ARCHIVE_OK,
			    write_entry(a, buff, AE_IFREG | 0644, NULL, NULL));
		}
	}
	for (i = 0; i < 200; i++) {
		snprintf(buff, sizeof(buff), "outside/x%d", i);
		assertFileNotExists(buff);
	}

	/*
	 * A different spelling of the same name must get the same
	 * answer.  (Only meaningful on
	 * case-insensitive filesystems.)
	 */
	if (is_symlink("a/b/c/d/EVIL")) {
		assertEqualIntA(a, ARCHIVE_FAILED,
		    write_entry(a, "a/b/c/d/EVIL/y", AE_IFREG | 0644,
			NULL, NULL));
		assertFileNotExists("outside/y");
	}

	/*
	 * The client replaces a directory that the previous walk
	 * passed through with a symlink to some other directory.
	 */
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "q/n/f", AE_IFREG | 0644, NULL, NULL));
	/* The dirs exist now, so this walk can go through them. */
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "q/n/f2", AE_IFREG | 0644, NULL, NULL));
	assertMakeDir("other", 0755);
	assertMakeDir("other/n", 0755);
	assertEqualInt(0, rename("q", "q_old"));
	assertMakeSymlink("q", "other", 1);
	assertEqualIntA(a, ARCHIVE_FAILED,
	    write_entry(a, "q/n/g", AE_IFREG | 0644, NULL, NULL));
	assertFileNotExists("other/n/g");

	/*
	 * An entry extracted without SECURE_SYMLINKS (so without a
	 * walk of its own) removes a directory that the previous walk
	 * passed through.  Then the name becomes a symlink to a new
	 * directory, which might reuse the old one's inode number.
	 */
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "s/t", AE_IFDIR | 0755, NULL, NULL));
	/* Walks through s/t, but creates nothing inside it. */
	assertEqualIntA(a, ARCHIVE_FAILED,
	    write_entry(a, "s/t/v", AE_IFREG | 0644, NULL, "nonexistent"));
	archive_write_disk_set_options(a, ARCHIVE_EXTRACT_UNLINK);
	assertEqualIntA(a, ARCHIVE_FAILED,
	    write_entry(a, "s/t", AE_IFREG | 0644, NULL, "nonexistent"));
	assertFileNotExists("s/t");
	assertMakeDir("s/w", 0755);
	assertMakeSymlink("s/t", "w", 1);
	archive_write_disk_set_options(a, ARCHIVE_EXTRACT_SECURE_SYMLINKS);
	assertEqualIntA(a, ARCHIVE_FAILED,
	    write_entry(a, "s/t/x", AE_IFREG | 0644, NULL, NULL));
	assertFileNotExists("s/w/x");

	/*
	 * The client changes the working directory between entries,
	 * and in the new directory, the same pathname reaches the same
	 * directory through a symlink.
	 */
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "m/n/f", AE_IFREG | 0644, NULL, NULL));
	/* The dirs exist now, so this walk can go through them. */
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "m/n/f2", AE_IFREG | 0644, NULL, NULL));
	assertMakeDir("m2", 0755);
	assertChdir("m2");
	assertMakeSymlink("m", "../m", 1);
	assertEqualIntA(a, ARCHIVE_FAILED,
	    write_entry(a, "m/n/g", AE_IFREG | 0644, NULL, NULL));
	assertFileNotExists("../m/n/g");
	assertChdir("..");

	/*
	 * Entries extracted without SECURE_SYMLINKS (which may go
	 * through a symlink) must not let a later SECURE_SYMLINKS
	 * check skip that symlink.
	 */
	assertMakeSymlink("p", "m", 1);
	archive_write_disk_set_options(a, 0);
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "p/n/h", AE_IFREG | 0644, NULL, NULL));
	assertIsReg("m/n/h", -1);
	archive_write_disk_set_options(a, ARCHIVE_EXTRACT_SECURE_SYMLINKS);
	assertEqualIntA(a, ARCHIVE_FAILED,
	    write_entry(a, "p/n/i", AE_IFREG | 0644, NULL, NULL));
	assertFileNotExists("m/n/i");

	assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));
#endif
}
