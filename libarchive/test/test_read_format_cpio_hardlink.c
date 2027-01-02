/*-
 * Copyright (c) 2026 harmless-bot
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

#define FILES	2000	/* Files with several links on each device. */
#define DEVS	2
#define LINKS	3
#define ROUNDS	(LINKS + 1)

/* Append a newc header for an empty regular file. */
static size_t
add_entry(char *p, const char *name, int dev, int ino, int nlink)
{
	size_t len = strlen(name) + 1, used;

	used = snprintf(p, 111, "070701%08x%08x%08x%08x%08x%08x%08x%08x%08x"
	    "%08x%08x%08x%08x", ino, 0100644, 0, 0, nlink, 0, 0, 0, dev, 0, 0,
	    (int)len, 0);
	memcpy(p + used, name, len);
	used += len;
	while (used % 4 != 0)
		p[used++] = '\0';
	return (used);
}

/* Visit the inodes in a different order in each round. */
static int
inode(int round, int i)
{
	static const int step[ROUNDS] = { 1, 7, 1999, 1237 };

	return ((int)((long)i * step[round] % FILES) + 1);
}

/*
 * Entries with the same device and inode are links to the first one.  Many
 * files are waiting for their links at the same time, the same inodes are used
 * on two devices, and an inode which is seen again after all of its links were
 * found is a new file.
 */
DEFINE_TEST(test_read_format_cpio_hardlink)
{
	const size_t size = (size_t)ROUNDS * DEVS * FILES * 128 + 1024;
	struct archive_entry *ae;
	struct archive *a;
	char name[32], first[32];
	char *buff;
	size_t used = 0;
	int dev, i, ino, round;

	assert((buff = calloc(1, size)) != NULL);
	if (buff == NULL)
		return;
	for (round = 0; round < ROUNDS; round++)
		for (i = 0; i < FILES; i++)
			for (dev = 1; dev <= DEVS; dev++) {
				ino = inode(round, i);
				snprintf(name, sizeof(name), "%d-%d-%d", round,
				    dev, ino);
				used += add_entry(buff + used, name, dev, ino,
				    LINKS);
			}
	/* A file with a single link is never a link to another one. */
	used += add_entry(buff + used, "single", 1, 1, 1);
	used += add_entry(buff + used, "TRAILER!!!", 0, 0, 1);
	assert(used <= size);

	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_filter_all(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_all(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_open_memory(a, buff, used));
	for (round = 0; round < ROUNDS; round++)
		for (i = 0; i < FILES; i++)
			for (dev = 1; dev <= DEVS; dev++) {
				ino = inode(round, i);
				failure("round %d dev %d ino %d", round, dev,
				    ino);
				if (!assertEqualIntA(a, ARCHIVE_OK,
				    archive_read_next_header(a, &ae)))
					goto done;
				snprintf(name, sizeof(name), "%d-%d-%d", round,
				    dev, ino);
				assertEqualString(name,
				    archive_entry_pathname(ae));
				snprintf(first, sizeof(first), "0-%d-%d", dev,
				    ino);
				failure("round %d dev %d ino %d", round, dev,
				    ino);
				assertEqualString(
				    round % LINKS == 0 ? NULL : first,
				    archive_entry_hardlink(ae));
			}
	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualString("single", archive_entry_pathname(ae));
	assertEqualString(NULL, archive_entry_hardlink(ae));
	assertEqualIntA(a, ARCHIVE_EOF, archive_read_next_header(a, &ae));
	assertEqualInt(ARCHIVE_FORMAT_CPIO_SVR4_NOCRC, archive_format(a));
done:
	/* The files whose links didn't all come are freed here. */
	assertEqualIntA(a, ARCHIVE_OK, archive_read_close(a));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
	free(buff);
}

#define MANY	250000	/* Files whose second link never comes. */

struct many {
	int	next;
	char	buff[64 * 1024];
};

/* Make the archive a block at a time, so it is never all in memory. */
static la_ssize_t
many_read(struct archive *a, void *client_data, const void **p)
{
	struct many *m = client_data;
	char name[16];
	size_t used = 0;

	(void)a;
	while (m->next <= MANY && used + 256 <= sizeof(m->buff)) {
		if (m->next < MANY) {
			snprintf(name, sizeof(name), "%d", m->next);
			used += add_entry(m->buff + used, name, 1,
			    m->next + 1, 2);
		} else
			used += add_entry(m->buff + used, "TRAILER!!!", 0, 0,
			    1);
		m->next++;
	}
	*p = m->buff;
	return ((la_ssize_t)used);
}

/*
 * Every file says it has two links, so all of them wait for a link at the same
 * time.  If looking up a link becomes a linear search again, this test takes
 * tens of seconds instead of well under one.
 */
DEFINE_TEST(test_read_format_cpio_hardlink_many)
{
	struct archive_entry *ae;
	struct archive *a;
	struct many *m;
	char name[16];
	int i;

	assert((m = calloc(1, sizeof(*m))) != NULL);
	if (m == NULL)
		return;
	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_cpio(a));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_open(a, m, NULL, many_read, NULL));
	for (i = 0; i < MANY; i++) {
		failure("file %d", i);
		if (!assertEqualIntA(a, ARCHIVE_OK,
		    archive_read_next_header(a, &ae)))
			break;
		snprintf(name, sizeof(name), "%d", i);
		if (!assertEqualString(name, archive_entry_pathname(ae)) ||
		    !assertEqualString(NULL, archive_entry_hardlink(ae)))
			break;
	}
	if (i == MANY)
		assertEqualIntA(a, ARCHIVE_EOF,
		    archive_read_next_header(a, &ae));
	/* The files still waiting for a link are freed here. */
	assertEqualIntA(a, ARCHIVE_OK, archive_read_close(a));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
	free(m);
}
