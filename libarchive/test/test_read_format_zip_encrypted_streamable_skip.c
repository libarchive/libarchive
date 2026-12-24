/* SPDX-License-Identifier: BSD-2-Clause */

#include "test.h"

/*
 * A ZIP written by Info-ZIP marks an encrypted entry with the length-at-end
 * (streaming) bit set while still recording the compressed size in the local
 * file header.  Listing such an archive from a non-seekable stream must not
 * require the passphrase: skipping each entry can advance by that local
 * compressed size, exactly as the seekable reader does from the central
 * directory.
 *
 * The fixture has three traditionally-encrypted DEFLATE entries, each with the
 * length-at-end bit set and a trailing data descriptor.
 */

static int callback_count = 0;

static const char *
count_passphrase(struct archive *a, void *client)
{
	(void)a;
	(void)client;
	/* Listing must never reach this: it would be the passphrase prompt. */
	++callback_count;
	return (NULL);
}

static void
list_all(struct archive *a)
{
	const char *names[] = { "alpha.txt", "beta.txt", "gamma.txt" };
	struct archive_entry *entry;
	size_t i;

	for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
		assertEqualIntA(a, ARCHIVE_OK,
		    archive_read_next_header(a, &entry));
		assertEqualString(names[i], archive_entry_pathname(entry));
		assertEqualInt(1, archive_entry_is_data_encrypted(entry));
		/* Skipping must not demand the passphrase. */
		assertEqualIntA(a, ARCHIVE_OK, archive_read_data_skip(a));
	}
	assertEqualIntA(a, ARCHIVE_EOF, archive_read_next_header(a, &entry));
}

DEFINE_TEST(test_read_format_zip_encrypted_streamable_skip)
{
	const char *refname = "test_read_format_zip_encrypted_streamable_skip.zip";
	struct archive *a;
	char *archive_data;
	size_t archive_size;

	extract_reference_file(refname);
	archive_data = slurpfile(&archive_size, "%s", refname);

	/* No passphrase supplied: the archive still lists cleanly. */
	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_support_format_zip_streamable(a));
	/* A small read block exercises the incremental streaming path. */
	assertEqualIntA(a, ARCHIVE_OK,
	    read_open_memory(a, archive_data, archive_size, 7));
	list_all(a);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_close(a));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));

	/* A passphrase callback is registered, as the bsdtar/bsdcpio/bsdunzip
	 * front ends do even when only listing.  Listing must not invoke it;
	 * before this fix the skip tried to decode each entry, calling the
	 * callback (the "Enter passphrase:" prompt) thousands of times. */
	callback_count = 0;
	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_support_format_zip_streamable(a));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_set_passphrase_callback(a, NULL, count_passphrase));
	assertEqualIntA(a, ARCHIVE_OK,
	    read_open_memory(a, archive_data, archive_size, 7));
	list_all(a);
	assertEqualInt(0, callback_count);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_close(a));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));

	free(archive_data);
}
