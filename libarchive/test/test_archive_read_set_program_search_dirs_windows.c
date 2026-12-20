/*-
 * Copyright (c) 2026 0xMRMA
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
 * The lookup that archive_read_set_program_search_dirs() performs on
 * Windows.  test_archive_read_set_program_search_dirs() checks the return
 * values on every platform but skips the lookup itself unless it is POSIX,
 * and the Windows lookup is a separate implementation.
 *
 * What is specific to this platform, and so is what this file is for:
 *
 *  - The directories are UTF-8, so one that the active code page cannot
 *    represent has to work.  That case cannot be expressed through the
 *    narrow SearchPathA() and CreateProcessA() route at all, and it is the
 *    reason the parameter is defined as UTF-8.
 *  - A directory name may contain a semicolon, which is why the lookup
 *    does not hand the list to SearchPathW().
 *  - An entry of the list that is a directory rather than a file is not
 *    the program, and the search goes on to the next entry.
 *  - A file that has the program's name but cannot be run is the program
 *    as far as this lookup is concerned, so the search stops there.  The
 *    POSIX lookup skips such a file and goes on, and the man page says so.
 *  - A name ending in ".bat" or ".cmd" is refused outright, because
 *    CreateProcess() would hand such a file to cmd.exe, which resolves the
 *    name again and so is not bound by the directories.
 *  - A program name with no extension gets ".exe" appended, and so does one
 *    whose last dot-separated suffix is longer than four characters.
 *
 * The filter program is a copy of cmd.exe running "more", which copies its
 * input to its output.  That output becomes the content of the single
 * raw-format entry, so the marker is in the entry only if the copy in the
 * directory under test is what ran: nothing else here produces any output.
 * This is the idiom of test_create_child_environment().
 *
 * The program has to read all of its input, because one that exits without
 * reading it races with libarchive's write of that input.
 */

#if defined(_WIN32) && !defined(__CYGWIN__)

#define MARKER "program-was-found-here"

/* The program reads this and writes it back, so MARKER is in the content of
 * the entry only if the program ran. */
static const char input[] = MARKER "\n";

/*
 * A directory name that no Windows ANSI code page can represent: it mixes
 * Latin-1, Japanese, Cyrillic and Thai, and no single-byte or double-byte
 * code page covers all four.  So this directory can only be named through
 * the UTF-8 value that the new function takes, whatever the machine running
 * the test is configured for.
 *
 * The last two units are a surrogate pair, U+10400, which converts to four
 * UTF-8 bytes and back, so the conversions are not only exercised on the
 * Basic Multilingual Plane.
 */
#define NONASCII L"dir-\x00ef\x65e5\x672c\x0439\x0e01\xd801\xdc00"

/*
 * Converts a wide string to UTF-8.  Returns 0 if it can't.
 */
static int
to_utf8(const wchar_t *w, char *out, int out_size)
{
	return (WideCharToMultiByte(CP_UTF8, 0, w, -1, out, out_size,
	    NULL, NULL) > 0);
}

/*
 * Whether the active code page can represent a wide string without
 * replacing anything.  A process can make UTF-8 its code page, from
 * Windows 10 1903 on, and then it can represent everything.
 */
static int
acp_can_represent(const wchar_t *w)
{
	char buf[1024];
	BOOL used_default = FALSE;
	int n;

	if (GetACP() == CP_UTF8)
		return (1);
	n = WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, w, -1, buf,
	    (int)sizeof(buf), NULL, &used_default);
	return (n > 0 && !used_default);
}

/*
 * Creates a directory under the current one and returns its absolute path,
 * both wide and in UTF-8.  Returns 0 if it can't.
 */
