/*-
 * Copyright (c) 2026 François Degros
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

/* A gzip-compressed tar archive. */
static unsigned char archive[] = {
31,139,8,0,222,'C','p','C',0,3,211,'c',160,'=','0','0','0','0','7','5','U',
0,210,134,230,166,6,200,'4',28,'(',24,26,24,27,155,24,152,24,154,27,155,')',
24,24,26,152,154,25,'2','(',152,210,193,'m',12,165,197,'%',137,'E','@',167,
148,'d',230,226,'U','G','H',30,234,15,'8','=',10,'F',193,'(',24,5,131,28,
0,0,29,172,5,240,0,6,0,0};

#if defined(_WIN32) && !defined(__CYGWIN__)
#define ABSOLUTE_DIR "C:\\bin"
#else
#define ABSOLUTE_DIR "/usr/bin"
#endif

static void
check_set(const char *const *dirs, size_t count, int expected)
{
	struct archive *a;

	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, expected,
	    archive_read_set_program_search_dirs(a, dirs, count));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
}

#if !defined(_WIN32) || defined(__CYGWIN__)
/*
 * Opens the archive through the external program 'cmd'.  The directories
 * are set only if 'count' is not negative.
 */
static void
check_open(const char *const *dirs, int count, const char *cmd, int expected)
{
	struct archive *a;
	struct archive_entry *ae;

	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_filter_none(a));
	if (count >= 0)
		assertEqualIntA(a, ARCHIVE_OK,
		    archive_read_set_program_search_dirs(a, dirs, count));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_support_filter_program(a, cmd));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_all(a));
	assertEqualIntA(a, expected,
	    archive_read_open_memory(a, archive, sizeof(archive)));
	if (expected == ARCHIVE_OK) {
		assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
		assertEqualInt(ARCHIVE_FILTER_PROGRAM, archive_filter_code(a, 0));
	}
	assertEqualIntA(a, ARCHIVE_OK, archive_read_close(a));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
}
#endif

DEFINE_TEST(test_archive_read_set_program_search_dirs)
{
	struct archive *a;
	const char *absolute[] = { ABSOLUTE_DIR };
	const char *mixed[] = { ABSOLUTE_DIR, "", NULL, "relative", "./dir" };
	const char *ignored[] = { "", NULL, "relative" };
#if !defined(_WIN32) || defined(__CYGWIN__)
	const char *old_path;
	char *saved_path = NULL;
	char cwd[4096], good[4200], bad[4200], empty[4200], isdir[4200];
	char new_path[8400];
	char absolute_cmd[4300];
	const char *dirs[3];
#endif

	/* No directory at all is valid. */
	check_set(NULL, 0, ARCHIVE_OK);
	check_set(absolute, 0, ARCHIVE_OK);

	/* An absolute directory is valid. */
	check_set(absolute, 1, ARCHIVE_OK);

	/* Empty, NULL and relative directories are ignored with a warning. */
	check_set(mixed, 5, ARCHIVE_WARN);
	check_set(ignored, 3, ARCHIVE_WARN);

	/* A NULL list with a count is a programmer error. */
	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_support_filter_program(a, "gzip -d"));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_all(a));
	assertEqualIntA(a, ARCHIVE_FATAL,
	    archive_read_set_program_search_dirs(a, NULL, 1));
	/* The handle is unusable, so that PATH can't be used by mistake. */
	assertEqualIntA(a, ARCHIVE_FATAL,
	    archive_read_open_memory(a, archive, sizeof(archive)));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));

	/* A second call replaces the first one. */
	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_set_program_search_dirs(a, absolute, 1));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_set_program_search_dirs(a, NULL, 0));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));

#if defined(_WIN32) && !defined(__CYGWIN__)
	skipping("The lookup in the directories is only tested on POSIX");
#else
	if (!canGzip()) {
		skipping("Can't run gzip program on this platform");
		return;
	}
	assert(getcwd(cwd, sizeof(cwd)) != NULL);
	snprintf(good, sizeof(good), "%s/good", cwd);
	snprintf(bad, sizeof(bad), "%s/bad", cwd);
	snprintf(empty, sizeof(empty), "%s/empty", cwd);
	snprintf(isdir, sizeof(isdir), "%s/isdir", cwd);
	snprintf(absolute_cmd, sizeof(absolute_cmd), "%s/good/mygunzip", cwd);

	/* "good" has a program, "bad" has one that is not executable. */
	assertMakeDir("good", 0755);
	assertMakeFile("good/mygunzip", 0755, "#!/bin/sh\nexec gzip -d\n");
	assertMakeDir("bad", 0755);
	assertMakeFile("bad/mygunzip", 0644, "#!/bin/sh\nexec gzip -d\n");
	assertMakeDir("empty", 0755);
	assertMakeDir("isdir", 0755);
	assertMakeDir("isdir/mygunzip", 0755);

	/* The program is not in PATH. */
	check_open(NULL, -1, "mygunzip", ARCHIVE_FATAL);

	/* It is found in the directory that has it. */
	dirs[0] = good;
	check_open(dirs, 1, "mygunzip", ARCHIVE_OK);

	/* The other directories are skipped, as are files that can't run. */
	dirs[0] = empty;
	dirs[1] = bad;
	dirs[2] = good;
	check_open(dirs, 3, "mygunzip", ARCHIVE_OK);
	dirs[0] = isdir;
	dirs[1] = bad;
	check_open(dirs, 3, "mygunzip", ARCHIVE_OK);

	/* It is not found elsewhere. */
	check_open(dirs, 2, "mygunzip", ARCHIVE_FATAL);
	dirs[0] = empty;
	check_open(dirs, 1, "mygunzip", ARCHIVE_FATAL);

	/* No directory means that no program is found by name. */
	check_open(NULL, 0, "mygunzip", ARCHIVE_FATAL);

	/* PATH is used if there is no call, and ignored if there is one. */
	old_path = getenv("PATH");
	if (old_path != NULL)
		saved_path = strdup(old_path);
	/* The program is in the first directory, and it needs gzip. */
	snprintf(new_path, sizeof(new_path), "%s:%s", good,
	    saved_path != NULL ? saved_path : "/usr/bin:/bin");
	assertEqualInt(0, setenv("PATH", new_path, 1));
	check_open(NULL, -1, "mygunzip", ARCHIVE_OK);
	dirs[0] = empty;
	check_open(dirs, 1, "mygunzip", ARCHIVE_FATAL);
	check_open(NULL, 0, "mygunzip", ARCHIVE_FATAL);
	if (saved_path != NULL) {
		assertEqualInt(0, setenv("PATH", saved_path, 1));
		free(saved_path);
	} else
		assertEqualInt(0, unsetenv("PATH"));

	/* A program given with a directory is not looked up. */
	check_open(NULL, 0, absolute_cmd, ARCHIVE_OK);
	dirs[0] = empty;
	check_open(dirs, 1, absolute_cmd, ARCHIVE_OK);
	check_open(dirs, 1, "good/mygunzip", ARCHIVE_OK);
#endif
}
