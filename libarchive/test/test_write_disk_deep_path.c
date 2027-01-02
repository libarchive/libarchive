/*-
 * Copyright (c) 2026 Manoj Kumar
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

#if defined(PATH_MAX) && (!defined(_WIN32) || defined(__CYGWIN__))

#include <limits.h>

/*
 * Build a relative pathname of at least PATH_MAX bytes whose final
 * component is `leaf`.  Directory names stay well under NAME_MAX.
 */
static int
build_long_pathname(char *path, size_t path_size, const char *leaf)
{
	size_t len = 0;
	const size_t component = 180;

	if (path_size < (size_t)PATH_MAX + strlen(leaf) + 2)
		return (-1);

	path[0] = '\0';
	while (len + 1 < (size_t)PATH_MAX) {
		if (len > 0) {
			if (len + 1 >= path_size)
				return (-1);
			path[len++] = '/';
		}
		if (len + component >= path_size)
			return (-1);
		memset(path + len, 'd', component);
		len += component;
		path[len] = '\0';
	}
	if (len + 1 + strlen(leaf) + 1 > path_size)
		return (-1);
	path[len++] = '/';
	memcpy(path + len, leaf, strlen(leaf) + 1);
	return (0);
}

/*
 * Walk `path` one component at a time.  A single lookup of a pathname
 * longer than PATH_MAX fails with ENAMETOOLONG.
 */
static int
chdir_to_parent(const char *path)
{
	char component[256];
	const char *slash;

	while ((slash = strchr(path, '/')) != NULL) {
		size_t n = (size_t)(slash - path);
		if (n == 0 || n >= sizeof(component))
			return (-1);
		memcpy(component, path, n);
		component[n] = '\0';
		if (chdir(component) != 0)
			return (-1);
		path = slash + 1;
	}
	return (0);
}

/*
 * Mirror edit_deep_directories(): the shortened name is the suffix left
 * after walking back from PATH_MAX - 8 to a slash.
 */
static const char *
shortened_suffix(const char *path)
{
	const char *tail = path;

	while (strlen(tail) >= (size_t)PATH_MAX) {
		const char *slash = tail + PATH_MAX - 8;
		while (slash > tail && *slash != '/')
			slash--;
		if (slash <= tail)
			return (tail);
		tail = slash + 1;
	}
	return (tail);
}

static int
make_parent_dirs(const char *path)
{
	char *copy = strdup(path);
	char *slash;

	if (copy == NULL)
		return (-1);
	for (slash = copy; *slash != '\0'; slash++) {
		if (*slash != '/')
			continue;
		*slash = '\0';
		if (mkdir(copy, 0755) != 0 && errno != EEXIST) {
			free(copy);
			return (-1);
		}
		*slash = '/';
	}
	free(copy);
	return (0);
}

#endif

/*
 * edit_deep_directories() shortens a->name while the extractor chdirs
 * into a prefix of a pathname longer than PATH_MAX.  The working
 * directory is restored afterwards, but the shortened name used to be
 * left in place.  finish_entry() then applied mode and timestamps to
 * whatever object that suffix named in the extraction root.
 *
 * Extracting a long symlink whose suffix matches an existing file must
 * leave that file alone and must still restore the symlink's metadata.
 */
DEFINE_TEST(test_write_disk_deep_path)
{
#if !defined(PATH_MAX) || (defined(_WIN32) && !defined(__CYGWIN__))
	skipping("PATH_MAX deep-directory extraction is POSIX-only");
#else
	struct archive *a;
	struct archive_entry *ae;
	struct stat st;
	char *path;
	char *cwd;
	const char *leaf = "victim.txt";
	const char *decoy;

	if (!canSymlink()) {
		skipping("Symlinks not supported");
		return;
	}

	path = malloc((size_t)PATH_MAX + 512);
	assert(path != NULL);
	assertEqualInt(0, build_long_pathname(path, (size_t)PATH_MAX + 512,
	    leaf));
	assert(strlen(path) >= (size_t)PATH_MAX);

	/*
	 * Existing file at the suffix edit_deep_directories() leaves in
	 * a->name.  After the working directory is restored, metadata
	 * updates used to land on this object.
	 */
	decoy = shortened_suffix(path);
	assert(strcmp(decoy, path) != 0);
	assertEqualInt(0, make_parent_dirs(decoy));
	assertMakeFile(decoy, 0600, "VICTIM");
	assertChmod(decoy, 0600);
	assertUtimes(decoy, 123456789, 0, 123456789, 0);

	assert((a = archive_write_disk_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_write_disk_set_options(a,
		ARCHIVE_EXTRACT_TIME | ARCHIVE_EXTRACT_PERM |
		ARCHIVE_EXTRACT_SECURE_SYMLINKS |
		ARCHIVE_EXTRACT_SECURE_NODOTDOT));

	assert((ae = archive_entry_new()) != NULL);
	archive_entry_copy_pathname(ae, path);
	archive_entry_set_filetype(ae, AE_IFLNK);
	archive_entry_copy_symlink(ae, "archive-target");
	archive_entry_set_perm(ae, 0777);
	archive_entry_set_mtime(ae, 1700000000, 0);
	archive_entry_set_atime(ae, 1700000000, 0);
	assertEqualIntA(a, ARCHIVE_OK, archive_write_header(a, ae));
	assertEqualIntA(a, ARCHIVE_OK, archive_write_finish_entry(a));
	archive_entry_free(ae);
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));

	/* The unrelated file named by the shortened suffix must be unchanged. */
	assertEqualInt(0, lstat(decoy, &st));
	assert(S_ISREG(st.st_mode));
	assertEqualInt(0600, st.st_mode & 0777);
	assertEqualInt(123456789, st.st_mtime);
	assertFileContents("VICTIM", 6, decoy);

	/* The archive symlink itself must exist at the long pathname. */
	cwd = getcwd(NULL, 0);
	assert(cwd != NULL);
	assertEqualInt(0, chdir_to_parent(path));
	assertEqualInt(0, lstat(leaf, &st));
	assert(S_ISLNK(st.st_mode));
	assertEqualInt(1700000000, st.st_mtime);
	assertEqualInt(0, chdir(cwd));
	free(cwd);
	free(path);
#endif
}
