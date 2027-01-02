/*-
 * Copyright (c) 2026 Jaideep Pyne
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer
 *    in this position and unchanged.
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
 * Issue #4010: an empty regular file in an encrypted ZIP must be marked
 * encrypted like any other regular file, and extracting an encrypted empty
 * file to disk must check the passphrase.
 */

#define ZIP_ENTRY_FLAG_ENCRYPTED 1

static size_t
write_archive(char *buff, size_t buffsize, const char *encryption,
    const char *compression)
{
	struct archive *a;
	struct archive_entry *ae;
	size_t used = 0;

	assert((a = archive_write_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_write_set_format_zip(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_write_add_filter_none(a));
	if (ARCHIVE_OK != archive_write_set_options(a, encryption)) {
		skipping("This system does not support ZIP encryption");
		archive_write_free(a);
		return (0);
	}
	assertEqualIntA(a, ARCHIVE_OK, archive_write_set_options(a, compression));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_write_set_passphrase(a, "password1234"));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_write_open_memory(a, buff, buffsize, &used));

	/* Empty regular file, size known to be 0. */
	assert((ae = archive_entry_new()) != NULL);
	archive_entry_copy_pathname(ae, "empty");
	archive_entry_set_mode(ae, AE_IFREG | 0644);
	archive_entry_set_size(ae, 0);
	assertEqualIntA(a, ARCHIVE_OK, archive_write_header(a, ae));
	archive_entry_free(ae);

	/* Non-empty regular file. */
	assert((ae = archive_entry_new()) != NULL);
	archive_entry_copy_pathname(ae, "full");
	archive_entry_set_mode(ae, AE_IFREG | 0644);
	archive_entry_set_size(ae, 5);
	assertEqualIntA(a, ARCHIVE_OK, archive_write_header(a, ae));
	assertEqualIntA(a, 5, archive_write_data(a, "hello", 5));
	archive_entry_free(ae);

	/* Directory: must stay unencrypted. */
	assert((ae = archive_entry_new()) != NULL);
	archive_entry_copy_pathname(ae, "dir/");
	archive_entry_set_mode(ae, AE_IFDIR | 0755);
	archive_entry_set_size(ae, 0);
	assertEqualIntA(a, ARCHIVE_OK, archive_write_header(a, ae));
	archive_entry_free(ae);

	assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));
	return (used);
}

/* Check the encryption bit of every local file header in the archive. */
static void
verify_local_flags(const char *buff, size_t used)
{
	size_t i;
	int seen_empty = 0, seen_full = 0, seen_dir = 0;

	for (i = 0; i + 30 <= used; i++) {
		const char *h = buff + i;
		unsigned flags, namelen;
		if (memcmp(h, "PK\003\004", 4) != 0)
			continue;
		flags = (unsigned char)h[6] | ((unsigned char)h[7] << 8);
		namelen = (unsigned char)h[26] | ((unsigned char)h[27] << 8);
		if (i + 30 + namelen > used)
			continue;
		if (namelen == 5 && memcmp(h + 30, "empty", 5) == 0) {
			seen_empty = 1;
			failure("empty file must be marked encrypted");
			assert((flags & ZIP_ENTRY_FLAG_ENCRYPTED) != 0);
		} else if (namelen == 4 && memcmp(h + 30, "full", 4) == 0) {
			seen_full = 1;
			assert((flags & ZIP_ENTRY_FLAG_ENCRYPTED) != 0);
		} else if (namelen == 4 && memcmp(h + 30, "dir/", 4) == 0) {
			seen_dir = 1;
			failure("directory must not be marked encrypted");
			assert((flags & ZIP_ENTRY_FLAG_ENCRYPTED) == 0);
		}
	}
	assert(seen_empty);
	assert(seen_full);
	assert(seen_dir);
}

static void
extract_archive(const char *buff, size_t used, const char *passphrase,
    int expect_ok, const char *dir)
{
	struct archive *a;
	struct archive *ext;
	struct archive_entry *ae;
	int i;

	assertMakeDir(dir, 0755);
	assertChdir(dir);

	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_zip(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_filter_all(a));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_add_passphrase(a, passphrase));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_open_memory(a, buff, used));

	assert((ext = archive_write_disk_new()) != NULL);
	archive_write_disk_set_options(ext, ARCHIVE_EXTRACT_TIME);

	for (i = 0; i < 3; i++) {
		int r = archive_read_next_header(a, &ae);
		assertEqualIntA(a, ARCHIVE_OK, r);
		r = archive_read_extract2(a, ae, ext);
		if (strcmp(archive_entry_pathname(ae), "dir/") == 0) {
			assertEqualInt(0, archive_entry_is_data_encrypted(ae));
			assertEqualIntA(a, ARCHIVE_OK, r);
		} else {
			assertEqualInt(1, archive_entry_is_data_encrypted(ae));
			if (expect_ok) {
				failure("extracting %s with the right passphrase",
				    archive_entry_pathname(ae));
				assertEqualIntA(a, ARCHIVE_OK, r);
			} else {
				failure("extracting %s with a wrong passphrase "
				    "must fail", archive_entry_pathname(ae));
				assert(r != ARCHIVE_OK);
			}
		}
	}
	assertEqualIntA(a, ARCHIVE_EOF, archive_read_next_header(a, &ae));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_close(a));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
	assertEqualInt(ARCHIVE_OK, archive_write_free(ext));

	if (expect_ok) {
		assertFileSize("empty", 0);
		assertFileContents("hello", 5, "full");
	}
	assertChdir("..");
}

static void
test_empty_encrypted(const char *encryption, const char *compression,
    const char *tag)
{
	char *buff;
	size_t buffsize = 100000;
	size_t used;
	char dir[64];

	buff = malloc(buffsize);
	assert(buff != NULL);
	used = write_archive(buff, buffsize, encryption, compression);
	if (used == 0) {
		free(buff);
		return;
	}
	verify_local_flags(buff, used);

	snprintf(dir, sizeof(dir), "%s_right", tag);
	extract_archive(buff, used, "password1234", 1, dir);
	snprintf(dir, sizeof(dir), "%s_wrong", tag);
	extract_archive(buff, used, "wrongpassword", 0, dir);

	free(buff);
}

DEFINE_TEST(test_write_format_zip_empty_encrypted)
{
	test_empty_encrypted("zip:encryption=zipcrypt",
	    "zip:compression=store", "zipcrypt_store");
	test_empty_encrypted("zip:encryption=zipcrypt",
	    "zip:compression=deflate", "zipcrypt_deflate");
	test_empty_encrypted("zip:encryption=aes128",
	    "zip:compression=store", "aes128_store");
	test_empty_encrypted("zip:encryption=aes128",
	    "zip:compression=deflate", "aes128_deflate");
	test_empty_encrypted("zip:encryption=aes256",
	    "zip:compression=store", "aes256_store");
	test_empty_encrypted("zip:encryption=aes256",
	    "zip:compression=deflate", "aes256_deflate");
}
