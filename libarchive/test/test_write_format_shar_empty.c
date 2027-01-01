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

/*
 * Check that an "empty" shar archive is correctly created as an empty file.
 */

DEFINE_TEST(test_write_format_shar_empty)
{
	struct archive *a;
	char buff[2048];
	size_t used;

	/* Create a new archive in memory. */
	assert((a = archive_write_new()) != NULL);
	assertA(0 == archive_write_set_format_shar(a));
	assertA(0 == archive_write_add_filter_none(a));
	/* 1-byte block size ensures we see only the required bytes. */
	/* We're not testing the padding here. */
	assertA(0 == archive_write_set_bytes_per_block(a, 1));
	assertA(0 == archive_write_set_bytes_in_last_block(a, 1));
	assertA(0 == archive_write_open_memory(a, buff, sizeof(buff), &used));

	/* Close out the archive. */
	assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));

	failure("Empty shar archive should be exactly 0 bytes, was %zu.", used);
	assert(used == 0);
}

DEFINE_TEST(test_write_format_shar_invalid_pathname)
{
	struct archive *a;
	struct archive_entry *ae;
	char buff[2048];
	size_t used;
	int dump, empty;

	for (dump = 0; dump <= 1; dump++) {
		for (empty = 0; empty <= 1; empty++) {
			assert((a = archive_write_new()) != NULL);
			if (dump)
				assertEqualInt(ARCHIVE_OK,
				    archive_write_set_format_shar_dump(a));
			else
				assertEqualInt(ARCHIVE_OK,
				    archive_write_set_format_shar(a));
			assertEqualInt(ARCHIVE_OK, archive_write_open_memory(a,
			    buff, sizeof(buff), &used));

			assert((ae = archive_entry_new()) != NULL);
			if (empty)
				archive_entry_set_pathname(ae, "");
			archive_entry_set_filetype(ae, AE_IFREG);
			archive_entry_set_perm(ae, 0644);
			archive_entry_set_size(ae, 0);
			assertEqualIntA(a, ARCHIVE_FAILED,
			    archive_write_header(a, ae));
			archive_entry_free(ae);

			assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
			assertEqualInt(ARCHIVE_OK, archive_write_free(a));
			assertEqualInt(0, used);
		}
	}
}

/*
 * Check that writing '.' or './' after a non-empty regular file does not
 * reuse stale data/uuencode state from the previous entry.
 */
DEFINE_TEST(test_write_format_shar_dot_after_file)
{
	static const char * const dot_names[] = { ".", "./" };
	struct archive *a;
	struct archive_entry *ae;
	char buff[4096];
	size_t used;
	int dump, i;

	for (dump = 0; dump <= 1; dump++) {
		for (i = 0; i < 2; i++) {
			const char *dot = dot_names[i];
			const char *p;

			assert((a = archive_write_new()) != NULL);
			if (dump)
				assertEqualIntA(a, ARCHIVE_OK,
				    archive_write_set_format_shar_dump(a));
			else
				assertEqualIntA(a, ARCHIVE_OK,
				    archive_write_set_format_shar(a));
			assertEqualIntA(a, ARCHIVE_OK,
			    archive_write_open_memory(a, buff,
				sizeof(buff) - 1, &used));

			/* Non-empty regular file leaves has_data/outpos set. */
			assert((ae = archive_entry_new()) != NULL);
			archive_entry_copy_pathname(ae, "file.txt");
			archive_entry_set_filetype(ae, AE_IFREG);
			archive_entry_set_perm(ae, 0644);
			archive_entry_set_size(ae, 5);
			assertEqualIntA(a, ARCHIVE_OK,
			    archive_write_header(a, ae));
			archive_entry_free(ae);
			assertEqualIntA(a, 5,
			    archive_write_data(a, "hello", 5));

			/* '.' / './' directory must not emit stale trailers. */
			assert((ae = archive_entry_new()) != NULL);
			archive_entry_copy_pathname(ae, dot);
			archive_entry_set_filetype(ae, AE_IFDIR);
			archive_entry_set_perm(ae, 0755);
			assertEqualIntA(a, ARCHIVE_OK,
			    archive_write_header(a, ae));
			archive_entry_free(ae);
			assertEqualIntA(a, 0,
			    archive_write_data(a, "extra", 5));

			/* Following entry must still be emitted cleanly. */
			assert((ae = archive_entry_new()) != NULL);
			archive_entry_copy_pathname(ae, "after.txt");
			archive_entry_set_filetype(ae, AE_IFREG);
			archive_entry_set_perm(ae, 0644);
			archive_entry_set_size(ae, 0);
			assertEqualIntA(a, ARCHIVE_OK,
			    archive_write_header(a, ae));
			archive_entry_free(ae);

			assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
			assertEqualInt(ARCHIVE_OK, archive_write_free(a));
			buff[used] = '\0';

			/* Only file.txt should have a SHAR_END delimiter. */
			p = strstr(buff, "\nSHAR_END\n");
			assert(p != NULL);
			if (p != NULL)
				assert(strstr(p + 1, "\nSHAR_END\n") == NULL);
			assert(strstr(buff, "extra") == NULL);
			assert(strstr(buff, "echo x after.txt\n") != NULL);

			if (dump) {
				char expected_chmod[32];

				p = strstr(buff, "`\nend\nSHAR_END\n");
				assert(p != NULL);
				if (p != NULL)
					assert(strstr(p + 1,
					    "`\nend\nSHAR_END\n") == NULL);
				snprintf(expected_chmod,
				    sizeof(expected_chmod),
				    "chmod 755 %s\n", dot);
				assert(strstr(buff, expected_chmod) != NULL);
			}
		}
	}
}

