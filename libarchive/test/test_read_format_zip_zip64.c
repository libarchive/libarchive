/*-
 * Copyright (c) 2013 Tim Kientzle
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
 * Sample file was created with:
 *    echo file0 | zip
 * Info-Zip uses Zip64 extensions in this case.
 */
static void
verify_file0_seek(struct archive *a)
{
	struct archive_entry *ae;

	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualString("-", archive_entry_pathname(ae));
	assertEqualInt(AE_IFREG | 0660, archive_entry_mode(ae));
	assertEqualInt(6, archive_entry_size(ae));
#ifdef HAVE_ZLIB_H
	{
		char data[16];
		assertEqualIntA(a, 6, archive_read_data(a, data, 16));
		assertEqualMem(data, "file0\x0a", 6);
	}
#endif
	assertEqualIntA(a, ARCHIVE_EOF, archive_read_next_header(a, &ae));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_close(a));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
}

static void
verify_file0_stream(struct archive *a, int size_known)
{
	struct archive_entry *ae;

	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualString("-", archive_entry_pathname(ae));
	assertEqualInt(AE_IFREG | 0664, archive_entry_mode(ae));
	if (size_known) {
		// zip64b has the uncompressed size at the beginning,
		// plus CRC and compressed size using length-at-end.
		assert(archive_entry_size_is_set(ae));
		assertEqualInt(6, archive_entry_size(ae));
	} else {
		// zip64a does not have a size at the beginning at all.
		assert(!archive_entry_size_is_set(ae));
	}
#ifdef HAVE_ZLIB_H
	{
		char data[16];
		assertEqualIntA(a, 6, archive_read_data(a, data, 16));
		assertEqualMem(data, "file0\x0a", 6);
	}
#endif
	assertEqualIntA(a, ARCHIVE_EOF, archive_read_next_header(a, &ae));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_close(a));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
}

DEFINE_TEST(test_read_format_zip_zip64a)
{
	const char *refname = "test_read_format_zip_zip64a.zip";
	struct archive *a;
	char *p;
	size_t s;

	extract_reference_file(refname);
	p = slurpfile(&s, "%s", refname);

	/* First read with seeking. */
	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_zip_seekable(a));
	assertEqualIntA(a, ARCHIVE_OK, read_open_memory_seek(a, p, s, 1));
	verify_file0_seek(a);

	/* Then read streaming. */
	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_zip_streamable(a));
	assertEqualIntA(a, ARCHIVE_OK, read_open_memory_seek(a, p, s, 1));
	verify_file0_stream(a, 0);
	free(p);
}

DEFINE_TEST(test_read_format_zip_zip64b)
{
	const char *refname = "test_read_format_zip_zip64b.zip";
	struct archive *a;
	char *p;
	size_t s;

	extract_reference_file(refname);
	p = slurpfile(&s, "%s", refname);

	/* First read with seeking. */
	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_zip_seekable(a));
	assertEqualIntA(a, ARCHIVE_OK, read_open_memory_seek(a, p, s, 1));
	verify_file0_seek(a);

	/* Then read streaming. */
	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_zip_streamable(a));
	assertEqualIntA(a, ARCHIVE_OK, read_open_memory_seek(a, p, s, 1));
	verify_file0_stream(a, 1);
	free(p);
}

static void
put_le16(unsigned char *p, uint16_t v)
{
	p[0] = (unsigned char)(v & 0xff);
	p[1] = (unsigned char)((v >> 8) & 0xff);
}

static void
put_le32(unsigned char *p, uint32_t v)
{
	p[0] = (unsigned char)(v & 0xff);
	p[1] = (unsigned char)((v >> 8) & 0xff);
	p[2] = (unsigned char)((v >> 16) & 0xff);
	p[3] = (unsigned char)((v >> 24) & 0xff);
}

static void
put_le64(unsigned char *p, uint64_t v)
{
	put_le32(p, (uint32_t)(v & 0xffffffffU));
	put_le32(p + 4, (uint32_t)(v >> 32));
}

