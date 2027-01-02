/*-
 * Copyright (c) 2003-2007 Tim Kientzle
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

static void test_linkify_tar(void)
{
	struct archive_entry *entry, *e2;
	struct archive_entry_linkresolver *resolver;

	/* Initialize the resolver. */
	assert(NULL != (resolver = archive_entry_linkresolver_new()));
	archive_entry_linkresolver_set_strategy(resolver,
	    ARCHIVE_FORMAT_TAR_USTAR);

	/* Create an entry with only 1 link and try to linkify it. */
	assert(NULL != (entry = archive_entry_new()));
	archive_entry_set_pathname(entry, "test1");
	archive_entry_set_ino(entry, 1);
	archive_entry_set_dev(entry, 2);
	archive_entry_set_nlink(entry, 1);
	archive_entry_set_size(entry, 10);
	archive_entry_linkify(resolver, &entry, &e2);

	/* Shouldn't have been changed. */
	assert(e2 == NULL);
	assertEqualInt(10, archive_entry_size(entry));
	assertEqualString("test1", archive_entry_pathname(entry));

	/* Now, try again with an entry that has 2 links. */
	archive_entry_set_pathname(entry, "test2");
	archive_entry_set_nlink(entry, 2);
	archive_entry_set_ino(entry, 2);
	archive_entry_linkify(resolver, &entry, &e2);
	/* Shouldn't be altered, since it wasn't seen before. */
	assert(e2 == NULL);
	assertEqualString("test2", archive_entry_pathname(entry));
	assertEqualString(NULL, archive_entry_hardlink(entry));
	assertEqualInt(10, archive_entry_size(entry));

	/* Match again and make sure it does get altered. */
	archive_entry_linkify(resolver, &entry, &e2);
	assert(e2 == NULL);
	assertEqualString("test2", archive_entry_pathname(entry));
	assertEqualString("test2", archive_entry_hardlink(entry));
	assertEqualInt(0, archive_entry_size(entry));


	/* Dirs should never be matched as hardlinks, regardless. */
	archive_entry_set_pathname(entry, "test3");
	archive_entry_set_nlink(entry, 2);
	archive_entry_set_filetype(entry, AE_IFDIR);
	archive_entry_set_ino(entry, 3);
	archive_entry_set_hardlink(entry, NULL);
	archive_entry_linkify(resolver, &entry, &e2);
	/* Shouldn't be altered, since it wasn't seen before. */
	assert(e2 == NULL);
	assertEqualString("test3", archive_entry_pathname(entry));
	assertEqualString(NULL, archive_entry_hardlink(entry));

	/* Dir, so it shouldn't get matched. */
	archive_entry_linkify(resolver, &entry, &e2);
	assert(e2 == NULL);
	assertEqualString("test3", archive_entry_pathname(entry));
	assertEqualString(NULL, archive_entry_hardlink(entry));

	archive_entry_free(entry);
	archive_entry_linkresolver_free(resolver);
}

static void test_linkify_old_cpio(void)
{
	struct archive_entry *entry, *e2;
	struct archive_entry_linkresolver *resolver;

	/* Initialize the resolver. */
	assert(NULL != (resolver = archive_entry_linkresolver_new()));
	archive_entry_linkresolver_set_strategy(resolver,
	    ARCHIVE_FORMAT_CPIO_POSIX);

	/* Create an entry with 2 link and try to linkify it. */
	assert(NULL != (entry = archive_entry_new()));
	archive_entry_set_pathname(entry, "test1");
	archive_entry_set_ino(entry, 1);
	archive_entry_set_dev(entry, 2);
	archive_entry_set_nlink(entry, 2);
	archive_entry_set_size(entry, 10);
	archive_entry_linkify(resolver, &entry, &e2);

	/* Shouldn't have been changed. */
	assert(e2 == NULL);
	assertEqualInt(10, archive_entry_size(entry));
	assertEqualString("test1", archive_entry_pathname(entry));

	/* Still shouldn't be matched. */
	archive_entry_linkify(resolver, &entry, &e2);
	assert(e2 == NULL);
	assertEqualString("test1", archive_entry_pathname(entry));
	assertEqualString(NULL, archive_entry_hardlink(entry));
	assertEqualInt(10, archive_entry_size(entry));

	archive_entry_free(entry);
	archive_entry_linkresolver_free(resolver);
}

