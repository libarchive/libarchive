/*-
 * Copyright (c) 2009-2012 Michihiro NAKAJIMA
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

#include "archive_platform.h"

#if defined(_WIN32) && !defined(__CYGWIN__)
#include "archive_cmdline_private.h"
#include "archive_string.h"

#include "filter_fork.h"

#if WINAPI_FAMILY_PARTITION(WINAPI_PARTITION_DESKTOP)
/* There are some editions of Windows ("nano server," for example) that
 * do not host user32.dll. If we want to keep running on those editions,
 * we need to delay-load WaitForInputIdle. */

static int
failing_wait(HANDLE hProcess, DWORD dwMilliseconds) {
	/* An inability to wait for input idle is
	 * not _good_, but it is not catastrophic. */
	(void)hProcess; /* UNUSED */
	(void)dwMilliseconds; /* UNUSED */
	return WAIT_FAILED;
}

# if _WIN32_WINNT < _WIN32_WINNT_VISTA
static int
la_WaitForInputIdle(HANDLE hProcess, DWORD dwMilliseconds)
{
	static DWORD (WINAPI * volatile f)(HANDLE, DWORD);

	if (f == NULL) {
		HINSTANCE lib;
		void *old;
		DWORD (WINAPI *tmp)(HANDLE, DWORD);

		lib = LoadLibrary(TEXT("user32.dll"));
		tmp = (lib != NULL) ?
		    (PVOID)GetProcAddress(lib, "WaitForInputIdle") :
		    failing_wait;
		old = InterlockedCompareExchangePointer((volatile PVOID *)&f,
		    tmp, NULL);
		if (old != NULL && lib != NULL)
			FreeLibrary(lib);
	}

	return (*f)(hProcess, dwMilliseconds);
}
# else
static BOOL CALLBACK
load_WaitForInputIdle(PINIT_ONCE InitOnce, PVOID Parameter, PVOID *Context) {
	HMODULE user32 = LoadLibrary(TEXT("user32.dll"));

	(void)InitOnce; /* UNUSED */
	(void)Parameter; /* UNUSED */

	*Context = (user32 != NULL) ?
	    (PVOID)GetProcAddress(user32, "WaitForInputIdle") : (PVOID)failing_wait;

	return TRUE;
}

static int
la_WaitForInputIdle(HANDLE hProcess, DWORD dwMilliseconds)
{
	static DWORD (WINAPI *f)(HANDLE, DWORD);
	static INIT_ONCE once = INIT_ONCE_STATIC_INIT;

	InitOnceExecuteOnce(&once, load_WaitForInputIdle, NULL, (PVOID)&f);

	return (*f)(hProcess, dwMilliseconds);
}
# endif

/*
 * Converts a string in a code page to a newly allocated wide string.
 * Returns NULL if it can't, in particular for invalid UTF-8.
 */
static wchar_t *
to_wide(UINT codepage, const char *s)
{
	DWORD flags = (codepage == CP_UTF8) ? MB_ERR_INVALID_CHARS : 0;
	wchar_t *w;
	int n;

	n = MultiByteToWideChar(codepage, flags, s, -1, NULL, 0);
	if (n <= 0)
		return (NULL);
	w = malloc(n * sizeof(wchar_t));
	if (w == NULL)
		return (NULL);
	if (MultiByteToWideChar(codepage, flags, s, -1, w, n) <= 0) {
		free(w);
		return (NULL);
	}
	return (w);
}

/* Whether a program name has a directory or a drive. */
static int
has_directory(const char *name)
{
	return (strchr(name, '/') != NULL || strchr(name, '\\') != NULL ||
	    strchr(name, ':') != NULL);
}

/*
 * Whether a program name ends in ".bat" or ".cmd".  CreateProcess() runs
 * such a file through "cmd.exe /c" and the command line, which holds the bare
 * name, so cmd.exe looks the name up again, in the current directory first.
 */
