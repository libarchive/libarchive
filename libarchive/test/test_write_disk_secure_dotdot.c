/*-
 * Copyright (c) 2027 Tim Kientzle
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
 * If a pathname goes through a directory that doesn't exist yet and
 * then back out with "..", the symlink checks must still cover the
 * rest of it, since we'll create the missing directory.
 *
 * (Most clients also use SECURE_NODOTDOT, which rejects these.)
 */

#if !defined(_WIN32) || defined(__CYGWIN__)

/* Create an entry with no body. */
static struct archive_entry *
new_entry(const char *path, int mode, const char *symlink,
    const char *hardlink)
{
	struct archive_entry *ae;

	assert((ae = archive_entry_new()) != NULL);
	archive_entry_copy_pathname(ae, path);
	archive_entry_set_mode(ae, mode);
	if (symlink != NULL)
		archive_entry_copy_symlink(ae, symlink);
	if (hardlink != NULL)
		archive_entry_copy_hardlink(ae, hardlink);
	archive_entry_set_size(ae, 0);
	return (ae);
}

/* Write an entry and free it. */
static int
write_and_free(struct archive *a, struct archive_entry *ae)
{
	int r;

	r = archive_write_header(a, ae);
	archive_entry_free(ae);
	(void)archive_write_finish_entry(a);
	return (r);
}

static int
write_entry(struct archive *a, const char *path, int mode,
    const char *symlink, const char *hardlink)
{
	return (write_and_free(a, new_entry(path, mode, symlink, hardlink)));
}

static int
is_symlink(const char *path)
{
	struct stat st;
	return (lstat(path, &st) == 0 && S_ISLNK(st.st_mode));
}

#endif

DEFINE_TEST(test_write_disk_secure_dotdot)
{
#if defined(_WIN32) && !defined(__CYGWIN__)
	skipping("archive_write_disk security checks not supported on Windows");
#else
	static const char * const bad[] = {
		"new1/../sym/leaf",
		"new2/new3/../../sym/leaf",
		"new4/../new5/../sym/leaf",
		"real/new6/../../sym/leaf",
		"new7/../real/../sym/leaf",
		"new8/../sym/sub/leaf",
	};
	struct archive *a;
	size_t i;

	if (!canSymlink()) {
		skipping("Can't test symlinks on this filesystem");
		return;
	}
	assertUmask(022);
	assertMakeDir("outside", 0755);
	assertMakeDir("outside/sub", 0755);
	assertMakeDir("root", 0755);
	assertChdir("root");
	assertMakeDir("real", 0755);

	assert((a = archive_write_disk_new()) != NULL);
	archive_write_disk_set_options(a, ARCHIVE_EXTRACT_SECURE_SYMLINKS);
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "sym", AE_IFLNK | 0755, "../outside", NULL));
	for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
		failure("%s", bad[i]);
		assertEqualIntA(a, ARCHIVE_FAILED,
		    write_entry(a, bad[i], AE_IFREG | 0644, NULL, NULL));
	}
	assertFileNotExists("../outside/leaf");
	assertFileNotExists("../outside/sub/leaf");

	/* The same goes for the source of a hardlink. */
	assertMakeFile("../outside/secret", 0644, "secret");
	assertEqualIntA(a, ARCHIVE_FAILED, write_entry(a, "new13/link",
	    AE_IFREG | 0644, NULL, "new13/../sym/secret"));
	assertFileNotExists("new13/link");

	/*
	 * Checks can resume from the previous entry's path, which must
	 * not hide a symlink either.
	 */
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "real/a/f", AE_IFREG | 0644, NULL, NULL));
	assertEqualIntA(a, ARCHIVE_FAILED, write_entry(a,
	    "real/a/new14/../../../sym/leaf", AE_IFREG | 0644, NULL, NULL));
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "new15/../real/a/g", AE_IFREG | 0644, NULL, NULL));
	assertIsReg("real/a/g", 0644);
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "new15/../real/a/h", AE_IFREG | 0644, NULL, NULL));
	assertIsReg("real/a/h", 0644);
	assertEqualIntA(a, ARCHIVE_FAILED,
	    write_entry(a, "new15/../sym/leaf", AE_IFREG | 0644, NULL, NULL));
	assertFileNotExists("../outside/leaf");

	/* A symlink at the end gets replaced, as usual. */
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "sym2", AE_IFLNK | 0755, "../outside/f", NULL));
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "new9/../sym2", AE_IFREG | 0644, NULL, NULL));
	assertIsReg("sym2", 0644);
	assertFileNotExists("../outside/f");

	/* These are harmless. */
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "new10/../real/f1", AE_IFREG | 0644, NULL, NULL));
	assertIsReg("real/f1", 0644);
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "new11/../new12/f2", AE_IFREG | 0644, NULL, NULL));
	assertIsReg("new12/f2", 0644);
	assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));
