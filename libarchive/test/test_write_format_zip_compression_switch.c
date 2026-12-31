/* SPDX-License-Identifier: BSD-2-Clause */

#include "test.h"

/*
 * Switching per-entry ZIP compression from another method (such as zstd,
 * lzma, or xz) to deflate and writing an empty regular file must not leave
 * stale bytes from the previous compressor in the shared zip->stream union
 * (specifically deflate.next_in / deflate.avail_in).
 */
static void
verify_switch_to_deflate(const char *label,
    int (*set_first)(struct archive *), size_t first_size)
{
	struct archive *a;
	struct archive_entry *ae;
	static const char payload[] = "hello libarchive";
	char *buf;
	char readbuf[32];
	size_t bufsize = 64 * 1024;
	size_t used = 0;
	int r;

	assert((buf = malloc(bufsize)) != NULL);
	assert((a = archive_write_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_write_set_format_zip(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_write_add_filter_none(a));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_write_open_memory(a, buf, bufsize, &used));

	/* Check whether the first compression method is supported. */
	r = set_first(a);
	if (r != ARCHIVE_OK) {
		assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
		assertEqualInt(ARCHIVE_OK, archive_write_free(a));
		free(buf);
		return;
	}

	/* Entry #1 with the first compression method. */
	assert((ae = archive_entry_new()) != NULL);
	archive_entry_copy_pathname(ae, "first.bin");
	archive_entry_set_mode(ae, AE_IFREG | 0644);
	archive_entry_set_size(ae, (la_int64_t)first_size);
	failure("%s (first_size=%zu): write header #1", label, first_size);
	assertEqualIntA(a, ARCHIVE_OK, archive_write_header(a, ae));
	if (first_size > 0) {
		failure("%s: write data #1", label);
		assertEqualIntA(a, (int)first_size,
		    archive_write_data(a, payload, first_size));
	}

	/* Switch to deflate and write a 0-byte regular file (no write_data). */
	r = archive_write_zip_set_compression_deflate(a);
	if (r != ARCHIVE_OK) {
		archive_entry_free(ae);
		assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
		assertEqualInt(ARCHIVE_OK, archive_write_free(a));
		free(buf);
		return;
	}
	archive_entry_copy_pathname(ae, "empty.bin");
	archive_entry_set_size(ae, 0);
	failure("%s (first_size=%zu): write header #2", label, first_size);
	assertEqualIntA(a, ARCHIVE_OK, archive_write_header(a, ae));
	archive_entry_free(ae);

	failure("%s (first_size=%zu): close archive", label, first_size);
	assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));

	/* Read back and verify both entries. */
	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_zip(a));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_open_memory(a, buf, used));

	failure("%s (first_size=%zu): read header #1", label, first_size);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualString("first.bin", archive_entry_pathname(ae));
	if (first_size > 0) {
		assertEqualIntA(a, (int)first_size,
		    archive_read_data(a, readbuf, sizeof(readbuf)));
		assertEqualMem(readbuf, payload, first_size);
	} else {
		assertEqualIntA(a, 0,
		    archive_read_data(a, readbuf, sizeof(readbuf)));
	}

	failure("%s (first_size=%zu): read header #2", label, first_size);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualString("empty.bin", archive_entry_pathname(ae));
	assertEqualInt(0, archive_entry_size(ae));
	failure("%s (first_size=%zu): empty.bin must decompress to 0 bytes",
	    label, first_size);
	assertEqualIntA(a, 0, archive_read_data(a, readbuf, sizeof(readbuf)));

	assertEqualIntA(a, ARCHIVE_EOF, archive_read_next_header(a, &ae));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_close(a));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
	free(buf);
}

DEFINE_TEST(test_write_format_zip_compression_switch)
{
	struct archive *a;
	int have_deflate;

	assert((a = archive_write_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_write_set_format_zip(a));
	have_deflate =
	    (archive_write_zip_set_compression_deflate(a) == ARCHIVE_OK);
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));

	if (!have_deflate) {
		skipping("ZIP deflate compression not supported");
		return;
	}

	verify_switch_to_deflate("zstd->deflate",
	    archive_write_zip_set_compression_zstd, 16);
	verify_switch_to_deflate("zstd->deflate",
	    archive_write_zip_set_compression_zstd, 0);
	verify_switch_to_deflate("lzma->deflate",
	    archive_write_zip_set_compression_lzma, 16);
	verify_switch_to_deflate("xz->deflate",
	    archive_write_zip_set_compression_xz, 16);
	verify_switch_to_deflate("xz->deflate",
	    archive_write_zip_set_compression_xz, 0);
	verify_switch_to_deflate("bzip2->deflate",
	    archive_write_zip_set_compression_bzip2, 16);
	verify_switch_to_deflate("bzip2->deflate",
	    archive_write_zip_set_compression_bzip2, 0);
	verify_switch_to_deflate("store->deflate",
	    archive_write_zip_set_compression_store, 16);
	verify_switch_to_deflate("store->deflate",
	    archive_write_zip_set_compression_store, 0);
}