static void test_linkify_new_cpio(void)
{
	struct archive_entry *entry, *e2;
	struct archive_entry_linkresolver *resolver;

	/* Initialize the resolver. */
	assert(NULL != (resolver = archive_entry_linkresolver_new()));
	archive_entry_linkresolver_set_strategy(resolver,
	    ARCHIVE_FORMAT_CPIO_SVR4_NOCRC);

	/* Create an entry with only 1 link and try to linkify it. */
	assert(NULL != (entry = archive_entry_new()));
	archive_entry_set_pathname(entry, "test1");
	archive_entry_set_ino(entry, 1);
	archive_entry_set_dev(entry, 2);
	archive_entry_set_nlink(entry, 1);
	archive_entry_set_size(entry, 10);
	archive_entry_linkify(resolver, &entry, &e2);

	/* Shouldn't have been changed. */
	assert(e2 == NULL);
	assertEqualInt(10, archive_entry_size(entry));
	assertEqualString("test1", archive_entry_pathname(entry));

	/* Now, try again with an entry that has 3 links. */
	archive_entry_set_pathname(entry, "test2");
	archive_entry_set_nlink(entry, 3);
	archive_entry_set_ino(entry, 2);
	archive_entry_linkify(resolver, &entry, &e2);

	/* First time, it just gets swallowed. */
	assert(entry == NULL);
	assert(e2 == NULL);

	/* Match again. */
	assert(NULL != (entry = archive_entry_new()));
	archive_entry_set_pathname(entry, "test3");
	archive_entry_set_ino(entry, 2);
	archive_entry_set_dev(entry, 2);
	archive_entry_set_nlink(entry, 2);
	archive_entry_set_size(entry, 10);
	archive_entry_linkify(resolver, &entry, &e2);

	/* Should get back "test2" and nothing else. */
	assertEqualString("test2", archive_entry_pathname(entry));
	assertEqualInt(0, archive_entry_size(entry));
	archive_entry_free(entry);
	assert(NULL == e2);
	archive_entry_free(e2); /* This should be a no-op. */

	/* Match a third time. */
	assert(NULL != (entry = archive_entry_new()));
	archive_entry_set_pathname(entry, "test4");
	archive_entry_set_ino(entry, 2);
	archive_entry_set_dev(entry, 2);
	archive_entry_set_nlink(entry, 3);
	archive_entry_set_size(entry, 10);
	archive_entry_linkify(resolver, &entry, &e2);

	/* Should get back "test3". */
	assertEqualString("test3", archive_entry_pathname(entry));
	assertEqualInt(0, archive_entry_size(entry));

	/* Since "test4" was the last link, should get it back also. */
	assertEqualString("test4", archive_entry_pathname(e2));
	assertEqualInt(10, archive_entry_size(e2));

	archive_entry_free(entry);
	archive_entry_free(e2);
	archive_entry_linkresolver_free(resolver);
}

