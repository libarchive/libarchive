/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2027 libarchive contributors
 * All rights reserved.
 */
#include "test.h"

/*
 * Merging multiple cpio archives (or combining disk files with @archive
 * inputs) into a cpio archive must keep each input's inode namespace
 * separate so hardlink groups from different inputs are never joined.
 */

static unsigned long
parse_field(const char *p, size_t len, int base)
{
	char buf[16];

	assert(len < sizeof(buf));
	memcpy(buf, p, len);
	buf[len] = '\0';
	return (strtoul(buf, NULL, base));
}

static int
find_newc_ino(const char *data, size_t size, const char *name,
    unsigned long *ino_out)
{
	size_t pos = 0;

	while (pos + 110 <= size) {
		unsigned long ino, namesize, filesize;
		size_t name_end, body_start, next_pos;

		if (memcmp(data + pos, "070701", 6) != 0)
			return (0);
		ino = parse_field(data + pos + 6, 8, 16);
		filesize = parse_field(data + pos + 54, 8, 16);
		namesize = parse_field(data + pos + 94, 8, 16);
		if (namesize == 0 || pos + 110 + namesize > size)
			return (0);
		if (strcmp(data + pos + 110, "TRAILER!!!") == 0)
			return (0);
		if (strcmp(data + pos + 110, name) == 0) {
			*ino_out = ino;
			return (1);
		}
		name_end = pos + 110 + namesize;
		body_start = name_end + ((4 - (name_end & 3)) & 3);
		if (body_start + filesize > size)
			return (0);
		next_pos = body_start + filesize;
		pos = next_pos + ((4 - (next_pos & 3)) & 3);
	}
	return (0);
}

static int
find_odc_ino(const char *data, size_t size, const char *name,
    unsigned long *ino_out)
{
	size_t pos = 0;

	while (pos + 76 <= size) {
		unsigned long ino, namesize, filesize;

		if (memcmp(data + pos, "070707", 6) != 0)
			return (0);
		ino = parse_field(data + pos + 12, 6, 8);
		namesize = parse_field(data + pos + 59, 6, 8);
		filesize = parse_field(data + pos + 65, 11, 8);
		if (namesize == 0 || pos + 76 + namesize > size)
			return (0);
		if (strcmp(data + pos + 76, "TRAILER!!!") == 0)
			return (0);
		if (strcmp(data + pos + 76, name) == 0) {
			*ino_out = ino;
			return (1);
		}
		if (pos + 76 + namesize + filesize > size)
			return (0);
		pos += 76 + namesize + filesize;
	}
	return (0);
}

static void
test_merge_format(const char *fmt)
{
	char dir[64];

	failure("format=%s", fmt);
	assertEqualInt(0,
	    systemf("%s -cf a.%s --format %s -C A a1 a2 >a.out 2>a.err",
		testprog, fmt, fmt));
	assertEmptyFile("a.out");
	assertEmptyFile("a.err");

	failure("format=%s", fmt);
	assertEqualInt(0,
	    systemf("%s -cf b.%s --format %s -C B b1 b2 >b.out 2>b.err",
		testprog, fmt, fmt));
	assertEmptyFile("b.out");
	assertEmptyFile("b.err");

	failure("format=%s", fmt);
	assertEqualInt(0,
	    systemf("%s -cf merged.%s --format %s @a.%s @b.%s >m.out 2>m.err",
		testprog, fmt, fmt, fmt, fmt));
	assertEmptyFile("m.out");
	assertEmptyFile("m.err");

	snprintf(dir, sizeof(dir), "ext_%s", fmt);
	assertMakeDir(dir, 0755);
	assertChdir(dir);
	failure("format=%s", fmt);
	assertEqualInt(0,
	    systemf("%s -xf ../merged.%s >x.out 2>x.err", testprog, fmt));
	assertEmptyFile("x.out");
	assertEmptyFile("x.err");
	failure("format=%s", fmt);
	assertFileContents("from-A", 6, "a1");
	failure("format=%s", fmt);
	assertFileContents("from-A", 6, "a2");
	failure("format=%s", fmt);
	assertFileContents("from-B", 6, "b1");
	failure("format=%s", fmt);
	assertFileContents("from-B", 6, "b2");
	failure("format=%s", fmt);
	assertIsHardlink("a1", "a2");
	failure("format=%s", fmt);
	assertIsHardlink("b1", "b2");
	failure("format=%s", fmt);
	assertIsNotHardlink("a1", "b1");
	assertChdir("..");
}