/*
 * Build a minimal 98-byte Zip64 archive layout:
 *   [0..55]  Zip64 EOCD record (56 bytes)
 *   [56..75] Zip64 EOCD locator (20 bytes)
 *   [76..97] Regular EOCD with Zip64 sentinel values (22 bytes)
 */
static void
build_minimal_zip64(unsigned char buf[98], const char sig[4],
    uint64_t eocd64_size_field, uint64_t cd_size, uint64_t cd_offset,
    uint64_t eocd64_offset)
{
	memset(buf, 0, 98);

	/* Zip64 EOCD record at offset 0. */
	memcpy(buf, sig, 4);
	put_le64(buf + 4, eocd64_size_field);
	put_le16(buf + 12, 45); /* version made by */
	put_le16(buf + 14, 45); /* version needed */
	put_le32(buf + 16, 0);  /* disk number */
	put_le32(buf + 20, 0);  /* cd start disk */
	put_le64(buf + 24, 0);  /* entries on this disk */
	put_le64(buf + 32, 0);  /* total entries */
	put_le64(buf + 40, cd_size);
	put_le64(buf + 48, cd_offset);

	/* Zip64 EOCD locator at offset 56. */
	memcpy(buf + 56, "PK\006\007", 4);
	put_le32(buf + 60, 0); /* disk with Zip64 EOCD */
	put_le64(buf + 64, eocd64_offset);
	put_le32(buf + 72, 1); /* total disks */

	/* Traditional EOCD at offset 76 with Zip64 sentinels so read_eocd()
	 * does not bid and only read_zip64_eocd() is exercised. */
	memcpy(buf + 76, "PK\005\006", 4);
	put_le16(buf + 80, 0xffff);
	put_le16(buf + 82, 0xffff);
	put_le16(buf + 84, 0xffff);
	put_le16(buf + 86, 0xffff);
	put_le32(buf + 88, 0xffffffffU);
	put_le32(buf + 92, 0xffffffffU);
	put_le16(buf + 96, 0);
}

DEFINE_TEST(test_read_format_zip_zip64_eocd_validation)
{
	unsigned char buf[98];
	struct archive *a;
	struct archive_entry *ae;

	/* 1. Valid minimal empty Zip64 archive must open cleanly. */
	build_minimal_zip64(buf, "PK\006\006", 44, 0, 0, 0);
	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_support_format_zip_seekable(a));
	assertEqualIntA(a, ARCHIVE_OK,
	    read_open_memory_seek(a, buf, sizeof(buf), 1));
	assertEqualIntA(a, ARCHIVE_EOF, archive_read_next_header(a, &ae));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_close(a));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));

	/* 2. Invalid Zip64 EOCD signature must be rejected. */
	build_minimal_zip64(buf, "XXXX", 44, 0, 0, 0);
	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_support_format_zip_seekable(a));
	assertEqualIntA(a, ARCHIVE_FATAL,
	    read_open_memory_seek(a, buf, sizeof(buf), 1));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));

	/* 3. Out-of-range central directory offset (> INT64_MAX) must be rejected. */
	build_minimal_zip64(buf, "PK\006\006", 44, 0,
	    UINT64_C(0x8000000000000000), 0);
	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_support_format_zip_seekable(a));
	assertEqualIntA(a, ARCHIVE_FATAL,
	    read_open_memory_seek(a, buf, sizeof(buf), 1));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));

	/* 4. Central directory extending past Zip64 EOCD must be rejected. */
	build_minimal_zip64(buf, "PK\006\006", 44, 64, 0, 0);
	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_support_format_zip_seekable(a));
	assertEqualIntA(a, ARCHIVE_FATAL,
	    read_open_memory_seek(a, buf, sizeof(buf), 1));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));

	/* 5. Wrapping cd_offset + cd_size must be rejected. */
	build_minimal_zip64(buf, "PK\006\006", 44,
	    UINT64_C(0xffffffffffffffff), 1, 0);
	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_support_format_zip_seekable(a));
	assertEqualIntA(a, ARCHIVE_FATAL,
	    read_open_memory_seek(a, buf, sizeof(buf), 1));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));

	/* 6. Zip64 EOCD record extending past its locator must be rejected. */
	build_minimal_zip64(buf, "PK\006\006", 60, 0, 0, 0);
	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_support_format_zip_seekable(a));
	assertEqualIntA(a, ARCHIVE_FATAL,
	    read_open_memory_seek(a, buf, sizeof(buf), 1));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
}

