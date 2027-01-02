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

#ifdef HAVE_SIGNAL_H
#include <signal.h>
#endif

/*
 * Deferred fixups (directory modes, times, file flags, etc.) are
 * applied by pathname when the archive is closed.  A later entry must
 * not be able to redirect a fixup onto some other object by replacing
 * a symlink in that pathname.  A fixup that can't be applied because
 * the name now refers to something else is reported.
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

/*
 * Without SECURE_SYMLINKS, an archive can extract through its own
 * symlink and then replace it.
 */
DEFINE_TEST(test_write_disk_secure_fixup)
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
	assertMakeDir("r1", 0755);
	assertMakeDir("r2", 0755);
	assertMakeDir("r2/d", 0755);

	assert((a = archive_write_disk_new()) != NULL);
	archive_write_disk_set_options(a, 0);
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "link", AE_IFLNK | 0755, "r1", NULL));
	/* A dir with a restrictive mode gets a deferred chmod. */
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "link/d", AE_IFDIR | 0555, NULL, NULL));
	assertIsDir("r1/d", -1);
	/* This one isn't redirected. */
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "plain", AE_IFDIR | 0555, NULL, NULL));
	/* Now point the link somewhere else. */
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "link", AE_IFLNK | 0755, "r2", NULL));
	failure("The skipped fixup should be reported");
	assertEqualIntA(a, ARCHIVE_WARN, archive_write_close(a));
	failure("The warning should name the affected path");
	assert(archive_error_string(a) != NULL &&
	    strstr(archive_error_string(a), "link/d") != NULL);
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));

	failure("The fixup for link/d must not be applied to r2/d");
	assertFileMode("r2/d", 0755);
	failure("Other fixups must still be applied");
	assertFileMode("plain", 0555);

	/* If nothing was redirected, there's nothing to report. */
	assert((a = archive_write_disk_new()) != NULL);
	archive_write_disk_set_options(a, ARCHIVE_EXTRACT_SECURE_SYMLINKS);
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "plain2/d", AE_IFDIR | 0555, NULL, NULL));
	assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));
	assertFileMode("plain2/d", 0555);
#endif
}

/*
 * The same, but with SECURE_SYMLINKS.  The archive can't extract
 * through a symlink, but it can record a fixup for "d/s", remove
 * that (with an entry that removes what's in the way and then
 * fails), and replace the now-empty "d" with a symlink.
 */
DEFINE_TEST(test_write_disk_secure_fixup_secure)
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
	assertMakeDir("victim", 0755);
	assertMakeDir("victim/s", 0700);

	assert((a = archive_write_disk_new()) != NULL);
	archive_write_disk_set_options(a, ARCHIVE_EXTRACT_PERM
	    | ARCHIVE_EXTRACT_SECURE_SYMLINKS | ARCHIVE_EXTRACT_UNLINK);
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "d/s", AE_IFDIR | 0777, NULL, NULL));
	assertEqualIntA(a, ARCHIVE_FAILED,
	    write_entry(a, "d/s", AE_IFREG | 0644, NULL, "nonexistent"));
	assertFileNotExists("d/s");
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "d", AE_IFLNK | 0755, "victim", NULL));
	assert(is_symlink("d"));
	assertEqualIntA(a, ARCHIVE_WARN, archive_write_close(a));
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));
	failure("The fixup for d/s must not be applied to victim/s");
	assertFileMode("victim/s", 0700);
#endif
}

/*
 * File flags that would interfere with the rest of the extraction
 * are also deferred, but that's decided when the entry is finished
 * rather than when it's created.
 */
