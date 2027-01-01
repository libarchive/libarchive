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
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */
#include "test.h"

/*
 * Two stored entries named "a" (contents "11111" and "22222"), then
 * one named "b".  No volume or split flags anywhere.  The second
 * "a" used to be taken for the continuation of a file split across
 * volumes purely because its name matched the previous entry, and
 * was dropped.
 */
DEFINE_TEST(test_read_format_rar_duplicate_name)
{
	static const unsigned char rar[] =
	    "\x52\x61\x72\x21\x1a\x07\x00\xcf\x90\x73\x00\x00"
	    "\x0d\x00\x00\x00\x00\x00\x00\x00\xc4\xcc\x74\x00"
	    "\x80\x21\x00\x05\x00\x00\x00\x05\x00\x00\x00\x03"
	    "\xc0\x71\xde\xa0\x00\x00\x00\x00\x1d\x30\x01\x00"
	    "\xa4\x81\x00\x00\x61\x31\x31\x31\x31\x31\x66\xf5"
	    "\x74\x00\x80\x21\x00\x05\x00\x00\x00\x05\x00\x00"
	    "\x00\x03\xde\x18\xa9\x45\x00\x00\x00\x00\x1d\x30"
	    "\x01\x00\xa4\x81\x00\x00\x61\x32\x32\x32\x32\x32"
	    "\x34\x23\x74\x00\x80\x21\x00\x03\x00\x00\x00\x03"
	    "\x00\x00\x00\x03\xfd\x86\xd7\x92\x00\x00\x00\x00"
	    "\x1d\x30\x01\x00\xa4\x81\x00\x00\x62\x33\x33\x33"
	    "\x04\xb0\x7b\x00\x00\x07\x00";
	struct archive *a;
	struct archive_entry *ae;
	char buf[64];

	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_rar(a));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_open_memory(a, rar, sizeof(rar) - 1));

	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualString("a", archive_entry_pathname(ae));
	assertEqualInt(5, archive_read_data(a, buf, sizeof(buf)));
	assertEqualMem(buf, "11111", 5);

	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualString("a", archive_entry_pathname(ae));
	assertEqualInt(5, archive_read_data(a, buf, sizeof(buf)));
	assertEqualMem(buf, "22222", 5);

	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualString("b", archive_entry_pathname(ae));
	assertEqualInt(3, archive_read_data(a, buf, sizeof(buf)));
	assertEqualMem(buf, "333", 3);

	assertEqualIntA(a, ARCHIVE_EOF, archive_read_next_header(a, &ae));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
}
