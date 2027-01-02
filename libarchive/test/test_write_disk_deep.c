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
 * To restore a pathname longer than PATH_MAX, the disk writer changes
 * into an intermediate directory and uses the rest of the pathname
 * from there.  Verify that it never uses that shortened pathname from
 * the original directory, where it can lead to some other object.
 */

#if (!defined(_WIN32) || defined(__CYGWIN__)) && defined(PATH_MAX) && \
    defined(HAVE_FCHDIR)
#define	DEEP_TEST 1

/* The disk writer splits pathnames at this length. */
#define	PREFIX_LEN	(PATH_MAX - 8)

/* Build a directory pathname of exactly PREFIX_LEN bytes, plus 'tail'. */
static char *
deep_path(const char *tail)
{
	char *p;
	size_t i;

	assert((p = malloc(PREFIX_LEN + strlen(tail) + 1)) != NULL);
	/* Otherwise, the result isn't long enough to be split. */
	assert(tail[0] == '\0' || PREFIX_LEN + strlen(tail) >= PATH_MAX);
	for (i = 0; i < PREFIX_LEN; i++)
		p[i] = (i % 200 == 199 && i < PREFIX_LEN - 1) ? '/' : 'a';
	strcpy(p + i, tail);
	return (p);
}

/* Change to the intermediate directory; returns an fd to come back. */
static int
enter_deep_dir(void)
{
	char *p = deep_path("");
	int fd = open(".", O_RDONLY);

	assert(fd >= 0);
	assertEqualInt(0, chdir(p));
	free(p);
	return (fd);
}

static void
leave_deep_dir(int fd)
{
	assertEqualInt(0, fchdir(fd));
	close(fd);
}

static struct archive_entry *
new_entry(const char *path, int mode)
{
	struct archive_entry *ae;

	assert((ae = archive_entry_new()) != NULL);
	archive_entry_copy_pathname(ae, path);
	archive_entry_set_mode(ae, mode);
	return (ae);
}

/* Write an entry and its body. */
static int
write_entry(struct archive *a, struct archive_entry *ae, const char *body)
{
	int r, r2;

	archive_entry_set_size(ae, strlen(body));
	r = archive_write_header(a, ae);
	if (r >= ARCHIVE_WARN && body[0] != '\0')
		archive_write_data(a, body, strlen(body));
	r2 = archive_write_finish_entry(a);
	archive_entry_free(ae);
	return (r < r2 ? r : r2);
}

#endif

/*
 * Here, the shortened pathname leads through a symlink to an object
 * outside of the directory that we're extracting to.
 */
DEFINE_TEST(test_write_disk_deep_redirect)
{
#if !defined(DEEP_TEST) || !defined(HAVE_MKFIFO)
	skipping("Deep directories not supported on this platform");
#else
	struct archive *a;
	struct archive_entry *ae;
	struct stat st;
	char *path;
	int fd;

	if (!canSymlink()) {
		skipping("Can't test symlinks on this filesystem");
		return;
	}
	assertUmask(022);
	assertMakeDir("victim", 0755);
	assertMakeFile("victim/some-fifo", 0644, "");
	assertMakeFile("victim/some-file", 0644, "");
	assertMakeDir("root", 0755);
	assertChdir("root");

	assert((a = archive_write_disk_new()) != NULL);
	archive_write_disk_set_options(a, ARCHIVE_EXTRACT_PERM
	    | ARCHIVE_EXTRACT_TIME
	    | ARCHIVE_EXTRACT_FFLAGS
	    | ARCHIVE_EXTRACT_SECURE_SYMLINKS
	    | ARCHIVE_EXTRACT_SECURE_NODOTDOT
	    | ARCHIVE_EXTRACT_SECURE_NOABSOLUTEPATHS);
	ae = new_entry("c", AE_IFLNK | 0755);
	archive_entry_copy_symlink(ae, "../victim");
	assertEqualIntA(a, ARCHIVE_OK, write_entry(a, ae, ""));

	/* We can only set this object's metadata by name. */
	path = deep_path("/c/some-fifo");
	ae = new_entry(path, AE_IFIFO | 0777);
	archive_entry_set_mtime(ae, 100000, 0);
	assertEqualIntA(a, ARCHIVE_OK, write_entry(a, ae, ""));
	free(path);

	/* This flag is deferred until close. */
	path = deep_path("/c/some-file");
	ae = new_entry(path, AE_IFREG | 0777);
	archive_entry_copy_fflags_text(ae, "sappnd");
	assertEqualIntA(a, ARCHIVE_OK, write_entry(a, ae, "body"));
	free(path);

	failure("The flags fixup should not be recorded for c/some-file");
	assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));

	failure("Mode must not be applied outside of the root");
	assertFileMode("../victim/some-fifo", 0644);
	assertEqualInt(0, stat("../victim/some-fifo", &st));
	failure("Time must not be applied outside of the root");
	assert(st.st_mtime != 100000);

	/* It should have been applied to the right object. */
	fd = enter_deep_dir();
	assertEqualInt(0, lstat("c/some-fifo", &st));
	assert(S_ISFIFO(st.st_mode));
	assertEqualInt(0777, st.st_mode & 0777);
	assertEqualInt(100000, st.st_mtime);
	assertFileContents("body", 4, "c/some-file");
	assertFileMode("c/some-file", 0777);
	leave_deep_dir(fd);
#endif
}

/*
 * With SAFE_WRITES, the last step is to rename a temporary file.
 */
DEFINE_TEST(test_write_disk_deep_safe_writes)
{
#if !defined(DEEP_TEST)
	skipping("Deep directories not supported on this platform");
#else
	struct archive *a;
	char *path;
	int fd;

	assertUmask(022);
	path = deep_path("/c/some-file");
	assert((a = archive_write_disk_new()) != NULL);
	archive_write_disk_set_options(a, ARCHIVE_EXTRACT_SAFE_WRITES
	    | ARCHIVE_EXTRACT_SECURE_SYMLINKS);
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, new_entry(path, AE_IFREG | 0644), "old"));
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, new_entry(path, AE_IFREG | 0644), "new"));
	/* The next entry must not be affected. */
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, new_entry("short", AE_IFREG | 0644), "short"));
	assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));
	free(path);

	assertFileContents("short", 5, "short");
	fd = enter_deep_dir();
	assertFileContents("new", 3, "c/some-file");
	assertEqualInt(0, unlink("c/some-file"));
	failure("There should be no temporary files left behind");
	assertEqualInt(0, rmdir("c"));
	leave_deep_dir(fd);
#endif
}