static void test_linkify_zero_nlink_tar(void)
{
	struct archive_entry *entry, *e2, *partial;
	struct archive_entry_linkresolver *resolver;
	unsigned int links;

	assert(NULL != (resolver = archive_entry_linkresolver_new()));
	archive_entry_linkresolver_set_strategy(resolver,
	    ARCHIVE_FORMAT_TAR_USTAR);

	/* Solo entry with nlink == 0 should not underflow or report missing links. */
	assert(NULL != (entry = archive_entry_new()));
	archive_entry_set_pathname(entry, "zero_solo");
	archive_entry_set_ino(entry, 10);
	archive_entry_set_dev(entry, 2);
	archive_entry_set_nlink(entry, 0);
	archive_entry_set_size(entry, 10);
	archive_entry_linkify(resolver, &entry, &e2);
	assert(e2 == NULL);
	assertEqualString("zero_solo", archive_entry_pathname(entry));
	assertEqualString(NULL, archive_entry_hardlink(entry));
	assertEqualInt(10, archive_entry_size(entry));

	/* Multiple entries with nlink == 0 should keep matching indefinitely. */
	archive_entry_set_pathname(entry, "zero1");
	archive_entry_set_ino(entry, 11);
	archive_entry_set_dev(entry, 2);
	archive_entry_set_nlink(entry, 0);
	archive_entry_set_size(entry, 10);
	archive_entry_set_hardlink(entry, NULL);
	archive_entry_linkify(resolver, &entry, &e2);
	assert(e2 == NULL);
	assertEqualString("zero1", archive_entry_pathname(entry));
	assertEqualString(NULL, archive_entry_hardlink(entry));
	assertEqualInt(10, archive_entry_size(entry));

	archive_entry_set_pathname(entry, "zero2");
	archive_entry_set_size(entry, 10);
	archive_entry_set_hardlink(entry, NULL);
	archive_entry_linkify(resolver, &entry, &e2);
	assert(e2 == NULL);
	assertEqualString("zero2", archive_entry_pathname(entry));
	assertEqualString("zero1", archive_entry_hardlink(entry));
	assertEqualInt(0, archive_entry_size(entry));

	archive_entry_set_pathname(entry, "zero3");
	archive_entry_set_size(entry, 10);
	archive_entry_set_hardlink(entry, NULL);
	archive_entry_linkify(resolver, &entry, &e2);
	assert(e2 == NULL);
	assertEqualString("zero3", archive_entry_pathname(entry));
	assertEqualString("zero1", archive_entry_hardlink(entry));
	assertEqualInt(0, archive_entry_size(entry));

	/* Directory with nlink == 0 should never be hardlinked. */
	archive_entry_set_pathname(entry, "zerodir");
	archive_entry_set_filetype(entry, AE_IFDIR);
	archive_entry_set_ino(entry, 12);
	archive_entry_set_nlink(entry, 0);
	archive_entry_set_hardlink(entry, NULL);
	archive_entry_linkify(resolver, &entry, &e2);
	assert(e2 == NULL);
	assertEqualString(NULL, archive_entry_hardlink(entry));
	archive_entry_linkify(resolver, &entry, &e2);
	assert(e2 == NULL);
	assertEqualString(NULL, archive_entry_hardlink(entry));

	/* Add one partial entry (nlink=3, seen once) and one complete pair (nlink=2). */
	archive_entry_set_filetype(entry, AE_IFREG);
	archive_entry_set_pathname(entry, "partial");
	archive_entry_set_ino(entry, 13);
	archive_entry_set_nlink(entry, 3);
	archive_entry_set_size(entry, 20);
	archive_entry_set_hardlink(entry, NULL);
	archive_entry_linkify(resolver, &entry, &e2);
	assert(e2 == NULL);
	assertEqualString(NULL, archive_entry_hardlink(entry));

	archive_entry_set_pathname(entry, "done1");
	archive_entry_set_ino(entry, 14);
	archive_entry_set_nlink(entry, 2);
	archive_entry_set_size(entry, 30);
	archive_entry_set_hardlink(entry, NULL);
	archive_entry_linkify(resolver, &entry, &e2);
	assert(e2 == NULL);
	archive_entry_set_pathname(entry, "done2");
	archive_entry_linkify(resolver, &entry, &e2);
	assert(e2 == NULL);
	assertEqualString("done1", archive_entry_hardlink(entry));

	/*
	 * archive_entry_partial_links() must report only entries with a known
	 * missing link count, never nlink == 0 entries with wrapped UINT_MAX counts.
	 */
	links = 99;
	partial = archive_entry_partial_links(resolver, &links);
	assert(partial != NULL);
	if (partial != NULL) {
		assertEqualString("partial", archive_entry_pathname(partial));
		assertEqualInt(2, links);
		archive_entry_free(partial);
	}

	links = 99;
	partial = archive_entry_partial_links(resolver, &links);
	assert(partial == NULL);
	assertEqualInt(0, links);
	if (partial != NULL)
		archive_entry_free(partial);

	/* Cached nlink == 0 entries must still match after partial_links() scan. */
	archive_entry_set_pathname(entry, "zero4");
	archive_entry_set_ino(entry, 11);
	archive_entry_set_nlink(entry, 0);
	archive_entry_set_size(entry, 10);
	archive_entry_set_hardlink(entry, NULL);
	archive_entry_linkify(resolver, &entry, &e2);
	assert(e2 == NULL);
	assertEqualString("zero4", archive_entry_pathname(entry));
	assertEqualString("zero1", archive_entry_hardlink(entry));
	assertEqualInt(0, archive_entry_size(entry));

	archive_entry_free(entry);
	archive_entry_linkresolver_free(resolver);
}