static int
make_dir(const wchar_t *name, wchar_t *wpath, size_t wpath_count,
    char *utf8, int utf8_size)
{
	wchar_t cwd[2048];

	if (_wgetcwd(cwd, (int)(sizeof(cwd) / sizeof(cwd[0]))) == NULL)
		return (0);
	if (_snwprintf(wpath, wpath_count, L"%ls\\%ls", cwd, name) < 0)
		return (0);
	wpath[wpath_count - 1] = L'\0';
	if (!CreateDirectoryW(wpath, NULL) &&
	    GetLastError() != ERROR_ALREADY_EXISTS)
		return (0);
	return (to_utf8(wpath, utf8, utf8_size));
}

/*
 * Puts a copy of cmd.exe in a directory, under a name that is not on PATH.
 * Returns 0 if it can't.
 */
static int
put_program(const wchar_t *wdir, const wchar_t *name)
{
	wchar_t comspec[2048], dest[2200];

	if (GetEnvironmentVariableW(L"COMSPEC", comspec,
	    (DWORD)(sizeof(comspec) / sizeof(comspec[0]))) == 0) {
		UINT n = GetSystemDirectoryW(comspec,
		    (UINT)(sizeof(comspec) / sizeof(comspec[0])));

		if (n == 0 || wcscat_s(comspec, sizeof(comspec) /
		    sizeof(comspec[0]), L"\\cmd.exe") != 0)
			return (0);
	}
	if (_snwprintf(dest, sizeof(dest) / sizeof(dest[0]), L"%ls\\%ls",
	    wdir, name) < 0)
		return (0);
	dest[sizeof(dest) / sizeof(dest[0]) - 1] = L'\0';
	return (CopyFileW(comspec, dest, FALSE) != 0);
}

/*
 * Puts a text file in a directory, under the name a program is looked up
 * by.  Returns 0 if it can't.
 */
static int
put_text_file(const wchar_t *wdir, const wchar_t *name, const char *text)
{
	wchar_t path[2200];
	size_t len = strlen(text);
	HANDLE h;
	DWORD written = 0;
	int ok;

	if (_snwprintf(path, sizeof(path) / sizeof(path[0]), L"%ls\\%ls",
	    wdir, name) < 0)
		return (0);
	path[sizeof(path) / sizeof(path[0]) - 1] = L'\0';
	h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
	    FILE_ATTRIBUTE_NORMAL, NULL);
	if (h == INVALID_HANDLE_VALUE)
		return (0);
	ok = WriteFile(h, text, (DWORD)len, &written, NULL) &&
	    written == len;
	CloseHandle(h);
	return (ok);
}

/*
 * Prepends a directory to PATH, and hands back the old value so the caller
 * can put it back.  CreateProcessW() gives the child no environment of its
 * own, so it is this process's PATH that cmd.exe ends up searching.
 * Returns 0 if it can't.
 */
static int
path_prepend(const wchar_t *wdir, wchar_t **saved)
{
	wchar_t *old = NULL, *updated;
	size_t count;
	DWORD n;

	*saved = NULL;
	n = GetEnvironmentVariableW(L"PATH", NULL, 0);
	if (n > 0) {
		if ((old = malloc(n * sizeof(wchar_t))) == NULL)
			return (0);
		if (GetEnvironmentVariableW(L"PATH", old, n) != n - 1) {
			free(old);
			return (0);
		}
	}
	count = wcslen(wdir) + (old != NULL ? wcslen(old) + 1 : 0) + 1;
	if ((updated = malloc(count * sizeof(wchar_t))) == NULL) {
		free(old);
		return (0);
	}
	if (old != NULL)
		_snwprintf(updated, count, L"%ls;%ls", wdir, old);
	else
		_snwprintf(updated, count, L"%ls", wdir);
	updated[count - 1] = L'\0';
	if (!SetEnvironmentVariableW(L"PATH", updated)) {
		free(updated);
		free(old);
		return (0);
	}
	free(updated);
	*saved = old;
	return (1);
}

/* Puts PATH back to what path_prepend() found, and frees the old value. */
static void
path_restore(wchar_t *saved)
{
	SetEnvironmentVariableW(L"PATH", saved);
	free(saved);
}