DEFINE_TEST(test_cpio_merge_hardlinks)
{
	char *data;
	size_t size;
	unsigned long ino_c1, ino_c2, ino_d1, ino_d2;

	/*
	 * Create two independent hardlink groups with nlink == 3 (archiving
	 * two links of each), so bsdtar's own cpio reader keeps the first
	 * group open past its second link and exposes any inode collision.
	 */
	assertMakeDir("A", 0755);
	assertMakeFile("A/a1", 0644, "from-A");
	assertMakeHardlink("A/a2", "A/a1");
	assertMakeHardlink("A/a3", "A/a1");

	assertMakeDir("B", 0755);
	assertMakeFile("B/b1", 0644, "from-B");
	assertMakeHardlink("B/b2", "B/b1");
	assertMakeHardlink("B/b3", "B/b1");

	test_merge_format("newc");
	test_merge_format("odc");
	test_merge_format("bin");
	test_merge_format("pwb");

	/*
	 * Also verify on-wire header inode numbers for nlink == 2 groups
	 * (complete groups) in newc and odc formats, where readers such as
	 * GNU cpio would still link b1/b2 to a1 if their inodes collided.
	 */
	assertMakeDir("C", 0755);
	assertMakeFile("C/c1", 0644, "from-C");
	assertMakeHardlink("C/c2", "C/c1");

	assertMakeDir("D", 0755);
	assertMakeFile("D/d1", 0644, "from-D");
	assertMakeHardlink("D/d2", "D/d1");

	assertEqualInt(0,
	    systemf("%s -cf c.newc --format newc -C C c1 c2", testprog));
	assertEqualInt(0,
	    systemf("%s -cf d.newc --format newc -C D d1 d2", testprog));
	assertEqualInt(0,
	    systemf("%s -cf cd.newc --format newc @c.newc @d.newc", testprog));
	data = slurpfile(&size, "cd.newc");
	if (assert(data != NULL)) {
		assert(find_newc_ino(data, size, "c1", &ino_c1));
		assert(find_newc_ino(data, size, "c2", &ino_c2));
		assert(find_newc_ino(data, size, "d1", &ino_d1));
		assert(find_newc_ino(data, size, "d2", &ino_d2));
		assert(ino_c1 != 0);
		assert(ino_d1 != 0);
		assertEqualInt((long long)ino_c1, (long long)ino_c2);
		assertEqualInt((long long)ino_d1, (long long)ino_d2);
		assert(ino_c1 != ino_d1);
		free(data);
	}

	assertEqualInt(0,
	    systemf("%s -cf c.odc --format odc -C C c1 c2", testprog));
	assertEqualInt(0,
	    systemf("%s -cf d.odc --format odc -C D d1 d2", testprog));
	assertEqualInt(0,
	    systemf("%s -cf cd.odc --format odc @c.odc @d.odc", testprog));
	data = slurpfile(&size, "cd.odc");
	if (assert(data != NULL)) {
		assert(find_odc_ino(data, size, "c1", &ino_c1));
		assert(find_odc_ino(data, size, "c2", &ino_c2));
		assert(find_odc_ino(data, size, "d1", &ino_d1));
		assert(find_odc_ino(data, size, "d2", &ino_d2));
		assert(ino_c1 != 0);
		assert(ino_d1 != 0);
		assertEqualInt((long long)ino_c1, (long long)ino_c2);
		assertEqualInt((long long)ino_d1, (long long)ino_d2);
		assert(ino_c1 != ino_d1);
		free(data);
	}

	/*
	 * Verify mixing disk files with @archive inputs keeps disk hardlinks
	 * intact (including when deferred past an @archive) and distinct from
	 * entries in the appended archive.
	 */
	assertMakeDir("E", 0755);
	assertMakeFile("E/e1", 0644, "from-E");
	assertMakeHardlink("E/e2", "E/e1");
	assertMakeHardlink("E/e3", "E/e1");

	assertEqualInt(0,
	    systemf("%s -cf mix1.newc --format newc -C E e1 -C .. @a.newc -C E e2",
		testprog));
	assertMakeDir("ext_mix1", 0755);
	assertChdir("ext_mix1");
	assertEqualInt(0, systemf("%s -xf ../mix1.newc", testprog));
	assertFileContents("from-E", 6, "e1");
	assertFileContents("from-E", 6, "e2");
	assertFileContents("from-A", 6, "a1");
	assertFileContents("from-A", 6, "a2");
	assertIsHardlink("e1", "e2");
	assertIsHardlink("a1", "a2");
	assertIsNotHardlink("e1", "a1");
	assertChdir("..");

	assertEqualInt(0,
	    systemf("%s -cf mix2.newc --format newc -C E e1 e2 -C .. @a.newc",
		testprog));
	assertMakeDir("ext_mix2", 0755);
	assertChdir("ext_mix2");
	assertEqualInt(0, systemf("%s -xf ../mix2.newc", testprog));
	assertFileContents("from-E", 6, "e1");
	assertFileContents("from-E", 6, "e2");
	assertFileContents("from-A", 6, "a1");
	assertFileContents("from-A", 6, "a2");
	assertIsHardlink("e1", "e2");
	assertIsHardlink("a1", "a2");
	assertIsNotHardlink("e1", "a1");
	assertChdir("..");

	/*
	 * Verify cross-format cpio merges (odc -> newc and newc -> odc).
	 */
	assertEqualInt(0,
	    systemf("%s -cf x_o2n.newc --format newc @a.odc @b.odc", testprog));
	assertMakeDir("ext_o2n", 0755);
	assertChdir("ext_o2n");
	assertEqualInt(0, systemf("%s -xf ../x_o2n.newc", testprog));
	assertFileContents("from-A", 6, "a1");
	assertFileContents("from-A", 6, "a2");
	assertFileContents("from-B", 6, "b1");
	assertFileContents("from-B", 6, "b2");
	assertIsHardlink("a1", "a2");
	assertIsHardlink("b1", "b2");
	assertIsNotHardlink("a1", "b1");
	assertChdir("..");

	/*
	 * Verify directories in one odc archive do not share an inode with
	 * hardlinked regular files in a subsequent odc archive.
	 */
	assertMakeDir("Ddir", 0755);
	assertMakeDir("Ddir/sub", 0755);
	assertEqualInt(0,
	    systemf("%s -cf dir.odc --format odc -C Ddir sub", testprog));
	assertEqualInt(0,
	    systemf("%s -cf dir_b.odc --format odc @dir.odc @b.odc", testprog));
	data = slurpfile(&size, "dir_b.odc");
	if (assert(data != NULL)) {
		unsigned long ino_sub, ino_b1, ino_b2;

		assert(find_odc_ino(data, size, "sub", &ino_sub));
		assert(find_odc_ino(data, size, "b1", &ino_b1));
		assert(find_odc_ino(data, size, "b2", &ino_b2));
		assert(ino_b1 != 0);
		assertEqualInt((long long)ino_b1, (long long)ino_b2);
		assert(ino_sub != ino_b1);
		free(data);
	}

	/*
	 * Exercise hash table growth (> 64 distinct hardlink groups per input
	 * archive) when merging two archives.
	 */
	{
		int i;
		char p1[64], p2[64], p3[64], body[32];

		assertMakeDir("G", 0755);
		assertMakeDir("G_extra", 0755);
		assertMakeDir("H", 0755);
		assertMakeDir("H_extra", 0755);
		for (i = 0; i < 70; i++) {
			snprintf(p1, sizeof(p1), "G/g%02d_1", i);
			snprintf(p2, sizeof(p2), "G/g%02d_2", i);
			snprintf(p3, sizeof(p3), "G_extra/g%02d_3", i);
			snprintf(body, sizeof(body), "G-%02d", i);
			assertMakeFile(p1, 0644, body);
			assertMakeHardlink(p2, p1);
			assertMakeHardlink(p3, p1);

			snprintf(p1, sizeof(p1), "H/h%02d_1", i);
			snprintf(p2, sizeof(p2), "H/h%02d_2", i);
			snprintf(p3, sizeof(p3), "H_extra/h%02d_3", i);
			snprintf(body, sizeof(body), "H-%02d", i);
			assertMakeFile(p1, 0644, body);
			assertMakeHardlink(p2, p1);
			assertMakeHardlink(p3, p1);
		}
		assertEqualInt(0,
		    systemf("%s -cf g.newc --format newc -C G .",
			testprog));
		assertEqualInt(0,
		    systemf("%s -cf h.newc --format newc -C H .",
			testprog));
		assertEqualInt(0,
		    systemf("%s -cf gh.newc --format newc @g.newc @h.newc",
			testprog));
		assertMakeDir("ext_gh", 0755);
		assertChdir("ext_gh");
		assertEqualInt(0, systemf("%s -xf ../gh.newc", testprog));
		for (i = 0; i < 70; i++) {
			snprintf(p1, sizeof(p1), "g%02d_1", i);
			snprintf(p2, sizeof(p2), "g%02d_2", i);
			snprintf(body, sizeof(body), "G-%02d", i);
			assertFileContents(body, 4, p1);
			assertFileContents(body, 4, p2);
			assertIsHardlink(p1, p2);

			snprintf(p1, sizeof(p1), "h%02d_1", i);
			snprintf(p2, sizeof(p2), "h%02d_2", i);
			snprintf(body, sizeof(body), "H-%02d", i);
			assertFileContents(body, 4, p1);
			assertFileContents(body, 4, p2);
			assertIsHardlink(p1, p2);

			snprintf(p1, sizeof(p1), "g%02d_1", i);
			snprintf(p2, sizeof(p2), "h%02d_1", i);
			assertIsNotHardlink(p1, p2);
		}
		assertChdir("..");
	}
}
