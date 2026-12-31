/*-
 * Copyright (c) 2019 Martin Matuska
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

#include <locale.h>

static void
test_read_format_lha_filename_UTF16_UTF8(const char *refname)
{
	struct archive *a;
	struct archive_entry *ae;

	/*
	 * Read LHA filename in en_US.UTF-8.
	 */
	if (!setCheckedLocale("en_US.UTF-8", "\xC3\xA4", L'\x00E4')) {
		skipping("en_US.UTF-8 locale not available on this system.");
		return;
	}
	/*
	 * Create a read object only for a test that platform support
	 * a character-set conversion because we can read a character-set
	 * of filenames from the header of an lha archive file and so we
	 * want to test that it works well. 
	 */
	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_all(a));
    if (ARCHIVE_OK != archive_read_set_options(a, "hdrcharset=CP932")) {
        assertEqualInt(ARCHIVE_OK, archive_read_free(a));
        skipping("This system cannot convert character-set"
            " from CP932 to UTF-8.");
        return;
    }
	if (ARCHIVE_OK != archive_read_set_options(a, "hdrcharset=UTF-16")) {
		assertEqualInt(ARCHIVE_OK, archive_read_free(a));
		skipping("This system cannot convert character-set"
		    " from UTF-16 to UTF-8.");
		return;
	}
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_filter_all(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_all(a));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_open_filename(a, refname, 10240));

	/* Note that usual Japanese filenames are tested in other cases */
#if defined(__APPLE__)
 /* NFD normalization */
 /* U:O:A:u:o:a: */
 #define UMLAUT_DIRNAME "\x55\xcc\x88\x4f\xcc\x88\x41\xcc\x88\x75\xcc\x88\x6f"\
	    "\xcc\x88\x61\xcc\x88/"
 /* a:o:u:A:O:U:.txt */
 #define UMLAUT_FNAME "\x61\xcc\x88\x6f\xcc\x88\x75\xcc\x88\x41\xcc\x88"\
	    "\x4f\xcc\x88\x55\xcc\x88.txt"
#else
 /* NFC normalization */
 /* U:O:A:u:o:a: */
 #define UMLAUT_DIRNAME "\xc3\x9c\xc3\x96\xc3\x84\xc3\xbc\xc3\xb6\xc3\xa4/"
 /* a:o:u:A:O:U:.txt */
 #define UMLAUT_FNAME "\xc3\xa4\xc3\xb6\xc3\xbc\xc3\x84\xc3\x96\xc3\x9c.txt"
#endif

/* "Test" in Japanese Katakana */
#define KATAKANA_FNAME "\xe3\x83\x86\xe3\x82\xb9\xe3\x83\x88.txt"
#define KATAKANA_DIRNAME "\xe3\x83\x86\xe3\x82\xb9\xe3\x83\x88/"

	/* Verify regular file. U:O:A:u:o:a:/a:o:u:A:O:U:.txt */
	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualString(UMLAUT_DIRNAME UMLAUT_FNAME, archive_entry_pathname(ae));
	assertEqualInt(12, archive_entry_size(ae));

	/* Verify directory. U:O:A:u:o:a:/ */
	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualString(UMLAUT_DIRNAME, archive_entry_pathname(ae));
	assertEqualInt(0, archive_entry_size(ae));

	/* Verify regular file. U:O:A:u:o:a:/("Test" in Japanese).txt */
	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualString(UMLAUT_DIRNAME KATAKANA_FNAME,
	    archive_entry_pathname(ae));
	assertEqualInt(25, archive_entry_size(ae));

	/* Verify regular file. ("Test" in Japanese)/a:o:u:A:O:U:.txt */
	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualString(KATAKANA_DIRNAME UMLAUT_FNAME,
	    archive_entry_pathname(ae));
	assertEqualInt(12, archive_entry_size(ae));

	/* Verify directory. ("Test" in Japanese)/ */
	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualString(KATAKANA_DIRNAME, archive_entry_pathname(ae));
	assertEqualInt(0, archive_entry_size(ae));

	/* Verify regular file. a:o:u:A:O:U:.txt */
	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualString(UMLAUT_FNAME, archive_entry_pathname(ae));
	assertEqualInt(12, archive_entry_size(ae));

	/* End of archive. */
	assertEqualIntA(a, ARCHIVE_EOF, archive_read_next_header(a, &ae));

	/* Verify archive format. */
	assertEqualIntA(a, ARCHIVE_FILTER_NONE, archive_filter_code(a, 0));
	assertEqualIntA(a, ARCHIVE_FORMAT_LHA, archive_format(a));

	/* Close the archive. */
	assertEqualIntA(a, ARCHIVE_OK, archive_read_close(a));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
}

DEFINE_TEST(test_read_format_lha_filename_UTF16)
{
	/* A sample file was created with Unlha32.dll. */
	const char *refname = "test_read_format_lha_filename_utf16.lzh";
	extract_reference_file(refname);

	test_read_format_lha_filename_UTF16_UTF8(refname);
}