/* Creates a directory inside a directory.  Returns 0 if it can't. */
static int
make_subdir(const wchar_t *wdir, const wchar_t *name)
{
	wchar_t path[2200];

	if (_snwprintf(path, sizeof(path) / sizeof(path[0]), L"%ls\\%ls",
	    wdir, name) < 0)
		return (0);
	path[sizeof(path) / sizeof(path[0]) - 1] = L'\0';
	return (CreateDirectoryW(path, NULL) ||
	    GetLastError() == ERROR_ALREADY_EXISTS);
}

/*
 * Whether 'cmd' runs as a program filter and its output holds the marker,
 * without asserting anything.  Used to find out whether the program this
 * test needs works at all here, so that a machine where it does not skips
 * instead of failing.
 */
static int
can_run_program(const char *cmd)
{
	struct archive *a;
	struct archive_entry *ae;
	char buf[4096];
	ssize_t n;
	int ok = 0;

	if ((a = archive_read_new()) == NULL)
		return (0);
	if (archive_read_support_filter_program(a, cmd) == ARCHIVE_OK &&
	    archive_read_support_format_raw(a) == ARCHIVE_OK &&
	    archive_read_open_memory(a, input, sizeof(input) - 1) ==
		ARCHIVE_OK &&
	    archive_read_next_header(a, &ae) == ARCHIVE_OK) {
		n = archive_read_data(a, buf, sizeof(buf) - 1);
		if (n > 0) {
			buf[n] = '\0';
			ok = (strstr(buf, MARKER) != NULL);
		}
	}
	archive_read_close(a);
	archive_read_free(a);
	return (ok);
}

/*
 * Runs 'cmd' as a program filter, with the search directories set unless
 * 'count' is negative.  If the program is expected to be found, the content
 * of the raw entry has to hold the marker that the program writes back.
 */
static void
check_program(const char *const *dirs, int count, const char *cmd, int found)
{
	struct archive *a;
	struct archive_entry *ae;
	char buf[4096];
	ssize_t n;

	assert((a = archive_read_new()) != NULL);
	if (count >= 0)
		assertEqualIntA(a, ARCHIVE_OK,
		    archive_read_set_program_search_dirs(a, dirs,
		    (size_t)count));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_support_filter_program(a, cmd));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_raw(a));
	if (!found) {
		assertEqualIntA(a, ARCHIVE_FATAL,
		    archive_read_open_memory(a, input, sizeof(input) - 1));
		assertEqualIntA(a, ARCHIVE_OK, archive_read_close(a));
		assertEqualInt(ARCHIVE_OK, archive_read_free(a));
		return;
	}
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_open_memory(a, input, sizeof(input) - 1));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualInt(ARCHIVE_FILTER_PROGRAM, archive_filter_code(a, 0));
	n = archive_read_data(a, buf, sizeof(buf) - 1);
	assert(n > 0);
	if (n > 0) {
		buf[n] = '\0';
		assert(strstr(buf, MARKER) != NULL);
	}
	assertEqualIntA(a, ARCHIVE_OK, archive_read_close(a));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
}
#endif