DEFINE_TEST(test_write_disk_secure_fixup_fflags)
{
#if defined(HAVE_STRUCT_STAT_ST_FLAGS) && defined(HAVE_CHFLAGS) && \
    defined(UF_APPEND)
	struct archive *a;
	struct archive_entry *ae;
	struct stat st;
	int secure;

	if (!canSymlink()) {
		skipping("Can't test symlinks on this filesystem");
		return;
	}
	assertUmask(022);
	assertMakeFile("probe", 0644, "");
	if (chflags("probe", UF_APPEND) != 0) {
		skipping("Can't set file flags on this filesystem");
		return;
	}
	assertEqualInt(0, chflags("probe", 0));

	for (secure = 0; secure <= 1; secure++) {
		assertMakeDir(secure ? "s1" : "s0", 0755);
		assertChdir(secure ? "s1" : "s0");
		assertMakeDir("real", 0755);
		assertMakeDir("victim", 0755);
		assertMakeFile("victim/f", 0644, "");

		assert((a = archive_write_disk_new()) != NULL);
		archive_write_disk_set_options(a, ARCHIVE_EXTRACT_FFLAGS
		    | (secure ? ARCHIVE_EXTRACT_SECURE_SYMLINKS
			| ARCHIVE_EXTRACT_UNLINK : 0));
		if (!secure)
			assertEqualIntA(a, ARCHIVE_OK, write_entry(a, "d",
			    AE_IFLNK | 0755, "real", NULL));
		ae = new_entry("d/f", AE_IFREG | 0644, NULL, NULL);
		archive_entry_set_fflags(ae, UF_APPEND, 0);
		assertEqualIntA(a, ARCHIVE_OK, write_and_free(a, ae));
		if (secure)
			assertEqualIntA(a, ARCHIVE_FAILED, write_entry(a,
			    "d/f", AE_IFREG | 0644, NULL, "nonexistent"));
		assertEqualIntA(a, ARCHIVE_OK,
		    write_entry(a, "d", AE_IFLNK | 0755, "victim", NULL));
		assertEqualIntA(a, ARCHIVE_WARN, archive_write_close(a));
		assertEqualInt(ARCHIVE_OK, archive_write_free(a));

		assertEqualInt(0, lstat("victim/f", &st));
		failure("Flags for d/f must not be applied to victim/f"
		    " (secure=%d)", secure);
		assertEqualInt(0, st.st_flags & UF_APPEND);
		/* Otherwise we couldn't clean up after the test. */
		(void)chflags("victim/f", 0);
		assertChdir("..");
	}

	/*
	 * Flags must still be applied when nothing was redirected,
	 * including to a file that's renamed into place and to
	 * objects that we don't have open.
	 */
	assertMakeFile("safe", 0644, "old");
	assert((a = archive_write_disk_new()) != NULL);
	archive_write_disk_set_options(a, ARCHIVE_EXTRACT_FFLAGS
	    | ARCHIVE_EXTRACT_SECURE_SYMLINKS | ARCHIVE_EXTRACT_SAFE_WRITES);
	ae = new_entry("safe", AE_IFREG | 0644, NULL, NULL);
	archive_entry_set_fflags(ae, UF_APPEND, 0);
	assertEqualIntA(a, ARCHIVE_OK, write_and_free(a, ae));
	ae = new_entry("dir", AE_IFDIR | 0755, NULL, NULL);
	archive_entry_set_fflags(ae, UF_APPEND, 0);
	assertEqualIntA(a, ARCHIVE_OK, write_and_free(a, ae));
	assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));
	assertEqualInt(0, lstat("safe", &st));
	assertEqualInt(UF_APPEND, st.st_flags & UF_APPEND);
	assertEqualInt(0, lstat("dir", &st));
	assertEqualInt(UF_APPEND, st.st_flags & UF_APPEND);
	(void)chflags("safe", 0);
	(void)chflags("dir", 0);
#else
	skipping("Platform doesn't support chflags()");
#endif
}

/*
 * If an entry can't be created, then it has nothing to fix up.
 * ACLs on directories are deferred before we try to create them.
 */
DEFINE_TEST(test_write_disk_secure_fixup_failed)
{
#if defined(_WIN32) && !defined(__CYGWIN__)
	skipping("archive_write_disk security checks not supported on Windows");
#else
	struct archive *a;
	struct archive_entry *ae;

	if (!canSymlink()) {
		skipping("Can't test symlinks on this filesystem");
		return;
	}
	assertUmask(022);
	assertMakeDir("victim", 0755);
	assertMakeDir("victim/s", 0700);

	assert((a = archive_write_disk_new()) != NULL);
	archive_write_disk_set_options(a, ARCHIVE_EXTRACT_ACL);
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "d", AE_IFLNK | 0755, "missing", NULL));
	ae = new_entry("d/s", AE_IFDIR | 0755, NULL, NULL);
	assertEqualInt(ARCHIVE_OK, archive_entry_acl_add_entry(ae,
	    ARCHIVE_ENTRY_ACL_TYPE_ALLOW, ARCHIVE_ENTRY_ACL_READ_DATA,
	    ARCHIVE_ENTRY_ACL_USER, 1, NULL));
	assertEqualIntA(a, ARCHIVE_FAILED, write_and_free(a, ae));
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "d", AE_IFLNK | 0755, "victim", NULL));
	failure("There should be no fixup for d/s, so nothing to report");
	assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));

	/* This only notices on platforms with NFSv4-style ACLs. */
	assert((a = archive_read_disk_new()) != NULL);
	assert((ae = archive_entry_new()) != NULL);
	archive_entry_copy_pathname(ae, "victim/s");
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_disk_entry_from_file(a, ae, -1, NULL));
	failure("The ACL for d/s must not be applied to victim/s");
	assertEqualInt(0, archive_entry_acl_count(ae,
	    ARCHIVE_ENTRY_ACL_TYPE_ALLOW));
	archive_entry_free(ae);
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
#endif
}