DEFINE_TEST(test_read_format_lha_filename_UTF16_low_zero_byte)
{
	/*
	 * Level-2 LHA archive with UTF-16LE names whose first code unit has a
	 * zero low byte (U+4E00 -> 0x00 0x4e, U+6700 -> 0x00 0x67):
	 *   1. -lh0- dir U+4E00/ + file U+6700.txt, payload "hello"
	 *   2. -lh0- file U+4E00.txt, payload "ok"
	 *   3. -lhd- dir U+6700/ with empty EXT_UTF16_FILENAME
	 */
	static const unsigned char archive_valid[] = {
		0x33, 0x00, 0x2d, 0x6c, 0x68, 0x30, 0x2d, 0x05, 0x00, 0x00,
		0x00, 0x05, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x20,
		0x02, 0xd2, 0x34, 0x55, 0x05, 0x00, 0x00, 0x14, 0x21, 0x07,
		0x00, 0x45, 0x00, 0x4e, 0xff, 0xff, 0x0d, 0x00, 0x44, 0x00,
		0x67, 0x2e, 0x00, 0x74, 0x00, 0x78, 0x00, 0x74, 0x00, 0x00,
		0x00, 0x68, 0x65, 0x6c, 0x6c, 0x6f, 0x2c, 0x00, 0x2d, 0x6c,
		0x68, 0x30, 0x2d, 0x02, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00,
		0x00, 0x00, 0x00, 0x00, 0x00, 0x20, 0x02, 0x6c, 0x1f, 0x55,
		0x05, 0x00, 0x00, 0x71, 0x39, 0x0d, 0x00, 0x44, 0x00, 0x4e,
		0x2e, 0x00, 0x74, 0x00, 0x78, 0x00, 0x74, 0x00, 0x00, 0x00,
		0x6f, 0x6b, 0x29, 0x00, 0x2d, 0x6c, 0x68, 0x64, 0x2d, 0x00,
		0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
		0x00, 0x20, 0x02, 0x00, 0x00, 0x55, 0x05, 0x00, 0x00, 0xa6,
		0xaa, 0x07, 0x00, 0x45, 0x00, 0x67, 0xff, 0xff, 0x03, 0x00,
		0x44, 0x00, 0x00, 0x00
	};
	/* EXT_UTF16_FILENAME starting with UTF-16LE NUL (0x00 0x00). */
	static const unsigned char archive_nul_fname[] = {
		0x26, 0x00, 0x2d, 0x6c, 0x68, 0x30, 0x2d, 0x00, 0x00, 0x00,
		0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x20,
		0x02, 0x00, 0x00, 0x55, 0x05, 0x00, 0x00, 0x5d, 0x86, 0x07,
		0x00, 0x44, 0x00, 0x00, 0x61, 0x00, 0x00, 0x00, 0x00
	};
	/* EXT_UTF16_DIRECTORY starting with UTF-16LE NUL (0x00 0x00). */
	static const unsigned char archive_nul_dirname[] = {
		0x29, 0x00, 0x2d, 0x6c, 0x68, 0x64, 0x2d, 0x00, 0x00, 0x00,
		0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x20,
		0x02, 0x00, 0x00, 0x55, 0x05, 0x00, 0x00, 0xe1, 0x64, 0x07,
		0x00, 0x45, 0x00, 0x00, 0xff, 0xff, 0x03, 0x00, 0x44, 0x00,
		0x00, 0x00
	};
	struct archive *a;
	struct archive_entry *ae;
	char buff[16];

	/* Leading UTF-16LE NUL in EXT_UTF16_FILENAME must still be rejected. */
	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_filter_all(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_all(a));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_open_memory(a, archive_nul_fname,
	    sizeof(archive_nul_fname)));
	assertEqualIntA(a, ARCHIVE_FATAL, archive_read_next_header(a, &ae));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_close(a));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));

	/* Leading UTF-16LE NUL in EXT_UTF16_DIRECTORY must still be rejected. */
	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_filter_all(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_all(a));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_open_memory(a, archive_nul_dirname,
	    sizeof(archive_nul_dirname)));
	assertEqualIntA(a, ARCHIVE_FATAL, archive_read_next_header(a, &ae));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_close(a));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));

	if (!setCheckedLocale("en_US.UTF-8", "\xC3\xA4", L'\x00E4')) {
		skipping("en_US.UTF-8 locale not available on this system.");
		return;
	}
	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_all(a));
	if (ARCHIVE_OK != archive_read_set_options(a, "hdrcharset=UTF-16")) {
		assertEqualInt(ARCHIVE_OK, archive_read_free(a));
		skipping("This system cannot convert character-set"
		    " from UTF-16 to UTF-8.");
		return;
	}
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));

	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_filter_all(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_all(a));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_open_memory(a, archive_valid, sizeof(archive_valid)));

	/* Entry 1: U+4E00/U+6700.txt */
	if (assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae))) {
		assertEqualString("\xe4\xb8\x80/\xe6\x9c\x80.txt",
		    archive_entry_pathname(ae));
		assertEqualInt(5, archive_entry_size(ae));
		assertEqualIntA(a, 5, archive_read_data(a, buff, sizeof(buff)));
		assertEqualMem("hello", buff, 5);
	}

	/* Entry 2: U+4E00.txt */
	if (assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae))) {
		assertEqualString("\xe4\xb8\x80.txt",
		    archive_entry_pathname(ae));
		assertEqualInt(2, archive_entry_size(ae));
		assertEqualIntA(a, 2, archive_read_data(a, buff, sizeof(buff)));
		assertEqualMem("ok", buff, 2);
	}

	/* Entry 3: U+6700/ */
	if (assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae))) {
		assertEqualString("\xe6\x9c\x80/", archive_entry_pathname(ae));
		assertEqualInt(AE_IFDIR, archive_entry_filetype(ae));
	}

	assertEqualIntA(a, ARCHIVE_EOF, archive_read_next_header(a, &ae));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_close(a));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
}