static void test_linkify_zero_nlink_mtree(void)
{
	struct archive_entry *entry, *e2, *partial;
	struct archive_entry_linkresolver *resolver;
	unsigned int links;

	assert(NULL != (resolver = archive_entry_linkresolver_new()));
	archive_entry_linkresolver_set_strategy(resolver,
	    ARCHIVE_FORMAT_MTREE);

	assert(NULL != (entry = archive_entry_new()));
	archive_entry_set_pathname(entry, "m1");
	archive_entry_set_ino(entry, 20);
	archive_entry_set_dev(entry, 2);
	archive_entry_set_nlink(entry, 0);
	archive_entry_set_size(entry, 15);
	archive_entry_linkify(resolver, &entry, &e2);
	assert(e2 == NULL);
	assertEqualString(NULL, archive_entry_hardlink(entry));
	assertEqualInt(15, archive_entry_size(entry));

	archive_entry_set_pathname(entry, "m2");
	archive_entry_set_hardlink(entry, NULL);
	archive_entry_linkify(resolver, &entry, &e2);
	assert(e2 == NULL);
	assertEqualString("m1", archive_entry_hardlink(entry));
	assertEqualInt(15, archive_entry_size(entry));

	archive_entry_set_pathname(entry, "m3");
	archive_entry_set_hardlink(entry, NULL);
	archive_entry_linkify(resolver, &entry, &e2);
	assert(e2 == NULL);
	assertEqualString("m1", archive_entry_hardlink(entry));
	assertEqualInt(15, archive_entry_size(entry));

	links = 99;
	partial = archive_entry_partial_links(resolver, &links);
	assert(partial == NULL);
	assertEqualInt(0, links);
	if (partial != NULL)
		archive_entry_free(partial);

	archive_entry_free(entry);
	archive_entry_linkresolver_free(resolver);
}

static void test_linkify_zero_nlink_old_cpio(void)
{
	struct archive_entry *entry, *e2, *partial;
	struct archive_entry_linkresolver *resolver;
	unsigned int links;

	assert(NULL != (resolver = archive_entry_linkresolver_new()));
	archive_entry_linkresolver_set_strategy(resolver,
	    ARCHIVE_FORMAT_CPIO_POSIX);

	assert(NULL != (entry = archive_entry_new()));
	archive_entry_set_pathname(entry, "o1");
	archive_entry_set_ino(entry, 30);
	archive_entry_set_dev(entry, 2);
	archive_entry_set_nlink(entry, 0);
	archive_entry_set_size(entry, 10);
	archive_entry_linkify(resolver, &entry, &e2);
	assert(e2 == NULL);
	assertEqualString(NULL, archive_entry_hardlink(entry));
	assertEqualInt(10, archive_entry_size(entry));

	archive_entry_set_pathname(entry, "o2");
	archive_entry_linkify(resolver, &entry, &e2);
	assert(e2 == NULL);
	assertEqualString(NULL, archive_entry_hardlink(entry));
	assertEqualInt(10, archive_entry_size(entry));

	links = 99;
	partial = archive_entry_partial_links(resolver, &links);
	assert(partial == NULL);
	assertEqualInt(0, links);
	if (partial != NULL)
		archive_entry_free(partial);

	archive_entry_free(entry);
	archive_entry_linkresolver_free(resolver);
}