DEFINE_TEST(test_archive_read_set_program_search_dirs_windows)
{
#if !defined(_WIN32) || defined(__CYGWIN__)
	skipping("This lookup is only on Windows");
#else
	wchar_t wgood[2048], wempty[2048], wsemi[2048], wisdir[2048];
	wchar_t wnotexe[2048], wbatdir[2048];
	char good[4096], empty[4096], semi[4096], isdir[4096];
	char notexe[4096], batdir[4096];
	wchar_t *saved_path;
	char good_slash[4200], missing[4200], explicit_path[4400];
	char *p;
	const char *dirs[2];
	const char *cmd = "myfilter /c more";

	/*
	 * The directory has to be one the active code page cannot name, or
	 * the case below that matters proves nothing.  It only fails to be
	 * that if this process has made UTF-8 its code page, which the test
	 * binary does not do.
	 */
	assert(!acp_can_represent(NONASCII));

	if (!make_dir(NONASCII, wgood, sizeof(wgood) / sizeof(wgood[0]),
		good, (int)sizeof(good)) ||
	    !make_dir(L"empty-" NONASCII, wempty,
		sizeof(wempty) / sizeof(wempty[0]), empty,
		(int)sizeof(empty)) ||
	    !make_dir(L"semi;colon", wsemi,
		sizeof(wsemi) / sizeof(wsemi[0]), semi,
		(int)sizeof(semi)) ||
	    !make_dir(L"isdir", wisdir,
		sizeof(wisdir) / sizeof(wisdir[0]), isdir,
		(int)sizeof(isdir)) ||
	    !make_dir(L"notexe", wnotexe,
		sizeof(wnotexe) / sizeof(wnotexe[0]), notexe,
		(int)sizeof(notexe)) ||
	    !make_dir(L"batdir", wbatdir,
		sizeof(wbatdir) / sizeof(wbatdir[0]), batdir,
		(int)sizeof(batdir))) {
		skipping("Can't create the directories for the test");
		return;
	}
	/*
	 * "myfilter" is the program.  "my.filter.long" is the same program
	 * under a name whose last suffix is longer than four characters, so
	 * ".exe" is appended to it as well.  "isdir" holds a directory named
	 * like the program instead of the program, and "notexe" holds a file
	 * that has the program's name but is not an executable image.
	 */
	if (!put_program(wgood, L"myfilter.exe") ||
	    !put_program(wgood, L"my.filter.long.exe") ||
	    !put_program(wsemi, L"myfilter.exe") ||
	    !make_subdir(wisdir, L"myfilter.exe") ||
	    !put_text_file(wnotexe, L"myfilter.exe",
		"This is not an executable image.\r\n") ||
	    !put_text_file(wbatdir, L"myfilter.bat", "@more\r\n") ||
	    !put_text_file(wbatdir, L"myfilter.cmd", "@more\r\n") ||
	    !put_text_file(wbatdir, L"myfilter.bat..bat", "@more\r\n")) {
		skipping("Can't lay out the program that this test needs");
		return;
	}

	/*
	 * Everything below asserts that a program either does or does not
	 * run.  So first check, by full path and with no search directories,
	 * that this program runs here at all and writes back what it reads.
	 * A machine where it does not, for want of "more" for instance, then
	 * skips instead of failing.
	 */
	snprintf(explicit_path, sizeof(explicit_path), "%s/myfilter /c more",
	    semi);
	for (p = explicit_path; *p != '\0'; p++) {
		if (*p == '\\')
			*p = '/';
	}
	if (!can_run_program(explicit_path)) {
		skipping("Can't run the program that this test needs");
		return;
	}

	/* The program is not on PATH, so it is not found without the call. */
	check_program(NULL, -1, cmd, 0);

	/*
	 * It is found in a directory that the active code page cannot name.
	 * This is the case the narrow route cannot reach.
	 */
	dirs[0] = good;
	check_program(dirs, 1, cmd, 1);

	/* A directory that does not have it is skipped. */
	dirs[0] = empty;
	check_program(dirs, 1, cmd, 0);
	dirs[1] = good;
	check_program(dirs, 2, cmd, 1);

	/* So is one that does not exist. */
	snprintf(missing, sizeof(missing), "%s-does-not-exist", good);
	dirs[0] = missing;
	check_program(dirs, 1, cmd, 0);
	dirs[1] = good;
	check_program(dirs, 2, cmd, 1);

	/*
	 * So is an entry that is a directory with the program's name rather
	 * than the program, and the search goes on to the next directory.
	 */
	dirs[0] = isdir;
	check_program(dirs, 1, cmd, 0);
	dirs[1] = good;
	check_program(dirs, 2, cmd, 1);

	/*
	 * A file that has the program's name but is not an executable image
	 * is not skipped, though.  The lookup selects it, starting it fails,
	 * and the directory that does have the program is never reached: the
	 * second case here finds nothing, where the one above it finds the
	 * program.  That is this platform's search, which does not consider
	 * whether a file can be run; the POSIX lookup checks access(X_OK),
	 * so "good" would win there.
	 */
	dirs[0] = notexe;
	check_program(dirs, 1, cmd, 0);
	dirs[1] = good;
	check_program(dirs, 2, cmd, 0);

	/* No directory at all means that no program is found by name. */
	check_program(NULL, 0, cmd, 0);

	/*
	 * A directory whose name holds a semicolon is one directory, not
	 * two, which is why the list is not handed to SearchPathW().
	 */
	dirs[0] = semi;
	check_program(dirs, 1, cmd, 1);

	/* A trailing separator on a directory is accepted. */
	snprintf(good_slash, sizeof(good_slash), "%s\\", good);
	dirs[0] = good_slash;
	check_program(dirs, 1, cmd, 1);

	/* A name that already carries its extension is used as it is. */
	dirs[0] = good;
	check_program(dirs, 1, "myfilter.exe /c more", 1);

	/*
	 * A name whose last suffix is longer than four characters is not
	 * treated as having an extension, so ".exe" is appended to it.
	 */
	check_program(dirs, 1, "my.filter.long /c more", 1);

	/*
	 * A program named with a directory is not looked up, so it runs even
	 * though the directories do not have it.  Only a name the active
	 * code page can represent can be given this way, because the command
	 * keeps the encoding it always had.
	 */
	dirs[0] = empty;
	check_program(dirs, 1, explicit_path, 1);

	/*
	 * A program whose name ends in ".bat" or ".cmd" is not run when the
	 * search directories are set.  CreateProcess() runs such a file
	 * through cmd.exe and the command line, which carries the bare name,
	 * so cmd.exe would look that name up again and the directories would
	 * not constrain it.
	 *
	 * "batdir" holds working copies and goes on PATH for these cases,
	 * which is what makes them mean anything: with no copy that cmd.exe
	 * can find, they would pass whether the rule is there or not, since
	 * cmd.exe would fail to resolve the name either way.  With the copy
	 * reachable, dropping the rule makes cmd.exe run it and these cases
	 * fail.  The first one is the control that proves the copy does run,
	 * so the others cannot pass for the wrong reason.
	 *
	 * The commands carry an argument because without one the command
	 * line repeats the program name, and cmd.exe fails on the doubled
	 * name rather than on the lookup.
	 */
	if (!path_prepend(wbatdir, &saved_path)) {
		skipping("Can't put the batch directory on PATH");
		return;
	}
	/* Control: with no directories set, the copy on PATH runs. */
	check_program(NULL, -1, "myfilter.bat -x", 1);
	/* With them set, it does not, even from a directory that has it. */
	dirs[0] = batdir;
	check_program(dirs, 1, "myfilter.bat -x", 0);
	check_program(dirs, 1, "myfilter.cmd -x", 0);
	/* The extension is recognised whatever its case. */
	check_program(dirs, 1, "MYFILTER.BAT -x", 0);
	check_program(dirs, 1, "MyFilter.Cmd -x", 0);

	/*
	 * A trailing dot or space does not make a name any less of a batch
	 * file: Windows ignores both in the last component of a path, so
	 * "myfilter.bat." opens "myfilter.bat" and CreateProcess() hands it
	 * to cmd.exe just the same.
	 *
	 * cmd.exe then resolves the name it was given by appending each
	 * PATHEXT entry, so "myfilter.bat." reaches "myfilter.bat..bat",
	 * which is why that file is in the directory on PATH.  Without the
	 * trailing characters being ignored, this case runs it.  Only the
	 * one name is checked: with nothing for cmd.exe to resolve, a case
	 * cannot tell the two behaviours apart.
	 */
	check_program(dirs, 1, "myfilter.bat. -x", 0);
	path_restore(saved_path);
#endif
}