static int
is_batch_name(const char *name)
{
	size_t len = strlen(name);
	const char *e;

	/* Windows ignores trailing dots and spaces in the last component of
	 * a path, so "x.bat." and "x.bat " name the file "x.bat", and
	 * CreateProcess() hands all three to cmd.exe alike. */
	while (len > 0 && (name[len - 1] == '.' || name[len - 1] == ' '))
		len--;
	if (len < 4)
		return (0);
	e = name + len - 4;
	return (e[0] == '.' &&
	    (((e[1] == 'b' || e[1] == 'B') && (e[2] == 'a' || e[2] == 'A') &&
	      (e[3] == 't' || e[3] == 'T')) ||
	     ((e[1] == 'c' || e[1] == 'C') && (e[2] == 'm' || e[2] == 'M') &&
	      (e[3] == 'd' || e[3] == 'D'))));
}

/*
 * Looks a program up in the given directories, which are in UTF-8, by
 * checking that the file exists.  We don't use SearchPathW(): its path is
 * a list separated by semicolons, which could split a directory name, and
 * it can't be given a path to search that leaves out the current directory.
 * 'ext' is appended to the name if it is not NULL.
 * Returns a newly allocated path, or NULL if the program is not found.
 */
static wchar_t *
find_program_w(const char *name, const char *ext,
    const struct archive_program_dirs *pd)
{
	wchar_t *wname, *wext = NULL, *found = NULL;
	size_t name_len, ext_len = 0, i;

	wname = to_wide(CP_ACP, name);
	if (ext != NULL)
		wext = to_wide(CP_ACP, ext);
	if (wname == NULL || (ext != NULL && wext == NULL))
		goto done;
	name_len = wcslen(wname);
	if (wext != NULL)
		ext_len = wcslen(wext);

	for (i = 0; i < pd->count && found == NULL; i++) {
		wchar_t *wdir, *path;
		size_t dir_len, len;
		DWORD attr;

		wdir = to_wide(CP_UTF8, pd->dirs[i]);
		if (wdir == NULL)
			continue;
		dir_len = wcslen(wdir);
		len = dir_len + 1 + name_len + ext_len + 1;
		path = malloc(len * sizeof(wchar_t));
		if (path != NULL) {
			size_t n = dir_len;

			wmemcpy(path, wdir, dir_len);
			if (dir_len > 0 && wdir[dir_len - 1] != L'\\' &&
			    wdir[dir_len - 1] != L'/')
				path[n++] = L'\\';
			wmemcpy(path + n, wname, name_len);
			n += name_len;
			if (ext_len > 0) {
				wmemcpy(path + n, wext, ext_len);
				n += ext_len;
			}
			path[n] = L'\0';
			attr = GetFileAttributesW(path);
			if (attr != INVALID_FILE_ATTRIBUTES &&
			    (attr & FILE_ATTRIBUTE_DIRECTORY) == 0)
				found = path;
			else
				free(path);
		}
		free(wdir);
	}
done:
	free(wname);
	free(wext);
	return (found);
}