static void test_linkify_zero_nlink_new_cpio(void)
{
	struct archive_entry *entry, *e2, *partial;
	struct archive_entry_linkresolver *resolver;
	unsigned int links;

	assert(NULL != (resolver = archive_entry_linkresolver_new()));
	archive_entry_linkresolver_set_strategy(resolver,
	    ARCHIVE_FORMAT_CPIO_SVR4_NOCRC);

	/* Three entries with nlink == 0 sharing an inode. */
	assert(NULL != (entry = archive_entry_new()));
	archive_entry_set_pathname(entry, "c1");
	archive_entry_set_ino(entry, 40);
	archive_entry_set_dev(entry, 2);
	archive_entry_set_nlink(entry, 0);
	archive_entry_set_size(entry, 10);
	archive_entry_linkify(resolver, &entry, &e2);
	assert(entry == NULL);
	assert(e2 == NULL);

	assert(NULL != (entry = archive_entry_new()));
	archive_entry_set_pathname(entry, "c2");
	archive_entry_set_ino(entry, 40);
	archive_entry_set_dev(entry, 2);
	archive_entry_set_nlink(entry, 0);
	archive_entry_set_size(entry, 10);
	archive_entry_linkify(resolver, &entry, &e2);
	assert(entry != NULL);
	assert(e2 == NULL);
	if (entry != NULL) {
		assertEqualString("c1", archive_entry_pathname(entry));
		assertEqualInt(0, archive_entry_size(entry));
		archive_entry_free(entry);
	}

	assert(NULL != (entry = archive_entry_new()));
	archive_entry_set_pathname(entry, "c3");
	archive_entry_set_ino(entry, 40);
	archive_entry_set_dev(entry, 2);
	archive_entry_set_nlink(entry, 0);
	archive_entry_set_size(entry, 10);
	archive_entry_linkify(resolver, &entry, &e2);
	assert(entry != NULL);
	assert(e2 == NULL);
	if (entry != NULL) {
		assertEqualString("c2", archive_entry_pathname(entry));
		assertEqualInt(0, archive_entry_size(entry));
		archive_entry_free(entry);
	}

	/* Flush deferred entry: should emit c3 with full size. */
	entry = NULL;
	archive_entry_linkify(resolver, &entry, &e2);
	assert(entry != NULL);
	assert(e2 == NULL);
	if (entry != NULL) {
		assertEqualString("c3", archive_entry_pathname(entry));
		assertEqualString(NULL, archive_entry_hardlink(entry));
		assertEqualInt(10, archive_entry_size(entry));
		archive_entry_free(entry);
	}

	/* No more deferred entries remain. */
	entry = NULL;
	archive_entry_linkify(resolver, &entry, &e2);
	assert(entry == NULL);
	assert(e2 == NULL);

	/* Solo entry with nlink == 0 should flush cleanly with full size. */
	assert(NULL != (entry = archive_entry_new()));
	archive_entry_set_pathname(entry, "csolo");
	archive_entry_set_ino(entry, 41);
	archive_entry_set_dev(entry, 2);
	archive_entry_set_nlink(entry, 0);
	archive_entry_set_size(entry, 25);
	archive_entry_linkify(resolver, &entry, &e2);
	assert(entry == NULL);
	assert(e2 == NULL);

	entry = NULL;
	archive_entry_linkify(resolver, &entry, &e2);
	assert(entry != NULL);
	assert(e2 == NULL);
	if (entry != NULL) {
		assertEqualString("csolo", archive_entry_pathname(entry));
		assertEqualString(NULL, archive_entry_hardlink(entry));
		assertEqualInt(25, archive_entry_size(entry));
		archive_entry_free(entry);
	}

	entry = NULL;
	archive_entry_linkify(resolver, &entry, &e2);
	assert(entry == NULL);
	assert(e2 == NULL);

	links = 99;
	partial = archive_entry_partial_links(resolver, &links);
	assert(partial == NULL);
	assertEqualInt(0, links);
	if (partial != NULL)
		archive_entry_free(partial);

	/* Undrained nlink == 0 entry should be released cleanly on free. */
	assert(NULL != (entry = archive_entry_new()));
	archive_entry_set_pathname(entry, "cundrained");
	archive_entry_set_ino(entry, 42);
	archive_entry_set_dev(entry, 2);
	archive_entry_set_nlink(entry, 0);
	archive_entry_set_size(entry, 30);
	archive_entry_linkify(resolver, &entry, &e2);
	assert(entry == NULL);
	assert(e2 == NULL);

	archive_entry_linkresolver_free(resolver);
}

