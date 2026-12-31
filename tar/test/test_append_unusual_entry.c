/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 Jake Huneau
 * All rights reserved.
 */
#include "test.h"

/*
 * -r and -u must not take an entry that is read with a warning or an error
 * for the end of the archive: the new entries would overwrite it.
 */

#define	BLOCK	512

static void
set_header(char *h, const char *name, char type, unsigned size)
{
	unsigned sum = 0;
	int i;

	memset(h, 0, BLOCK);
	strcpy(h, name);
	strcpy(h + 100, "0000644");
	strcpy(h + 108, "0000000");
	strcpy(h + 116, "0000000");
	snprintf(h + 124, 12, "%011o", size);
	strcpy(h + 136, "00000000001");
	memset(h + 148, ' ', 8);
	h[156] = type;
	memcpy(h + 257, "ustar\00000", 8);
	for (i = 0; i < BLOCK; i++)
		sum += (unsigned char)h[i];
	snprintf(h + 148, 8, "%06o", sum);
}

static void
test_append(const char *mode)
{
	static const char attr[] = "30 LIBARCHIVE.symlinktype=zzz\n";
	char archive[7 * BLOCK];
	char *p;
	size_t s;

	memset(archive, 0, sizeof(archive));
	set_header(archive, "a", '0', 0);
	set_header(archive + BLOCK, "pax", 'x', sizeof(attr) - 1);
	memcpy(archive + 2 * BLOCK, attr, sizeof(attr) - 1);
	set_header(archive + 3 * BLOCK, "b", '0', 0);
	set_header(archive + 4 * BLOCK, "c", '0', 0);

	/* The unknown symlink type of "b" is only a warning. */
	assertMakeBinFile("warn.tar", 0644, sizeof(archive), archive);
	failure("-%s", mode);
	assertEqualInt(0, systemf("%s -%sf warn.tar new >warn.out 2>warn.err",
	    testprog, mode));
	assertEmptyFile("warn.out");
	assertEmptyFile("warn.err");
	systemf("%s -tf warn.tar >list.out 2>list.err", testprog);
	failure("-%s", mode);
	assertTextFileContents("a\nb\nc\nnew\n", "list.out");

	/* With a bad checksum, the end of the archive is not known. */
	archive[3 * BLOCK] = 'B';
	assertMakeBinFile("damaged.tar", 0644, sizeof(archive), archive);
	failure("-%s", mode);
	assert(0 != systemf("%s -%sf damaged.tar new "
	    ">damaged.out 2>damaged.err", testprog, mode));
	assertEmptyFile("damaged.out");
	assertNonEmptyFile("damaged.err");
	p = slurpfile(&s, "damaged.tar");
	if (assert(p != NULL)) {
		failure("-%s", mode);
		if (assertEqualInt(sizeof(archive), s))
			assertEqualMem(archive, p, s);
	}
	free(p);
}

DEFINE_TEST(test_append_unusual_entry)
{
	assertMakeFile("new", 0644, "new");
	test_append("r");
	test_append("u");
}
