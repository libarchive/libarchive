/*-
 * Copyright (c) 2003-2007 Tim Kientzle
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

DEFINE_TEST(test_write_disk_failures)
{
#if defined(_WIN32) && !defined(__CYGWIN__)
	skipping("archive_write_disk interface");
#else
	struct archive_entry *ae;
	struct archive *a;
	int fd;

	/* Force the umask to something predictable. */
	assertUmask(022);

	/* A directory that we can't write to. */
	assertMakeDir("dir", 0555);

	/* Can we? */
	fd = open("dir/testfile", O_WRONLY | O_CREAT | O_BINARY, 0777);
	if (fd >= 0) {
	  /* Apparently, we can, so the test below won't work. */
	  close(fd);
	  skipping("Can't test writing to non-writable directory");
	  return;
	}

	/* Try to extract a regular file into the directory above. */
	assert((ae = archive_entry_new()) != NULL);
	archive_entry_copy_pathname(ae, "dir/file");
	archive_entry_set_mode(ae, S_IFREG | 0755);
	archive_entry_set_size(ae, 8);
	assert((a = archive_write_disk_new()) != NULL);
        archive_write_disk_set_options(a, ARCHIVE_EXTRACT_TIME);
	archive_entry_set_mtime(ae, 123456789, 0);
	assertEqualIntA(a, ARCHIVE_FAILED, archive_write_header(a, ae));
	assertEqualIntA(a, 0, archive_write_finish_entry(a));
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));
	archive_entry_free(ae);
#endif
}

#if !defined(_WIN32) || defined(__CYGWIN__)
static int cleanup_calls;

static void
count_cleanup(void *d)
{
	(void)d; /* UNUSED */
	++cleanup_calls;
}

static int64_t
same_id(void *d, const char *name, int64_t id)
{
	(void)d; /* UNUSED */
	(void)name; /* UNUSED */
	return (id);
}
#endif

/*
 * archive_write_fail() leaves archive_write_free() as the only call that
 * can succeed, so it has to release the open file, the pending fixups
 * and the uid and gid lookup data.
 */
DEFINE_TEST(test_write_disk_free_fatal)
{
#if defined(_WIN32) && !defined(__CYGWIN__)
	skipping("archive_write_disk interface");
#else
	struct archive_entry *ae;
	struct archive *a;
	int fd, fd2;

	assertUmask(022);
	cleanup_calls = 0;

	/* The lowest unused descriptor is the one the writer gets next. */
	fd = open("probe", O_WRONLY | O_CREAT | O_BINARY, 0644);
	assert(fd >= 0);
	close(fd);

	assert((a = archive_write_disk_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_write_disk_set_options(a,
	    ARCHIVE_EXTRACT_TIME));
	assertEqualIntA(a, ARCHIVE_OK, archive_write_disk_set_group_lookup(a,
	    &cleanup_calls, same_id, count_cleanup));
	assertEqualIntA(a, ARCHIVE_OK, archive_write_disk_set_user_lookup(a,
	    &cleanup_calls, same_id, count_cleanup));

	/* A directory, then a file that stays open with its times pending. */
	assert((ae = archive_entry_new()) != NULL);
	archive_entry_copy_pathname(ae, "dir");
	archive_entry_set_mode(ae, S_IFDIR | 0755);
	archive_entry_set_mtime(ae, 123456789, 0);
	assertEqualIntA(a, ARCHIVE_OK, archive_write_header(a, ae));
	assertEqualIntA(a, ARCHIVE_OK, archive_write_finish_entry(a));
	archive_entry_clear(ae);
	archive_entry_copy_pathname(ae, "dir/file");
	archive_entry_set_mode(ae, S_IFREG | 0644);
	archive_entry_set_size(ae, 8);
	archive_entry_set_mtime(ae, 123456789, 0);
	assertEqualIntA(a, ARCHIVE_OK, archive_write_header(a, ae));
	assertEqualIntA(a, 3, archive_write_data(a, "abc", 3));
	archive_entry_free(ae);

	archive_write_fail(a);
	archive_write_free(a);
	assertEqualInt(2, cleanup_calls);

	fd2 = open("probe", O_WRONLY | O_BINARY);
	failure("the descriptor of the open file was not closed");
	assertEqualInt(fd, fd2);
	if (fd2 >= 0)
		close(fd2);
#endif
}
