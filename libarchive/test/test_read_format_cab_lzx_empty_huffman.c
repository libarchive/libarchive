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
 * Regression tests for CAB LZX empty Huffman tables (lookup_bits == 0).
 */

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

static size_t
build_cab_lzx(unsigned char *dst, size_t dst_cap,
    const unsigned char *payload, size_t payload_len, uint16_t uncomp_size)
{
	const uint32_t coff_files = 36 + 8;
	const uint32_t cfdata_off = coff_files + 16 + 2;
	const size_t total = cfdata_off + 8 + payload_len;

	if (total > dst_cap)
		return (0);

	memset(dst, 0, total);
	/* CFHEADER (36 bytes) */
	memcpy(dst, "MSCF", 4);
	put_le32(dst + 8, (uint32_t)total);
	put_le32(dst + 16, coff_files);
	dst[24] = 3; /* versionMinor */
	dst[25] = 1; /* versionMajor */
	put_le16(dst + 26, 1); /* cFolders */
	put_le16(dst + 28, 1); /* cFiles */

	/* CFFOLDER (8 bytes) at offset 36: LZX with 15-bit window (0x0f03) */
	put_le32(dst + 36, cfdata_off);
	put_le16(dst + 40, 1); /* cCFData */
	put_le16(dst + 42, 0x0f03); /* COMPTYPE_LZX | (15 << 8) */

	/* CFFILE (18 bytes) at offset 44 */
	put_le32(dst + 44, uncomp_size);
	dst[60] = 'a';
	dst[61] = '\0';

	/* CFDATA (8 bytes + payload) at offset 62 */
	put_le32(dst + 62, 0); /* csum = 0 (unchecked) */
	put_le16(dst + 66, (uint16_t)payload_len);
	put_le16(dst + 68, uncomp_size);
	memcpy(dst + 70, payload, payload_len);

	return (total);
}

static void
test_cab_lzx_empty_pretree(void)
{
	/*
	 * LZX verbatim block bitstream (16-bit LE words, MSB-first):
	 *   1 bit  : translation = 0
	 *   3 bits : block_type  = 1 (VERBATIM_BLOCK)
	 *  24 bits : block_size  = 0x8000 (32768)
	 *  80 bits : pre-tree for main[0..255] = all zeros (empty tree!)
	 *  80 bits : pre-tree for main[256..]  = all zeros
	 *  80 bits : pre-tree for length tree  = all zeros
	 *
	 * First 32 bits: 0_001_0000_0000_1000 | 0000_0000_0000_0000
	 *   Word 0 = 0x1008 -> LE bytes 0x08, 0x10
	 *   Remaining words = 0x0000
	 */
	unsigned char payload[36];
	unsigned char cab[128];
	size_t cab_len;
	struct archive *a;
	struct archive_entry *ae;
	const void *buff;
	size_t size;
	int64_t offset;

	memset(payload, 0, sizeof(payload));
	payload[0] = 0x08;
	payload[1] = 0x10;

	cab_len = build_cab_lzx(cab, sizeof(cab), payload, sizeof(payload), 0x8000);
	assert(cab_len > 0);

	assert((a = archive_read_new()) != NULL);
	if (a == NULL)
		return;
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_cab(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_open_memory(a, cab, cab_len));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	/* Empty pre-tree must be rejected rather than fabricating 32 KiB. */
	assertEqualInt(ARCHIVE_FATAL,
	    archive_read_data_block(a, &buff, &size, &offset));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
}

static void
test_cab_lzx_empty_maintree(void)
{
	/*
	 * LZX verbatim block where the pre-trees are valid 1-bit codes
	 * (symbols 0 and 18 each have bitlen 1, so code '0' -> symbol 0
	 * (delta 0, keeps bitlen 0) and code '1' -> symbol 18 (run of zeros)),
	 * producing an all-zero main tree (mt.lookup_bits == 0).
	 *
	 * Bit layout:
	 *   1 bit  : translation = 0
	 *   3 bits : block_type  = 1 (VERBATIM_BLOCK)
	 *  24 bits : block_size  = 16 (0x000010)
	 *  80 bits : pre-tree for main[0..255]:
	 *            sym 0 = 1 (0001), sym 1..17 = 0, sym 18 = 1 (0001), sym 19 = 0
	 *  256 bits: 256 '0' bits (each decodes sym 0 -> bitlen stays 0)
	 *  80 bits : pre-tree for main[256..495] (240 symbols for w_bits=15):
	 *            sym 0 = 1 (0001), sym 1..17 = 0, sym 18 = 1 (0001), sym 19 = 0
	 *  240 bits: 240 '0' bits (each decodes sym 0 -> bitlen stays 0)
	 * Total = 28 + 80 + 256 + 80 + 240 = 684 bits = 86 bytes.
	 */
	unsigned char payload[96];
	unsigned char cab[180];
	size_t cab_len;
	struct archive *a;
	struct archive_entry *ae;
	const void *buff;
	size_t size;
	int64_t offset;
	unsigned char bits[768];
	size_t bitpos = 0;
	size_t i;

	memset(bits, 0, sizeof(bits));
	/* translation=0 (1 bit), block_type=1 (001), block_size=16 */
	bits[3] = 1;
	bits[23] = 1; /* bit 4 of 24-bit block_size -> 16 */
	bitpos = 28;

	/* Pre-tree 1: sym 0 = 1 (bitpos+3), sym 18 = 1 (bitpos+18*4+3) */
	bits[bitpos + 3] = 1;
	bits[bitpos + 18 * 4 + 3] = 1;
	bitpos += 80;

	/* 256 zero bits for main[0..255] */
	bitpos += 256;

	/* Pre-tree 2: sym 0 = 1, sym 18 = 1 */
	bits[bitpos + 3] = 1;
	bits[bitpos + 18 * 4 + 3] = 1;
	bitpos += 80;

	/* 240 zero bits for main[256..495] */
	bitpos += 240;

	memset(payload, 0, sizeof(payload));
	for (i = 0; i < sizeof(payload); i += 2) {
		uint16_t w = 0;
		size_t b;
		for (b = 0; b < 16; b++) {
			size_t idx = (i * 8) + b;
			w = (uint16_t)((w << 1) | (idx < bitpos ? bits[idx] : 0));
		}
		put_le16(payload + i, w);
	}

	cab_len = build_cab_lzx(cab, sizeof(cab), payload, sizeof(payload), 16);
	assert(cab_len > 0);

	assert((a = archive_read_new()) != NULL);
	if (a == NULL)
		return;
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_cab(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_open_memory(a, cab, cab_len));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	/* Empty main tree must be rejected instead of decoding stale tbl[0]. */
	assertEqualInt(ARCHIVE_FATAL,
	    archive_read_data_block(a, &buff, &size, &offset));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
}

DEFINE_TEST(test_read_format_cab_lzx_empty_huffman)
{
	test_cab_lzx_empty_pretree();
	test_cab_lzx_empty_maintree();
}