/*
 * An archive can have more than one entry for the same file.  If a
 * later entry replaces the file, then the fixup for the earlier one
 * is obsolete, and that's not worth a warning.
 */
DEFINE_TEST(test_write_disk_secure_fixup_duplicate)
{
#if defined(_WIN32) && !defined(__CYGWIN__)
	skipping("archive_write_disk security checks not supported on Windows");
#else
	struct archive *a;
	struct archive_entry *ae;

	assertUmask(022);
	assert((a = archive_write_disk_new()) != NULL);
	archive_write_disk_set_options(a, ARCHIVE_EXTRACT_FFLAGS
	    | ARCHIVE_EXTRACT_SECURE_SYMLINKS | ARCHIVE_EXTRACT_UNLINK);
	/* This is recorded even if we don't have permission to set it. */
	ae = new_entry("d/f", AE_IFREG | 0644, NULL, NULL);
	archive_entry_copy_fflags_text(ae, "sappnd");
	assertEqualIntA(a, ARCHIVE_OK, write_and_free(a, ae));
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "d/f", AE_IFREG | 0644, NULL, NULL));
	/* Likewise for a directory. */
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "s", AE_IFDIR | 0555, NULL, NULL));
	assertEqualIntA(a, ARCHIVE_FAILED,
	    write_entry(a, "s", AE_IFREG | 0644, NULL, "nonexistent"));
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "s", AE_IFDIR | 0755, NULL, NULL));
	/* The name might not be in its simplest form. */
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "t/.", AE_IFDIR | 0555, NULL, NULL));
	assertEqualIntA(a, ARCHIVE_FAILED,
	    write_entry(a, "t", AE_IFREG | 0644, NULL, "nonexistent"));
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "t/.", AE_IFDIR | 0755, NULL, NULL));
	assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));
	assertFileMode("s", 0755);
	assertFileMode("t", 0755);
#endif
}

/*
 * Many filesystems reuse the inode number of an object as soon as it's
 * removed, so a replacement can look just like the original.  (On other
 * filesystems, this passes trivially.)
 */