static void test_linkify_mixed_and_excess_nlink(void)
{
	struct archive_entry *entry, *e2, *partial;
	struct archive_entry_linkresolver *resolver;
	unsigned int links;

	assert(NULL != (resolver = archive_entry_linkresolver_new()));
	archive_entry_linkresolver_set_strategy(resolver,
	    ARCHIVE_FORMAT_TAR_USTAR);

	/* nlink == 2 followed by nlink == 0 on same (dev, ino): matches and evicts. */
	assert(NULL != (entry = archive_entry_new()));
	archive_entry_set_pathname(entry, "mix1");
	archive_entry_set_ino(entry, 50);
	archive_entry_set_dev(entry, 2);
	archive_entry_set_nlink(entry, 2);
	archive_entry_set_size(entry, 10);
	archive_entry_linkify(resolver, &entry, &e2);
	assert(e2 == NULL);
	assertEqualString(NULL, archive_entry_hardlink(entry));

	archive_entry_set_pathname(entry, "mix2");
	archive_entry_set_nlink(entry, 0);
	archive_entry_linkify(resolver, &entry, &e2);
	assert(e2 == NULL);
	assertEqualString("mix1", archive_entry_hardlink(entry));
	assertEqualInt(0, archive_entry_size(entry));

	/* nlink == 0 followed by nlink == 2 entries: stays cached indefinitely. */
	archive_entry_set_pathname(entry, "mix3");
	archive_entry_set_ino(entry, 51);
	archive_entry_set_nlink(entry, 0);
	archive_entry_set_size(entry, 10);
	archive_entry_set_hardlink(entry, NULL);
	archive_entry_linkify(resolver, &entry, &e2);
	assert(e2 == NULL);
	assertEqualString(NULL, archive_entry_hardlink(entry));

	archive_entry_set_pathname(entry, "mix4");
	archive_entry_set_nlink(entry, 2);
	archive_entry_set_size(entry, 10);
	archive_entry_set_hardlink(entry, NULL);
	archive_entry_linkify(resolver, &entry, &e2);
	assert(e2 == NULL);
	assertEqualString("mix3", archive_entry_hardlink(entry));
	assertEqualInt(0, archive_entry_size(entry));

	archive_entry_set_pathname(entry, "mix5");
	archive_entry_set_nlink(entry, 2);
	archive_entry_set_size(entry, 10);
	archive_entry_set_hardlink(entry, NULL);
	archive_entry_linkify(resolver, &entry, &e2);
	assert(e2 == NULL);
	assertEqualString("mix3", archive_entry_hardlink(entry));
	assertEqualInt(0, archive_entry_size(entry));

	/* Excess links beyond declared nlink == 2 start a new group without underflow. */
	archive_entry_set_pathname(entry, "ex1");
	archive_entry_set_ino(entry, 52);
	archive_entry_set_nlink(entry, 2);
	archive_entry_set_size(entry, 10);
	archive_entry_set_hardlink(entry, NULL);
	archive_entry_linkify(resolver, &entry, &e2);
	assert(e2 == NULL);
	assertEqualString(NULL, archive_entry_hardlink(entry));

	archive_entry_set_pathname(entry, "ex2");
	archive_entry_linkify(resolver, &entry, &e2);
	assert(e2 == NULL);
	assertEqualString("ex1", archive_entry_hardlink(entry));
	assertEqualInt(0, archive_entry_size(entry));

	archive_entry_set_pathname(entry, "ex3");
	archive_entry_set_size(entry, 10);
	archive_entry_set_hardlink(entry, NULL);
	archive_entry_linkify(resolver, &entry, &e2);
	assert(e2 == NULL);
	assertEqualString(NULL, archive_entry_hardlink(entry));
	assertEqualInt(10, archive_entry_size(entry));

	links = 99;
	partial = archive_entry_partial_links(resolver, &links);
	assert(partial != NULL);
	if (partial != NULL) {
		assertEqualString("ex3", archive_entry_pathname(partial));
		assertEqualInt(1, links);
		archive_entry_free(partial);
	}

	links = 99;
	partial = archive_entry_partial_links(resolver, &links);
	assert(partial == NULL);
	assertEqualInt(0, links);
	if (partial != NULL)
		archive_entry_free(partial);

	archive_entry_free(entry);
	archive_entry_linkresolver_free(resolver);
}