/*
 * A Zip64 archive with data prepended, as in a self-extracting
 * archive.  All recorded offsets are relative to the start of the
 * Zip data, and the central directory entry carries its local
 * header offset in a Zip64 extra field.  Layout after the stub:
 * local header and stored data for "a.txt", central directory,
 * Zip64 EOCD record and locator, then a regular EOCD with Zip64
 * sentinel values.
 */
DEFINE_TEST(test_read_format_zip_zip64_prepended)
{
	unsigned char buf[308];
	unsigned char *p = buf + 100; /* Start of the Zip data. */
	struct archive *a;
	struct archive_entry *ae;
	char data[16];

	memset(buf, 'S', 100);
	memset(p, 0, sizeof(buf) - 100);

	/* Local file header at offset 0. */
	memcpy(p, "PK\003\004", 4);
	put_le16(p + 4, 45);	/* version needed */
	put_le32(p + 14, 0xed4fe3eaU); /* crc32 of the data */
	put_le32(p + 18, 12);	/* compressed size */
	put_le32(p + 22, 12);	/* uncompressed size */
	put_le16(p + 26, 5);	/* filename length */
	memcpy(p + 30, "a.txt", 5);
	memcpy(p + 35, "hello zip64\n", 12);

	/* Central directory at offset 47, 63 bytes. */
	memcpy(p + 47, "PK\001\002", 4);
	put_le16(p + 47 + 4, 45); /* version made by */
	put_le16(p + 47 + 6, 45); /* version needed */
	put_le32(p + 47 + 16, 0xed4fe3eaU);
	put_le32(p + 47 + 20, 12);
	put_le32(p + 47 + 24, 12);
	put_le16(p + 47 + 28, 5);  /* filename length */
	put_le16(p + 47 + 30, 12); /* extra length */
	put_le32(p + 47 + 42, 0xffffffffU); /* Zip64 offset follows */
	memcpy(p + 47 + 46, "a.txt", 5);
	put_le16(p + 47 + 51, 0x0001); /* Zip64 extra field */
	put_le16(p + 47 + 53, 8);
	put_le64(p + 47 + 55, 0); /* local header offset */

	/* Zip64 EOCD record at offset 110. */
	memcpy(p + 110, "PK\006\006", 4);
	put_le64(p + 110 + 4, 44);
	put_le16(p + 110 + 12, 45);
	put_le16(p + 110 + 14, 45);
	put_le64(p + 110 + 24, 1);  /* entries on this disk */
	put_le64(p + 110 + 32, 1);  /* total entries */
	put_le64(p + 110 + 40, 63); /* central directory size */
	put_le64(p + 110 + 48, 47); /* central directory offset */

	/* Zip64 EOCD locator at offset 166. */
	memcpy(p + 166, "PK\006\007", 4);
	put_le64(p + 166 + 8, 110); /* Zip64 EOCD offset */
	put_le32(p + 166 + 16, 1);  /* total disks */

	/* Regular EOCD at offset 186 with Zip64 sentinels. */
	memcpy(p + 186, "PK\005\006", 4);
	put_le16(p + 186 + 4, 0xffff);
	put_le16(p + 186 + 6, 0xffff);
	put_le16(p + 186 + 8, 0xffff);
	put_le16(p + 186 + 10, 0xffff);
	put_le32(p + 186 + 12, 0xffffffffU);
	put_le32(p + 186 + 16, 0xffffffffU);

	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_support_format_zip_seekable(a));
	assertEqualIntA(a, ARCHIVE_OK,
	    read_open_memory_seek(a, buf, sizeof(buf), 1));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualString("a.txt", archive_entry_pathname(ae));
	assertEqualInt(12, archive_entry_size(ae));
	assertEqualIntA(a, 12, archive_read_data(a, data, sizeof(data)));
	assertEqualMem(data, "hello zip64\n", 12);
	assertEqualIntA(a, ARCHIVE_EOF, archive_read_next_header(a, &ae));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_close(a));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
}