DEFINE_TEST(test_write_disk_secure_fixup_replaced)
{
#if defined(_WIN32) && !defined(__CYGWIN__)
	skipping("archive_write_disk security checks not supported on Windows");
#else
	static const int flags[] = {
		0,
		ARCHIVE_EXTRACT_UNLINK,
		ARCHIVE_EXTRACT_SAFE_WRITES,
		ARCHIVE_EXTRACT_SECURE_SYMLINKS
	};
	struct archive *a;
	struct archive_entry *ae;
	char dir[16];
	size_t i;
#if defined(HAVE_STRUCT_STAT_ST_FLAGS) && defined(UF_IMMUTABLE)
	int have_flags;

	/* Does this filesystem support flags? */
	assertMakeFile("probe", 0644, "");
	have_flags = (chflags("probe", UF_IMMUTABLE) == 0);
	chflags("probe", 0);
#endif

	assertUmask(022);
	for (i = 0; i < sizeof(flags) / sizeof(flags[0]); i++) {
		snprintf(dir, sizeof(dir), "t%d", (int)i);
		assertMakeDir(dir, 0755);
		assertChdir(dir);
		assert((a = archive_write_disk_new()) != NULL);
		archive_write_disk_set_options(a,
		    ARCHIVE_EXTRACT_FFLAGS | flags[i]);

		/* A directory replaced by a file, and then a directory. */
		assertEqualIntA(a, ARCHIVE_OK,
		    write_entry(a, "d", AE_IFDIR | 0555, NULL, NULL));
		assertEqualIntA(a, ARCHIVE_OK,
		    write_entry(a, "d", AE_IFREG | 0644, NULL, NULL));
		assertEqualIntA(a, ARCHIVE_OK,
		    write_entry(a, "d", AE_IFDIR | 0755, NULL, NULL));

		/* A file replaced by other files. */
		ae = new_entry("f", AE_IFREG | 0644, NULL, NULL);
		archive_entry_copy_fflags_text(ae, "uchg");
		assertEqualIntA(a, ARCHIVE_OK, write_and_free(a, ae));
		assertEqualIntA(a, ARCHIVE_OK,
		    write_entry(a, "f", AE_IFREG | 0644, NULL, NULL));
		assertEqualIntA(a, ARCHIVE_OK,
		    write_entry(a, "f", AE_IFREG | 0644, NULL, NULL));

		/*
		 * The same, by way of a directory created
		 * implicitly.  (SECURE_SYMLINKS doesn't allow this.)
		 */
		if ((flags[i] & ARCHIVE_EXTRACT_SECURE_SYMLINKS) == 0) {
			ae = new_entry("g", AE_IFREG | 0644, NULL, NULL);
			archive_entry_copy_fflags_text(ae, "uchg");
			assertEqualIntA(a, ARCHIVE_OK, write_and_free(a, ae));
			assertEqualIntA(a, ARCHIVE_OK,
			    write_entry(a, "g/h", AE_IFDIR | 0755, NULL, NULL));
			assertEqualInt(0, rmdir("g/h"));
			assertEqualIntA(a, ARCHIVE_OK,
			    write_entry(a, "g", AE_IFREG | 0644, NULL, NULL));
		}

		if (canSymlink()) {
			/* By way of a symlink. */
			ae = new_entry("s", AE_IFREG | 0644, NULL, NULL);
			archive_entry_copy_fflags_text(ae, "uchg");
			assertEqualIntA(a, ARCHIVE_OK, write_and_free(a, ae));
			assertEqualIntA(a, ARCHIVE_OK, write_entry(a, "s",
			    AE_IFLNK | 0755, "nonexistent", NULL));
			assertEqualIntA(a, ARCHIVE_OK, write_entry(a, "s",
			    AE_IFREG | 0644, NULL, NULL));

			/* A symlink replaced by another symlink. */
			ae = new_entry("l", AE_IFLNK | 0755, "one", NULL);
			archive_entry_copy_fflags_text(ae, "uchg");
			assertEqualIntA(a, ARCHIVE_OK, write_and_free(a, ae));
			assertEqualIntA(a, ARCHIVE_OK, write_entry(a, "l",
			    AE_IFLNK | 0755, "two", NULL));
		}

		/* If it still has another name, it's not gone. */
		ae = new_entry("k", AE_IFREG | 0644, NULL, NULL);
		archive_entry_copy_fflags_text(ae, "uchg");
		assertEqualIntA(a, ARCHIVE_OK, write_and_free(a, ae));
		assertEqualIntA(a, ARCHIVE_OK,
		    write_entry(a, "k2", AE_IFREG | 0644, NULL, "k"));
		assertEqualIntA(a, ARCHIVE_OK,
		    write_entry(a, "k2", AE_IFREG | 0644, NULL, NULL));

		assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
		assertEqualInt(ARCHIVE_OK, archive_write_free(a));

		failure("options 0x%x", flags[i]);
		assertFileMode("d", 0755);
#if defined(HAVE_STRUCT_STAT_ST_FLAGS) && defined(UF_IMMUTABLE)
		{
			static const char * const names[] =
			    { "f", "g", "s", "k2" };
			struct stat st;
			size_t j;

			/* Only the original "k" still has its flag. */
			if (have_flags) {
				failure("options 0x%x", flags[i]);
				assertEqualInt(0, lstat("k", &st));
				assert((st.st_flags & UF_IMMUTABLE) != 0);
			}
			chflags("k", 0);
			for (j = 0; j < 4; j++) {
				if (lstat(names[j], &st) != 0)
					continue;
				failure("options 0x%x, %s", flags[i], names[j]);
				assert((st.st_flags & UF_IMMUTABLE) == 0);
				/* So that it can be cleaned up. */
				chflags(names[j], 0);
			}
#ifdef HAVE_LCHFLAGS
			if (lstat("l", &st) == 0) {
				failure("options 0x%x, l", flags[i]);
				assert((st.st_flags & UF_IMMUTABLE) == 0);
				lchflags("l", 0);
			}
#endif
		}
#endif
		assertChdir("..");
	}
#endif
}

/*
 * When we create a parent directory that has no entry of its own, its
 * final mode is also deferred.
 */