DEFINE_TEST(test_link_resolver)
{
	test_linkify_tar();
	test_linkify_old_cpio();
	test_linkify_new_cpio();
	test_linkify_zero_nlink_tar();
	test_linkify_zero_nlink_mtree();
	test_linkify_zero_nlink_old_cpio();
	test_linkify_zero_nlink_new_cpio();
	test_linkify_mixed_and_excess_nlink();
}

DEFINE_TEST(test_link_resolver_unicode_win)
{
#if !defined(_WIN32) || defined(__CYGWIN__)
	skipping("This test is meant to verify unicode string handling"
	    " on Windows with UTF-16 names");
	return;
#else
	struct archive_entry *entry, *e2;
	struct archive_entry_linkresolver *resolver;

	/* Initialize the resolver. */
	assert(NULL != (resolver = archive_entry_linkresolver_new()));
	archive_entry_linkresolver_set_strategy(resolver,
	    ARCHIVE_FORMAT_TAR_USTAR);

	/* Create an entry with a unicode filename and 2 links. */
	assert(NULL != (entry = archive_entry_new()));
	archive_entry_copy_pathname_w(entry, L"\u4f60\u597d.txt");
	archive_entry_set_ino(entry, 1);
	archive_entry_set_dev(entry, 2);
	archive_entry_set_nlink(entry, 2);
	archive_entry_set_size(entry, 10);
	archive_entry_linkify(resolver, &entry, &e2);

	/* Shouldn't be altered, since it wasn't seen before. */
	assert(e2 == NULL);
	assertEqualWString(L"\u4f60\u597d.txt", archive_entry_pathname_w(entry));
	assertEqualWString(NULL, archive_entry_hardlink_w(entry));
	assertEqualInt(10, archive_entry_size(entry));

	/* Link to the same file contents, but a new unicode name. */
	archive_entry_copy_pathname_w(entry, L"\u518d\u89c1.txt");
	archive_entry_linkify(resolver, &entry, &e2);

	/* Size & link path should have changed. */
	assert(e2 == NULL);
	assertEqualWString(L"\u518d\u89c1.txt", archive_entry_pathname_w(entry));
	assertEqualWString(L"\u4f60\u597d.txt", archive_entry_hardlink_w(entry));
	assertEqualInt(0, archive_entry_size(entry));

	archive_entry_free(entry);
	archive_entry_linkresolver_free(resolver);
#endif
}