int
__archive_create_child(const char *cmd, const struct archive_program_dirs *dirs,
		int *child_stdin, int *child_stdout, HANDLE *out_child)
{
	HANDLE childStdout[2], childStdin[2],childStderr;
	SECURITY_ATTRIBUTES secAtts;
	STARTUPINFOA staInfo;
	wchar_t *wfullpath = NULL;
	int use_dirs;
	PROCESS_INFORMATION childInfo;
	struct archive_string cmdline;
	struct archive_string fullpath;
	struct archive_cmdline *acmd;
	char *arg0, *ext;
	int i, l;
	DWORD fl, fl_old;
	HANDLE child;

	childStdout[0] = childStdout[1] = INVALID_HANDLE_VALUE;
	childStdin[0] = childStdin[1] = INVALID_HANDLE_VALUE;
	childStderr = INVALID_HANDLE_VALUE;
	archive_string_init(&cmdline);
	archive_string_init(&fullpath);

	acmd = __archive_cmdline_allocate();
	if (acmd == NULL)
		goto fail;
	if (__archive_cmdline_parse(acmd, cmd) != ARCHIVE_OK)
		goto fail;

	/*
	 * A program named without a directory is only looked up in 'dirs',
	 * if we have some.
	 */
	use_dirs = (dirs != NULL && !has_directory(acmd->path));

	/*
	 * Search the full path of 'path'.
	 * NOTE: This does not need if we give CreateProcessA 'path' as
	 * a part of the cmdline and give CreateProcessA NULL as first
	 * parameter, but I do not like that way.
	 */
	ext = strrchr(acmd->path, '.');
	if (ext == NULL || strlen(ext) > 4)
		/* 'path' does not have a proper extension, so we have to
		 * give SearchPath() ".exe" as the extension. */
		ext = ".exe";
	else
		ext = NULL;/* 'path' has an extension. */

	if (use_dirs) {
		/* The directories would not constrain a batch file. */
		if (is_batch_name(acmd->path))
			goto fail;
		wfullpath = find_program_w(acmd->path, ext, dirs);
		if (wfullpath == NULL)
			goto fail;
		/* The name of the program file, as SearchPathA() gives it. */
		archive_strcpy(&fullpath, acmd->path);
		if (ext != NULL)
			archive_strcat(&fullpath, ext);
		arg0 = fullpath.s;
	} else {
		fl = MAX_PATH;
		do {
			if (archive_string_ensure(&fullpath, fl) == NULL)
				goto fail;
			fl_old = fl;
			fl = SearchPathA(NULL, acmd->path, ext, fl,
			    fullpath.s, &arg0);
		} while (fl != 0 && fl > fl_old);
		if (fl == 0)
			goto fail;
	}

	/*
	 * Make a command line.
	 */
	for (l = 0, i = 0;  acmd->argv[i] != NULL; i++) {
		if (i == 0)
			continue;
		l += (int)strlen(acmd->argv[i]) + 1;
	}
	if (archive_string_ensure(&cmdline, l + 1) == NULL)
		goto fail;
	for (i = 0;  acmd->argv[i] != NULL; i++) {
		if (i == 0) {
			const char *p, *sp;

			if ((p = strchr(acmd->argv[i], '/')) != NULL ||
			    (p = strchr(acmd->argv[i], '\\')) != NULL)
				p++;
			else
				p = acmd->argv[i];
			if ((sp = strchr(p, ' ')) != NULL)
				archive_strappend_char(&cmdline, '"');
			archive_strcat(&cmdline, p);
			if (sp != NULL)
				archive_strappend_char(&cmdline, '"');
		} else {
			archive_strappend_char(&cmdline, ' ');
			archive_strcat(&cmdline, acmd->argv[i]);
		}
	}
	if (i <= 1) {
		const char *sp;

		if ((sp = strchr(arg0, ' ')) != NULL)
			archive_strappend_char(&cmdline, '"');
		archive_strcat(&cmdline, arg0);
		if (sp != NULL)
			archive_strappend_char(&cmdline, '"');
	}

	secAtts.nLength = sizeof(SECURITY_ATTRIBUTES);
	secAtts.bInheritHandle = TRUE;
	secAtts.lpSecurityDescriptor = NULL;
	if (CreatePipe(&childStdout[0], &childStdout[1], &secAtts, 0) == 0)
		goto fail;
	if (!SetHandleInformation(childStdout[0], HANDLE_FLAG_INHERIT, 0))
		goto fail;
	if (CreatePipe(&childStdin[0], &childStdin[1], &secAtts, 0) == 0)
		goto fail;
	if (!SetHandleInformation(childStdin[1], HANDLE_FLAG_INHERIT, 0))
		goto fail;
	if (DuplicateHandle(GetCurrentProcess(), GetStdHandle(STD_ERROR_HANDLE),
	    GetCurrentProcess(), &childStderr, 0, TRUE,
	    DUPLICATE_SAME_ACCESS) == 0)
		goto fail;

	memset(&staInfo, 0, sizeof(staInfo));
	staInfo.cb = sizeof(staInfo);
	staInfo.hStdError = childStderr;
	staInfo.hStdOutput = childStdout[1];
	staInfo.hStdInput = childStdin[0];
	staInfo.wShowWindow = SW_HIDE;
	staInfo.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
	if (use_dirs) {
		/* The directories are in UTF-8, so we need the wide API. */
		STARTUPINFOW wstaInfo;
		wchar_t *wcmdline;
		BOOL created;

		wcmdline = to_wide(CP_ACP, cmdline.s);
		if (wcmdline == NULL)
			goto fail;
		memset(&wstaInfo, 0, sizeof(wstaInfo));
		wstaInfo.cb = sizeof(wstaInfo);
		wstaInfo.hStdError = staInfo.hStdError;
		wstaInfo.hStdOutput = staInfo.hStdOutput;
		wstaInfo.hStdInput = staInfo.hStdInput;
		wstaInfo.wShowWindow = staInfo.wShowWindow;
		wstaInfo.dwFlags = staInfo.dwFlags;
		created = CreateProcessW(wfullpath, wcmdline, NULL, NULL, TRUE,
		    0, NULL, NULL, &wstaInfo, &childInfo);
		free(wcmdline);
		if (!created)
			goto fail;
	} else if (CreateProcessA(fullpath.s, cmdline.s, NULL, NULL, TRUE, 0,
	      NULL, NULL, &staInfo, &childInfo) == 0)
		goto fail;
	la_WaitForInputIdle(childInfo.hProcess, INFINITE);
	CloseHandle(childInfo.hProcess);
	CloseHandle(childInfo.hThread);

	*child_stdout = _open_osfhandle((intptr_t)childStdout[0], _O_RDONLY);
	*child_stdin = _open_osfhandle((intptr_t)childStdin[1], _O_WRONLY);
	
	child = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE,
		childInfo.dwProcessId);
	if (child == NULL) // INVALID_HANDLE_VALUE ?
		goto fail;

	*out_child = child;

	CloseHandle(childStdout[1]);
	CloseHandle(childStdin[0]);

	archive_string_free(&cmdline);
	archive_string_free(&fullpath);
	free(wfullpath);
	__archive_cmdline_free(acmd);
	return ARCHIVE_OK;