#endif
}

/* With UNLINK, we remove symlinks instead. */
DEFINE_TEST(test_write_disk_secure_dotdot_unlink)
{
#if defined(_WIN32) && !defined(__CYGWIN__)
	skipping("archive_write_disk security checks not supported on Windows");
#else
	struct archive *a;

	if (!canSymlink()) {
		skipping("Can't test symlinks on this filesystem");
		return;
	}
	assertUmask(022);
	assertMakeDir("outside", 0755);
	assertMakeDir("root", 0755);
	assertChdir("root");

	assert((a = archive_write_disk_new()) != NULL);
	archive_write_disk_set_options(a, ARCHIVE_EXTRACT_SECURE_SYMLINKS
	    | ARCHIVE_EXTRACT_UNLINK);
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "sym1", AE_IFLNK | 0755, "../outside", NULL));
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "sym2", AE_IFLNK | 0755, "../outside", NULL));
	/* Both of these are in the way. */
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "sym1/../sym2/leaf", AE_IFREG | 0644, NULL, NULL));
	assertFileNotExists("outside/leaf");
	assertFileNotExists("../outside/leaf");
	assertIsReg("sym2/leaf", 0644);
	assert(!is_symlink("sym1"));
	assert(!is_symlink("sym2"));
	assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));
#endif
}

/* With an absolute pathname, ".." leads back to the root. */
DEFINE_TEST(test_write_disk_secure_dotdot_absolute)
{
#if defined(_WIN32) && !defined(__CYGWIN__)
	skipping("archive_write_disk security checks not supported on Windows");
#else
	struct archive *a;
	char *cwd, *path;
	size_t len;

	if (!canSymlink()) {
		skipping("Can't test symlinks on this filesystem");
		return;
	}
	assertUmask(022);
	assertMakeDir("outside", 0755);
	assertMakeDir("root", 0755);
	assertChdir("root");
	assertMakeSymlink("sym", "../outside", 1);
	assert((cwd = getcwd(NULL, 0)) != NULL);
	len = strlen(cwd) + 100;
	assert((path = malloc(len)) != NULL);

	assert((a = archive_write_disk_new()) != NULL);
	archive_write_disk_set_options(a, ARCHIVE_EXTRACT_SECURE_SYMLINKS);
	/* cwd might itself involve a symlink, but that fails too. */
	snprintf(path, len, "%s/new/../sym/leaf", cwd);
	assertEqualIntA(a, ARCHIVE_FAILED,
	    write_entry(a, path, AE_IFREG | 0644, NULL, NULL));
	assertFileNotExists("../outside/leaf");

	/*
	 * This refers to "/sym", not "sym".  (Root could actually
	 * create this, so don't try.)
	 */
	if (geteuid() != 0) {
		assertEqualIntA(a, ARCHIVE_FAILED, write_entry(a,
		    "/libarchive-test-nonexistent/../sym",
		    AE_IFREG | 0644, NULL, NULL));
		failure("Must not remove an unrelated symlink");
		assert(is_symlink("sym"));
	}
	assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));
	free(path);
	free(cwd);
#endif
}
