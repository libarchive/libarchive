/*-
 * Copyright (c) 2026
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in
 *    the documentation and/or other materials provided with the
 *    distribution.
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

static size_t
make_newc_header(unsigned char *p, unsigned int devmajor,
    unsigned int nlink, const char *name, size_t namesize)
{
	const char *s = "070701";
	size_t n = 0;

	memcpy(p + n, s, 6); n += 6;
#define PUT_HEX(v) do { \
	int k; unsigned int u = (unsigned int)(v); \
	for (k = 7; k >= 0; k--) { p[n + k] = "0123456789abcdef"[u & 0xf]; u >>= 4; } \
	n += 8; \
} while (0)
	PUT_HEX(1);		/* ino */
	PUT_HEX(0100644);	/* mode */
	PUT_HEX(0);		/* uid */
	PUT_HEX(0);		/* gid */
	PUT_HEX(nlink);		/* nlink */
	PUT_HEX(0);		/* mtime */
	PUT_HEX(0);		/* filesize */
	PUT_HEX(devmajor);	/* devmajor */
	PUT_HEX(0);		/* devminor */
	PUT_HEX(0);		/* rdevmajor */
	PUT_HEX(0);		/* rdevminor */
	PUT_HEX(namesize);	/* namesize */
	PUT_HEX(0);		/* check */
#undef PUT_HEX
	memcpy(p + n, name, namesize);
	n += namesize;
	while (n % 4 != 0)
		p[n++] = 0;
	return (n);
}

DEFINE_TEST(test_read_format_cpio_devmajor_ubsan)
{
	unsigned char buf[512];
	size_t off = 0;
	struct archive *a;
	struct archive_entry *ae;

	/* A device major of 0x40000000 with nlink > 1 triggers
	 * record_hardlink() -> archive_entry_dev() -> ae_makedev().
	 * On platforms with a 32-bit signed dev_t whose makedev() shifts
	 * the major left by 24 bits, this used to be undefined behavior
	 * (signed left shift overflow) under UBSan. */
	off += make_newc_header(buf + off, 0x40000000U, 2, "test", 5);
	off += make_newc_header(buf + off, 0U, 1, "TRAILER!!!", 11);

	a = archive_read_new();
	assertEqualInt(ARCHIVE_OK, archive_read_support_filter_all(a));
	assertEqualInt(ARCHIVE_OK, archive_read_support_format_all(a));
	assertEqualInt(ARCHIVE_OK, archive_read_open_memory(a, buf, off));
	assertEqualInt(ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualString("test", archive_entry_pathname(ae));
	assertEqualInt(0x40000000, (int)archive_entry_devmajor(ae));
	assert(archive_entry_dev_is_set(ae) != 0);
	/* Calling archive_entry_dev() is the UBSan-sensitive operation. */
	(void)archive_entry_dev(ae);
	assertEqualInt(ARCHIVE_EOF, archive_read_next_header(a, &ae));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
}