fail:
	if (childStdout[0] != INVALID_HANDLE_VALUE)
		CloseHandle(childStdout[0]);
	if (childStdout[1] != INVALID_HANDLE_VALUE)
		CloseHandle(childStdout[1]);
	if (childStdin[0] != INVALID_HANDLE_VALUE)
		CloseHandle(childStdin[0]);
	if (childStdin[1] != INVALID_HANDLE_VALUE)
		CloseHandle(childStdin[1]);
	if (childStderr != INVALID_HANDLE_VALUE)
		CloseHandle(childStderr);
	archive_string_free(&cmdline);
	archive_string_free(&fullpath);
	free(wfullpath);
	__archive_cmdline_free(acmd);
	return ARCHIVE_FAILED;
}
#else /* !WINAPI_PARTITION_DESKTOP */
int
__archive_create_child(const char *cmd, const struct archive_program_dirs *dirs,
		int *child_stdin, int *child_stdout, HANDLE *out_child)
{
	(void)cmd; /* UNUSED */
	(void)dirs; /* UNUSED */
	(void)child_stdin; /* UNUSED */
	(void)child_stdout; /* UNUSED */
	(void)out_child; /* UNUSED */
	return ARCHIVE_FAILED;
}
#endif /* !WINAPI_PARTITION_DESKTOP */

void
__archive_check_child(int in, int out)
{
	(void)in; /* UNUSED */
	(void)out; /* UNUSED */
	Sleep(100);
}

#endif /* _WIN32 && !__CYGWIN__ */
