/*-
 * Copyright (c) 2003-2021 Wei-Cheng Pan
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

DEFINE_TEST(test_read_format_rar_filter)
{
    const char *refname = "test_read_format_rar_filter.rar";
    struct archive *a;
    struct archive_entry *ae;
    char *buff[12];
    const char signature[12] = {
        0x4d, 0x5a, 0x90, 0x00,
        0x03, 0x00, 0x00, 0x00,
        0x04, 0x00, 0x00, 0x00,
    };

    extract_reference_file(refname);
    assert((a = archive_read_new()) != NULL);
    assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_all(a));
    assertEqualIntA(a, ARCHIVE_OK, archive_read_support_filter_all(a));
    assertEqualIntA(a, ARCHIVE_OK, archive_read_open_filename(a, refname, 10240));

    assertA(0 == archive_read_next_header(a, &ae));
    assertEqualString("bsdcat.exe", archive_entry_pathname(ae));
    assertA((int)archive_entry_mtime(ae));
    assertEqualInt(204288, archive_entry_size(ae));
    assertA(12 == archive_read_data(a, buff, 12));
    assertEqualMem(buff, signature, 12);

    assertA(1 == archive_read_next_header(a, &ae));
    assertEqualInt(1, archive_file_count(a));
    assertEqualIntA(a, ARCHIVE_OK, archive_read_close(a));
    assertEqualInt(ARCHIVE_OK, archive_read_free(a));
}

/*
 * Filter state must not carry over from one entry to the next.
 *
 * If a client stops reading an entry while filter output is still waiting
 * to be returned, that output must be discarded, not returned as the
 * beginning of the next entry.  Filters that have not run yet and stored
 * filter programs must be discarded as well.
 */
DEFINE_TEST(test_read_format_rar_filter_skip_partial)
{
    const char *refname = "test_read_format_rar_filter_skip_partial.rar";
    const char first[] = "First: unfiltered, filtered, filtered again.\n";
    const char second[] = "Second: unfiltered, filtered.\n";
    char buff[128];
    struct archive *a;
    struct archive_entry *ae;
    const void *block;
    size_t block_size;
    int64_t offset;
    int blocks_read, i, r;

    extract_reference_file(refname);

    /* Both entries are correct when read completely. */
    assert((a = archive_read_new()) != NULL);
    assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_rar(a));
    assertEqualIntA(a, ARCHIVE_OK,
        archive_read_open_filename(a, refname, 10240));
    assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
    assertEqualString("first.txt", archive_entry_pathname(ae));
    assertEqualIntA(a, sizeof(first) - 1,
        archive_read_data(a, buff, sizeof(buff)));
    assertEqualMem(buff, first, sizeof(first) - 1);
    assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
    assertEqualString("second.txt", archive_entry_pathname(ae));
    assertEqualIntA(a, sizeof(second) - 1,
        archive_read_data(a, buff, sizeof(buff)));
    assertEqualMem(buff, second, sizeof(second) - 1);
    assertEqualIntA(a, ARCHIVE_EOF, archive_read_next_header(a, &ae));
    assertEqualInt(ARCHIVE_OK, archive_read_free(a));

    /* Abandon the first entry after every possible number of blocks. */
    r = ARCHIVE_OK;
    for (blocks_read = 0; r == ARCHIVE_OK && blocks_read < 100;
        blocks_read++) {
        assert((a = archive_read_new()) != NULL);
        assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_rar(a));
        assertEqualIntA(a, ARCHIVE_OK,
            archive_read_open_filename(a, refname, 10240));

        assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
        for (i = 0; r == ARCHIVE_OK && i < blocks_read; i++)
            r = archive_read_data_block(a, &block, &block_size, &offset);
        failure("Reading first entry, block %d", i);
        assert(r == ARCHIVE_OK || r == ARCHIVE_EOF);

        assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
        assertEqualString("second.txt", archive_entry_pathname(ae));
        memset(buff, 0, sizeof(buff));
        failure("First entry abandoned after %d blocks", blocks_read);
        assertEqualIntA(a, sizeof(second) - 1,
            archive_read_data(a, buff, sizeof(buff)));
        failure("First entry abandoned after %d blocks", blocks_read);
        assertEqualMem(buff, second, sizeof(second) - 1);

        assertEqualIntA(a, ARCHIVE_EOF, archive_read_next_header(a, &ae));
        assertEqualInt(ARCHIVE_OK, archive_read_free(a));
    }
    /* Make sure the loop covered the whole first entry. */
    assertEqualInt(ARCHIVE_EOF, r);
    assert(blocks_read > 2);
}