/*
 * Check that unsupported file types do not emit archive headers, stale
 * data trailers, or metadata commands (chmod/chown/chflags).
 */
DEFINE_TEST(test_write_format_shar_unsupported_filetype)
{
	struct archive *a;
	struct archive_entry *ae;
	char buff[4096];
	size_t used;
	int dump;

	for (dump = 0; dump <= 1; dump++) {
		const char *p;

		/* Archive containing only an unsupported entry stays empty. */
		assert((a = archive_write_new()) != NULL);
		if (dump)
			assertEqualIntA(a, ARCHIVE_OK,
			    archive_write_set_format_shar_dump(a));
		else
			assertEqualIntA(a, ARCHIVE_OK,
			    archive_write_set_format_shar(a));
		assertEqualIntA(a, ARCHIVE_OK,
		    archive_write_open_memory(a, buff, sizeof(buff) - 1,
			&used));

		assert((ae = archive_entry_new()) != NULL);
		archive_entry_copy_pathname(ae, "only_sock");
		archive_entry_set_filetype(ae, AE_IFSOCK);
		archive_entry_set_perm(ae, 0755);
		archive_entry_set_uname(ae, "root");
		archive_entry_set_gname(ae, "wheel");
		archive_entry_copy_fflags_text(ae, "nodump");
		assertEqualIntA(a, ARCHIVE_WARN, archive_write_header(a, ae));
		archive_entry_free(ae);
		assertEqualIntA(a, 0, archive_write_data(a, "extra", 5));

		assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
		assertEqualInt(ARCHIVE_OK, archive_write_free(a));
		assertEqualInt(0, used);

		/* Unsupported entry after a non-empty regular file. */
		assert((a = archive_write_new()) != NULL);
		if (dump)
			assertEqualIntA(a, ARCHIVE_OK,
			    archive_write_set_format_shar_dump(a));
		else
			assertEqualIntA(a, ARCHIVE_OK,
			    archive_write_set_format_shar(a));
		assertEqualIntA(a, ARCHIVE_OK,
		    archive_write_open_memory(a, buff, sizeof(buff) - 1,
			&used));

		assert((ae = archive_entry_new()) != NULL);
		archive_entry_copy_pathname(ae, "file.txt");
		archive_entry_set_filetype(ae, AE_IFREG);
		archive_entry_set_perm(ae, 0644);
		archive_entry_set_size(ae, 5);
		assertEqualIntA(a, ARCHIVE_OK, archive_write_header(a, ae));
		archive_entry_free(ae);
		assertEqualIntA(a, 5, archive_write_data(a, "hello", 5));

		assert((ae = archive_entry_new()) != NULL);
		archive_entry_copy_pathname(ae, "skipped_sock");
		archive_entry_set_filetype(ae, AE_IFSOCK);
		archive_entry_set_perm(ae, 0755);
		archive_entry_set_uname(ae, "root");
		archive_entry_set_gname(ae, "wheel");
		archive_entry_copy_fflags_text(ae, "nodump");
		assertEqualIntA(a, ARCHIVE_WARN, archive_write_header(a, ae));
		archive_entry_free(ae);
		assertEqualIntA(a, 0, archive_write_data(a, "extra", 5));

		/* Symlinks and regular files after skipped entry work fine. */
		assert((ae = archive_entry_new()) != NULL);
		archive_entry_copy_pathname(ae, "link");
		archive_entry_set_filetype(ae, AE_IFLNK);
		archive_entry_set_perm(ae, 0777);
		archive_entry_copy_symlink(ae, "file.txt");
		assertEqualIntA(a, ARCHIVE_OK, archive_write_header(a, ae));
		archive_entry_free(ae);

		assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
		assertEqualInt(ARCHIVE_OK, archive_write_free(a));
		buff[used] = '\0';

		assert(strstr(buff, "skipped_sock") == NULL);
		assert(strstr(buff, "extra") == NULL);
		assert(strstr(buff, "ln -fs file.txt link\n") != NULL);
		p = strstr(buff, "\nSHAR_END\n");
		assert(p != NULL);
		if (p != NULL)
			assert(strstr(p + 1, "\nSHAR_END\n") == NULL);
		if (dump) {
			p = strstr(buff, "`\nend\nSHAR_END\n");
			assert(p != NULL);
			if (p != NULL)
				assert(strstr(p + 1,
				    "`\nend\nSHAR_END\n") == NULL);
		}
	}
}