DEFINE_TEST(test_write_disk_secure_fixup_implicit)
{
#if defined(_WIN32) && !defined(__CYGWIN__)
	skipping("archive_write_disk security checks not supported on Windows");
#else
	struct archive *a;

	if (!canSymlink()) {
		skipping("Can't test symlinks on this filesystem");
		return;
	}
	assertUmask(0);
	assertMakeDir("r1", 0755);
	assertMakeDir("r2", 0755);
	assertMakeDir("r2/i", 0700);

	assert((a = archive_write_disk_new()) != NULL);
	archive_write_disk_set_options(a, 0);
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "plain/f", AE_IFREG | 0644, NULL, NULL));
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "link", AE_IFLNK | 0755, "r1", NULL));
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "link/i/f", AE_IFREG | 0644, NULL, NULL));
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "link", AE_IFLNK | 0755, "r2", NULL));
	assertEqualIntA(a, ARCHIVE_WARN, archive_write_close(a));
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));
	failure("Implicit directories should obey the umask");
	assertFileMode("plain", 0777);
	failure("The fixup for link/i must not be applied to r2/i");
	assertFileMode("r2/i", 0700);
#endif
}

/*
 * The top directory has to be fixed up after everything in it, even
 * names that sort before ".".
 */
DEFINE_TEST(test_write_disk_secure_fixup_top)
{
#if defined(_WIN32) && !defined(__CYGWIN__)
	skipping("archive_write_disk security checks not supported on Windows");
#else
	struct archive *a;
	int fd;

	assertUmask(022);
	assertMakeDir("top", 0755);
	/* We won't be able to use ".." at the end. */
	assert((fd = open(".", O_RDONLY)) >= 0);
	assertChdir("top");
	assert((a = archive_write_disk_new()) != NULL);
	archive_write_disk_set_options(a, ARCHIVE_EXTRACT_PERM
	    | ARCHIVE_EXTRACT_SECURE_SYMLINKS);
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "./", AE_IFDIR | 0600, NULL, NULL));
	assertChmod(".", 0755);
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "./-d", AE_IFDIR | 0500, NULL, NULL));
	assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));
	assertEqualInt(0, fchdir(fd));
	close(fd);
	assertFileMode("top", 0600);
	assertChmod("top", 0755);
	assertFileMode("top/-d", 0500);
#endif
}

/*
 * If a directory was first created implicitly, its own entry still
 * decides the final mode.
 */
DEFINE_TEST(test_write_disk_secure_fixup_implicit_explicit)
{
#if defined(_WIN32) && !defined(__CYGWIN__)
	skipping("archive_write_disk security checks not supported on Windows");
#else
	static const struct {
		const char *child, *entry, *dir;
		int mode;
	} t[] = {
		{ "d1/f", "d1", "d1", 0700 },
		{ "d2/f", "d2/", "d2", 0700 },
		/* Same as the temporary mode for implicit directories. */
		{ "d3/f", "d3", "d3", 0775 },
		{ "d4/f", "d4/", "d4", 0775 },
		{ "d5/s/f", "d5/", "d5", 0500 },
		{ "d6/f", "d6/.", "d6", 0700 },
		{ "-d7/f", "./-d7", "-d7", 0700 },
	};
	struct archive *a;
	size_t i;

	assertUmask(0);
	assert((a = archive_write_disk_new()) != NULL);
	archive_write_disk_set_options(a, ARCHIVE_EXTRACT_PERM
	    | ARCHIVE_EXTRACT_SECURE_SYMLINKS);
	for (i = 0; i < sizeof(t) / sizeof(t[0]); i++) {
		assertEqualIntA(a, ARCHIVE_OK, write_entry(a, t[i].child,
		    AE_IFREG | 0644, NULL, NULL));
		assertEqualIntA(a, ARCHIVE_OK, write_entry(a, t[i].entry,
		    AE_IFDIR | t[i].mode, NULL, NULL));
	}
	assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));
	for (i = 0; i < sizeof(t) / sizeof(t[0]); i++)
		assertFileMode(t[i].dir, t[i].mode);
	assertFileMode("d5/s", 0777);
	/* So that it can be cleaned up. */
	assertChmod("d5", 0700);
#endif
}

#if defined(HAVE_MKFIFO) && defined(HAVE_SIGACTION)
static volatile sig_atomic_t alarm_fired;

static void
handle_alarm(int sig)
{
	(void)sig; /* UNUSED */
	alarm_fired = 1;
}
#endif

/*
 * If a file with a fixup was replaced by a FIFO, then opening it
 * would block.
 */
