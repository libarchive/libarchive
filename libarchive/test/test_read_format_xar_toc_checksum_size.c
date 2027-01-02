/*-
 * Copyright (c) 2026 mizuki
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
 * The TOC declares a 4 GiB checksum.  A checksum is a digest, so
 * this must be rejected outright; the declared size used to be
 * passed to __archive_read_ahead(), which sized its copy buffer
 * from it.
 */
DEFINE_TEST(test_read_format_xar_toc_checksum_size)
{
	static const unsigned char xar[] =
	    "\x78\x61\x72\x21\x00\x1c\x00\x01\x00\x00\x00\x00"
	    "\x00\x00\x00\x66\x00\x00\x00\x00\x00\x00\x00\x87"
	    "\x00\x00\x00\x01\x78\x9c\x45\x4e\xdb\x09\x80\x30"
	    "\x10\x5b\x45\x5c\xe0\x54\xa4\x52\x88\xb7\x8b\xd4"
	    "\x2b\x16\x9f\xd8\x0a\xea\xf4\xda\x22\xf8\x95\x17"
	    "\x21\xc1\xd9\xed\x8c\xb0\x1a\x86\x19\xc4\x8c\xfe"
	    "\x98\x19\xab\xb5\x5e\x02\x17\xa0\x8f\xc1\xbb\x5b"
	    "\xb8\xae\x74\xad\x55\x53\x69\x05\x4a\x06\xe8\xef"
	    "\x58\x37\x49\xe6\xfa\x36\x2f\x73\xc6\xd2\xcd\xc2"
	    "\x03\x28\x21\xc2\xb5\x09\xc7\x1c\x94\x28\x28\x8a"
	    "\x17\xd2\x2c\xc5\x07\x0f\x24\xac\x2d\x5c\x00\x00"
	    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
	    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
	    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
	    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
	    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
	    "\x00\x00";
	struct archive *a;
	struct archive_entry *ae;

	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_filter_all(a));
	if (ARCHIVE_OK != archive_read_support_format_xar(a)) {
		skipping("XAR format unsupported");
		assertEqualInt(ARCHIVE_OK, archive_read_free(a));
		return;
	}
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_open_memory(a, xar, sizeof(xar) - 1));

	assertA(ARCHIVE_FATAL == archive_read_next_header(a, &ae));
	assertEqualString(archive_error_string(a),
	    "Invalid TOC checksum size");
	assert(archive_errno(a) != 0);

	assertEqualIntA(a, ARCHIVE_OK, archive_read_close(a));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
}
