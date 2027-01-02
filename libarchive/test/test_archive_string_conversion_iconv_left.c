/*-
 * Copyright (c) 2026 David Benbennick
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

#define __LIBARCHIVE_TEST
#include "archive_string.h"

/*
 * After EILSEQ or EINVAL, iconv() should stop at the offending bytes and
 * still count them in the input length.  Some glibc converters have already
 * counted them as used: CP949 reports EILSEQ for a string that ends in the bytes
 * a2 e8 with no input remaining.  The iconv loop then subtracted one more
 * byte, the length wrapped around to SIZE_MAX, and the next iconv() call
 * read past the end of the input.
 *
 * Whatever the platform's iconv does with these two bytes, the conversion
 * must stay inside the buffer (observable to AddressSanitizer), keep the
 * three convertible bytes, and add at most one replacement per bad byte.
 * A platform without a CP949 converter skips the test.
 */
DEFINE_TEST(test_archive_string_conversion_iconv_left)
{
	static const char name[] = { 'a', 'b', 'c', (char)0xa2, (char)0xe8 };
	struct archive *a;
	struct archive_string_conv *sc;
	struct archive_string as;
	char *buf;

	assert((a = archive_read_new()) != NULL);
	/* From CP949 to the character set of the "C" locale. */
	sc = archive_string_conversion_from_charset(a, "CP949", 0);
	if (sc == NULL) {
		skipping("This system cannot convert character-set from CP949");
		assertEqualInt(ARCHIVE_OK, archive_read_free(a));
		return;
	}

	/* An exact-length heap buffer: any read past its end is out of bounds. */
	assert((buf = malloc(sizeof(name))) != NULL);
	memcpy(buf, name, sizeof(name));

	archive_string_init(&as);
	/* The two bytes are not an ASCII character, so the result is a failure. */
	assertEqualInt(-1, archive_strncpy_l(&as, buf, sizeof(name), sc));
	if (assert(as.s != NULL)) {
		assert(as.length >= 3 && as.length <= 5);
		assertEqualMem(as.s, "abc", 3);
		assertEqualInt(0, as.s[as.length]);
	}

	archive_string_free(&as);
	free(buf);
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
}