DEFINE_TEST(test_write_disk_secure_fixup_fifo)
{
#if defined(HAVE_MKFIFO) && defined(HAVE_SIGACTION)
	struct archive *a;
	struct archive_entry *ae;
	struct sigaction sa, old_sa;

	assertUmask(022);
	assert((a = archive_write_disk_new()) != NULL);
	archive_write_disk_set_options(a, ARCHIVE_EXTRACT_FFLAGS
	    | ARCHIVE_EXTRACT_SECURE_SYMLINKS);
	ae = new_entry("f", AE_IFREG | 0644, NULL, NULL);
	archive_entry_copy_fflags_text(ae, "sappnd");
	assertEqualIntA(a, ARCHIVE_OK, write_and_free(a, ae));
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "f", AE_IFIFO | 0644, NULL, NULL));

	/* Without SA_RESTART, this interrupts a blocked open(). */
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = handle_alarm;
	sigemptyset(&sa.sa_mask);
	assertEqualInt(0, sigaction(SIGALRM, &sa, &old_sa));
	alarm_fired = 0;
	alarm(5);
	assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
	alarm(0);
	assertEqualInt(0, sigaction(SIGALRM, &old_sa, NULL));
	failure("Close blocked trying to open a FIFO");
	assertEqualInt(0, alarm_fired);
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));
#else
	skipping("Platform doesn't support FIFOs");
#endif
}

/*
 * Setting deferred flags must not involve the flags of (or even
 * depend on the existence of) the last file extracted.
 */
DEFINE_TEST(test_write_disk_secure_fixup_fflags_stat)
{
#if defined(HAVE_STRUCT_STAT_ST_FLAGS) && defined(HAVE_CHFLAGS) && \
    defined(UF_APPEND) && defined(UF_NODUMP)
	struct archive *a;
	struct archive_entry *ae;
	struct stat st;
	int removed;

	assertUmask(022);
	assertMakeFile("probe", 0644, "");
	if (chflags("probe", UF_APPEND) != 0) {
		skipping("Can't set file flags on this filesystem");
		return;
	}
	assertEqualInt(0, chflags("probe", 0));

	for (removed = 0; removed <= 1; removed++) {
		assert((a = archive_write_disk_new()) != NULL);
		archive_write_disk_set_options(a, ARCHIVE_EXTRACT_FFLAGS
		    | ARCHIVE_EXTRACT_SECURE_SYMLINKS);
		ae = new_entry("first", AE_IFREG | 0644, NULL, NULL);
		archive_entry_set_fflags(ae, UF_APPEND, 0);
		assertEqualIntA(a, ARCHIVE_OK, write_and_free(a, ae));
		ae = new_entry("last", AE_IFREG | 0644, NULL, NULL);
		archive_entry_set_fflags(ae, UF_NODUMP, 0);
		assertEqualIntA(a, ARCHIVE_OK, write_and_free(a, ae));
		if (removed)
			assertEqualInt(0, unlink("last"));
		assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
		assertEqualInt(ARCHIVE_OK, archive_write_free(a));
		assertEqualInt(0, lstat("first", &st));
		failure("removed=%d", removed);
		assertEqualInt(UF_APPEND,
		    st.st_flags & (UF_APPEND | UF_NODUMP));
		assertEqualInt(0, chflags("first", 0));
	}
#else
	skipping("Platform doesn't support chflags()");
#endif
}

/* If there's more than one problem, report the first. */
DEFINE_TEST(test_write_disk_secure_fixup_message)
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
	assertMakeDir("r1", 0755);
	assertMakeDir("r2", 0755);
	assertMakeDir("r2/d1", 0755);
	assertMakeDir("r2/d2", 0755);
	assert((a = archive_write_disk_new()) != NULL);
	archive_write_disk_set_options(a, 0);
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "link", AE_IFLNK | 0755, "r1", NULL));
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "link/d1", AE_IFDIR | 0555, NULL, NULL));
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "link/d2", AE_IFDIR | 0555, NULL, NULL));
	assertEqualIntA(a, ARCHIVE_OK,
	    write_entry(a, "link", AE_IFLNK | 0755, "r2", NULL));
	assertEqualIntA(a, ARCHIVE_WARN, archive_write_close(a));
	/* Fixups are applied in reverse order. */
	assert(archive_error_string(a) != NULL &&
	    strstr(archive_error_string(a), "link/d2") != NULL);
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));
	assertFileMode("r2/d1", 0755);
	assertFileMode("r2/d2", 0755);
#endif
}
