/*-
 * Copyright (c) 2026 libarchive contributors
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
 * Self-extracting cabinets: the cabinet is either stored inside a
 * section of the executable or appended after its last section.
 */

#define CAB_CONTENT	"hello\n"
#define PE_OFFSET	0x40
#define PE_SECTION	(PE_OFFSET + 0x18 + 0xe0)
#define PE_RAW_ADDR	0x400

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

/* Write an uncompressed cabinet holding one file "a" to dst. */
static size_t
build_cab(unsigned char *dst)
{
	const uint32_t coff_files = 36 + 8;
	const uint32_t cfdata_off = coff_files + 16 + 2;
	const size_t len = sizeof(CAB_CONTENT) - 1;
	const size_t total = cfdata_off + 8 + len;

	memset(dst, 0, total);
	/* CFHEADER (36 bytes) */
	memcpy(dst, "MSCF", 4);
	put_le32(dst + 8, (uint32_t)total);
	put_le32(dst + 16, coff_files);
	dst[24] = 3; /* versionMinor */
	dst[25] = 1; /* versionMajor */
	put_le16(dst + 26, 1); /* cFolders */
	put_le16(dst + 28, 1); /* cFiles */

	/* CFFOLDER (8 bytes) at offset 36: no compression */
	put_le32(dst + 36, cfdata_off);
	put_le16(dst + 40, 1); /* cCFData */
	put_le16(dst + 42, 0); /* COMPTYPE_NONE */

	/* CFFILE (18 bytes) at offset 44 */
	put_le32(dst + 44, (uint32_t)len);
	dst[60] = 'a';
	dst[61] = '\0';

	/* CFDATA (8 bytes + data) at offset 62 */
	put_le32(dst + 62, 0); /* csum = 0 (unchecked) */
	put_le16(dst + 66, (uint16_t)len);
	put_le16(dst + 68, (uint16_t)len);
	memcpy(dst + 70, CAB_CONTENT, len);

	return (total);
}

/*
 * Build a PE executable with one section that ends at sec_end, and
 * store a cabinet at cab_offset.  If valid_pe is zero, the PE signature
 * is left out.  Return the size of the file.
 */
static size_t
build_sfx(unsigned char **buff, size_t sec_end, size_t cab_offset,
    int valid_pe)
{
	unsigned char *p;
	size_t size;

	size = (cab_offset > sec_end ? cab_offset : sec_end) + 128;
	assert((p = calloc(1, size)) != NULL);
	if (p == NULL)
		return (0);

	/* DOS header */
	memcpy(p, "MZ", 2);
	put_le32(p + 0x3c, PE_OFFSET);

	/* COFF header with a PE32 optional header and one section */
	if (valid_pe)
		memcpy(p + PE_OFFSET, "PE\0\0", 4);
	put_le16(p + PE_OFFSET + 0x04, 0x14c); /* Machine: i386 */
	put_le16(p + PE_OFFSET + 0x06, 1); /* NumberOfSections */
	put_le16(p + PE_OFFSET + 0x14, 0xe0); /* SizeOfOptionalHeader */
	put_le16(p + PE_OFFSET + 0x18, 0x10b); /* PE32 magic */

	/* Section header */
	memcpy(p + PE_SECTION, ".text", 5);
	put_le32(p + PE_SECTION + 0x10,
	    (uint32_t)(sec_end - PE_RAW_ADDR)); /* SizeOfRawData */
	put_le32(p + PE_SECTION + 0x14, PE_RAW_ADDR); /* PointerToRawData */

	build_cab(p + cab_offset);
	*buff = p;
	return (size);
}

/* Input that can only be read forward, like a pipe. */
struct stream {
	const unsigned char *buff;
	size_t size;
	size_t offset;
	unsigned char block[10240];
};

static ssize_t
stream_read(struct archive *a, void *client_data, const void **buff)
{
	struct stream *s = client_data;
	size_t len;

	(void)a; /* UNUSED */
	len = s->size - s->offset;
	if (len > sizeof(s->block))
		len = sizeof(s->block);
	memcpy(s->block, s->buff + s->offset, len);
	s->offset += len;
	*buff = s->block;
	return ((ssize_t)len);
}

static int
open_sfx(struct archive *a, struct stream *s, int seekable)
{
	if (seekable)
		return (archive_read_open_memory(a, s->buff, s->size));
	return (archive_read_open(a, s, NULL, stream_read, NULL));
}

static void
verify_sfx(size_t sec_end, size_t cab_offset, int seekable)
{
	struct archive *a;
	struct archive_entry *ae;
	struct stream s;
	unsigned char *sfx;
	char buff[32];
	size_t size;
	ssize_t len = sizeof(CAB_CONTENT) - 1;

	size = build_sfx(&sfx, sec_end, cab_offset, 1);
	if (size == 0)
		return;
	memset(&s, 0, sizeof(s));
	s.buff = sfx;
	s.size = size;

	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_all(a));
	assertEqualIntA(a, ARCHIVE_OK, open_sfx(a, &s, seekable));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualInt(ARCHIVE_FORMAT_CAB, archive_format(a));
	assertEqualString("a", archive_entry_pathname(ae));
	assertEqualInt(len, archive_read_data(a, buff, sizeof(buff)));
	assertEqualMem(buff, CAB_CONTENT, len);
	assertEqualIntA(a, ARCHIVE_EOF, archive_read_next_header(a, &ae));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_close(a));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
	free(sfx);
}

DEFINE_TEST(test_read_format_cab_sfx_section)
{
	/* Cabinet stored inside the section, found by the forward search. */
	verify_sfx(1024 * 1024, 64 * 1024, 1);
	verify_sfx(1024 * 1024, 64 * 1024, 0);
}

DEFINE_TEST(test_read_format_cab_sfx_overlay)
{
	/* Cabinet appended after the last section, at 600k. */
	verify_sfx(600 * 1024, 600 * 1024, 1);
}

DEFINE_TEST(test_read_format_cab_sfx_overlay_no_seek)
{
	struct archive *a;
	struct stream s;
	unsigned char *sfx;
	size_t size;

	/*
	 * Finding the overlay without seeking would mean buffering
	 * everything before it, so the reader does not try.
	 */
	size = build_sfx(&sfx, 600 * 1024, 600 * 1024, 1);
	if (size == 0)
		return;
	memset(&s, 0, sizeof(s));
	s.buff = sfx;
	s.size = size;

	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_all(a));
	assertEqualIntA(a, ARCHIVE_FATAL, open_sfx(a, &s, 0));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
	free(sfx);
}

DEFINE_TEST(test_read_format_cab_sfx_overlay_no_pe)
{
	struct archive *a;
	unsigned char *sfx;
	size_t size;

	/* Without a PE signature there is no overlay to look at. */
	size = build_sfx(&sfx, 600 * 1024, 600 * 1024, 0);
	if (size == 0)
		return;

	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_all(a));
	assertEqualIntA(a, ARCHIVE_FATAL,
	    archive_read_open_memory(a, sfx, size));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
	free(sfx);
}
