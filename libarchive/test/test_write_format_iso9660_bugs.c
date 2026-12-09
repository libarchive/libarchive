/*-
 * Copyright (c) 2025 Tim Kientzle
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
#include "test_fuzz_consumer.h"

#include <stdlib.h>

struct iso9660_capture {
	unsigned char data[64 * 1024];
	size_t used;
};

static la_ssize_t
capture_iso9660(struct archive *a, void *client_data, const void *buffer,
    size_t length)
{
	struct iso9660_capture *capture = client_data;
	size_t copy = length;

	(void)a;
	if (copy > sizeof(capture->data) - capture->used)
		copy = sizeof(capture->data) - capture->used;
	if (copy > 0) {
		memcpy(capture->data + capture->used, buffer, copy);
		capture->used += copy;
	}
	return ((la_ssize_t)length);
}

/*
 * Replay a fuzzer binary through the ISO9660 writer, matching the protocol
 * in fuzzers/custom/fuzz_writer_iso9660.cc.
 */
static void
replay_iso9660_writer(const char *refname)
{
	FILE *f;
	uint8_t raw[32768];
	size_t rawsize;
	struct fuzz_consumer consumer;
	uint8_t opts1, opts2, num_entries;
	struct archive *a;
	struct archive_entry *entry;
	size_t used;
	void *out_buf;
	int i;

	extract_reference_file(refname);
	f = fopen(refname, "rb");
	if (!assert(f != NULL))
		return;
	rawsize = fread(raw, 1, sizeof(raw), f);
	fclose(f);
	if (!assert(rawsize >= 6))
		return;

	fuzz_consumer_init(&consumer, raw, rawsize);
	opts1 = fuzz_consume_byte(&consumer);
	opts2 = fuzz_consume_byte(&consumer);
	num_entries = (fuzz_consume_byte(&consumer) % 6) + 1;

	a = archive_write_new();
	if (!assert(a != NULL))
		return;

	archive_write_set_format_iso9660(a);

	if (opts1 & 0x01)
		archive_write_set_options(a, "iso9660:rockridge");
	if (opts1 & 0x02)
		archive_write_set_options(a, "iso9660:joliet");
	if (opts1 & 0x04)
		archive_write_set_options(a, "iso9660:iso-level=3");
	if (opts1 & 0x08)
		archive_write_set_options(a, "iso9660:iso-level=4");
	if (opts1 & 0x10)
		archive_write_set_options(a, "iso9660:allow-vernum");
	if (opts1 & 0x20)
		archive_write_set_options(a, "iso9660:allow-period");
	if (opts1 & 0x40)
		archive_write_set_options(a, "iso9660:allow-lowercase");
	if (opts1 & 0x80)
		archive_write_set_options(a, "iso9660:allow-multidot");

	if (opts2 & 0x02)
		archive_write_set_options(a,
		    "iso9660:publisher=FuzzPublisher");
	if (opts2 & 0x04)
		archive_write_set_options(a,
		    "iso9660:volume-id=FUZZISO");

	out_buf = malloc(4 * 1024 * 1024);
	if (!assert(out_buf != NULL)) {
		archive_write_free(a);
		return;
	}
	if (archive_write_open_memory(a, out_buf, 4 * 1024 * 1024, &used)
	    != ARCHIVE_OK) {
		archive_write_free(a);
		free(out_buf);
		return;
	}

	entry = archive_entry_new();
	if (!assert(entry != NULL)) {
		archive_write_free(a);
		free(out_buf);
		return;
	}

	for (i = 0; i < num_entries && fuzz_consumer_remaining(&consumer) > 2;
	    i++) {
		const char *name;
		uint8_t ftype;
		uint32_t file_size = 0;

		archive_entry_clear(entry);

		name = fuzz_consume_string(&consumer, 128);
		if (name[0] == '\0')
			name = "FILE.TXT";
		archive_entry_set_pathname(entry, name);

		ftype = fuzz_consume_byte(&consumer) % 4;
		switch (ftype) {
		case 0:
			archive_entry_set_filetype(entry, AE_IFREG);
			archive_entry_set_perm(entry, 0644);
			break;
		case 1:
			archive_entry_set_filetype(entry, AE_IFDIR);
			archive_entry_set_perm(entry, 0755);
			break;
		case 2:
			archive_entry_set_filetype(entry, AE_IFLNK);
			archive_entry_set_perm(entry, 0777);
			archive_entry_set_symlink(entry,
			    fuzz_consume_string(&consumer, 64));
			break;
		case 3:
			archive_entry_set_filetype(entry, AE_IFREG);
			archive_entry_set_perm(entry, 0755);
			break;
		}

		archive_entry_set_uid(entry, 1000);
		archive_entry_set_gid(entry, 1000);
		archive_entry_set_mtime(entry,
		    1700000000 + fuzz_consume_u16(&consumer), 0);
		archive_entry_set_uname(entry, "user");
		archive_entry_set_gname(entry, "group");

		if (ftype == 0 || ftype == 3) {
			file_size = fuzz_consume_u16(&consumer) % 2048;
			archive_entry_set_size(entry, file_size);
		}

		if (archive_write_header(a, entry) != ARCHIVE_OK)
			continue;

		if (file_size > 0 &&
		    fuzz_consumer_remaining(&consumer) > 0) {
			size_t to_write = file_size;
			uint8_t data[2048];
			if (to_write > fuzz_consumer_remaining(&consumer))
				to_write =
				    fuzz_consumer_remaining(&consumer);
			fuzz_consume_bytes(&consumer, data, to_write);
			archive_write_data(a, data, to_write);
		}
	}

	archive_entry_free(entry);
	/* Close triggers path table construction; must not crash. */
	archive_write_close(a);
	archive_write_free(a);
	free(out_buf);
}

DEFINE_TEST(test_write_format_iso9660_null_deref)
{
	replay_iso9660_writer("test_write_format_iso9660_null_deref.bin");
}

DEFINE_TEST(test_write_format_iso9660_underflow)
{
	replay_iso9660_writer("test_write_format_iso9660_underflow.bin");
}

DEFINE_TEST(test_write_format_iso9660_joliet_overflow)
{
	replay_iso9660_writer("test_write_format_iso9660_joliet_overflow.bin");
}

DEFINE_TEST(test_write_format_iso9660_duplicate_identifier_truncation)
{
	const char *names[2];
	struct archive *a;
	struct archive_entry *entry;
	char name1[66], name2[66];
	unsigned char *buff;
	size_t buffsize = 190 * 2048;
	size_t i, used = 0;

	/* These names collide after default Joliet identifier truncation. */
	memset(name1, 'A', sizeof(name1));
	memset(name2, 'A', sizeof(name2));
	name1[0] = name2[0] = '.';
	name1[64] = 'X';
	name2[64] = 'Y';
	name1[65] = name2[65] = '\0';
	names[0] = name1;
	names[1] = name2;

	buff = malloc(buffsize);
	assert(buff != NULL);
	if (buff == NULL)
		return;

	assert((a = archive_write_new()) != NULL);
	if (a == NULL) {
		free(buff);
		return;
	}
	assertEqualIntA(a, ARCHIVE_OK, archive_write_set_format_iso9660(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_write_add_filter_none(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_write_set_bytes_per_block(a, 1));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_write_set_bytes_in_last_block(a, 1));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_write_open_memory(a, buff, buffsize, &used));
	for (i = 0; i < 2; i++) {
		entry = archive_entry_new();
		if (!assert(entry != NULL))
			break;
		archive_entry_copy_pathname(entry, names[i]);
		archive_entry_set_mode(entry, AE_IFREG | 0644);
		archive_entry_set_size(entry, 0);
		assertEqualIntA(a, ARCHIVE_OK,
		    archive_write_header(a, entry));
		archive_entry_free(entry);
	}
	failure("ISO9660 writer should resolve duplicate Joliet identifiers "
	    "after truncation");
	assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));
	free(buff);
}

DEFINE_TEST(test_write_format_iso9660_boot_image_size_overflow)
{
	static const unsigned char expected_volume_size[] = {
	    0x21, 0x00, 0x10, 0x00, 0x00, 0x10, 0x00, 0x21
	};
	struct iso9660_capture capture = {{0}, 0};
	struct archive_entry *entry;
	struct archive *a;
	const size_t pvd = 16 * 2048;

	assert((a = archive_write_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_write_set_format_iso9660(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_write_add_filter_none(a));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_write_set_option(a, NULL, "boot", "boot.img"));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_write_set_option(a, NULL, "boot-type", "no-emulation"));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_write_set_option(a, NULL, "pad", NULL));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_write_open(a, &capture, NULL, capture_iso9660, NULL));

	assert((entry = archive_entry_new()) != NULL);
	archive_entry_copy_pathname(entry, "boot.img");
	archive_entry_set_mode(entry, AE_IFREG | 0644);
	archive_entry_set_size(entry, INT32_MAX);
	assertEqualIntA(a, ARCHIVE_OK, archive_write_header(a, entry));
	archive_entry_free(entry);

	/* The missing file body fails after the volume descriptors are written. */
	assertEqualIntA(a, ARCHIVE_FATAL, archive_write_close(a));
	assert(capture.used >= pvd + 0x58);
	assertEqualMem(capture.data + pvd, "\001CD001\001", 7);
	assertEqualMem(capture.data + pvd + 0x50, expected_volume_size,
	    sizeof(expected_volume_size));
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));
}

DEFINE_TEST(test_write_format_iso9660_symlink)
{
	const size_t buffsize = 512 * 1024;
	unsigned char *buff;
	size_t used = 0;
	char name[1024];
	struct archive *a;
	struct archive_entry *ae;

	assert((buff = malloc(buffsize)) != NULL);
	for (size_t i = 0; i + 1 < sizeof(name); i++) {
		/* Write the archive */
		assert((a = archive_write_new()) != NULL);
		assertEqualIntA(a, ARCHIVE_OK, archive_write_set_format_iso9660(a));
		assertEqualIntA(a, ARCHIVE_OK, archive_write_add_filter_none(a));
		assertEqualIntA(a, ARCHIVE_OK,
			archive_write_open_memory(a, buff, buffsize, &used));
		assert((ae = archive_entry_new()) != NULL);
		name[i] = 'A';
		name[i + 1] = '\0';
		archive_entry_copy_pathname(ae, name);
		archive_entry_set_filetype(ae, AE_IFLNK);
		archive_entry_set_symlink(ae, "B");
		archive_entry_set_size(ae, 0);
		assertEqualIntA(a, ARCHIVE_OK, archive_write_header(a, ae));
		archive_entry_free(ae);
		assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
		assertEqualInt(ARCHIVE_OK, archive_write_free(a));

		/* Read the archive back */
		assert((a = archive_read_new()) != NULL);
		assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_all(a));
		assertEqualIntA(a, ARCHIVE_OK, archive_read_support_filter_all(a));
		assertEqualIntA(a, ARCHIVE_OK,
			archive_read_open_memory(a, buff, used));

		/* First entry: the root directory '.' */
		assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
		assertEqualStringA(a, ".", archive_entry_pathname(ae));
		assertEqualIntA(a, AE_IFDIR, archive_entry_filetype(ae));

		/* Second entry: the symbolic link */
		assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
		assertEqualStringA(a, name, archive_entry_pathname(ae));
		assertEqualIntA(a, AE_IFLNK, archive_entry_filetype(ae));
		assertEqualStringA(a, "B", archive_entry_symlink(ae));
		assertEqualIntA(a, 0, archive_entry_size(ae));

		/* End of archive */
		assertEqualIntA(a, ARCHIVE_EOF, archive_read_next_header(a, &ae));
		assertEqualIntA(a, ARCHIVE_OK, archive_read_close(a));
		assertEqualInt(ARCHIVE_OK, archive_read_free(a));
	}
	free(buff);
}

/*
 * A long symlink target is split across several Rock Ridge "SL"
 * entries.  The writer used to require only 11 free bytes before
 * starting a continuation "SL" but 12 bytes to emit a component, so
 * when exactly 11 bytes remained it dereferenced a NULL component
 * pointer.  Getting exactly 11 bytes requires a preceding entry to
 * use part of the shared continuation area, so sweep the length of
 * the first symlink target.
 */
static void
add_long_symlink(struct archive *a, const char *name, char *target,
    size_t len, char c)
{
	struct archive_entry *ae;

	memset(target, c, len);
	target[len] = '\0';
	assert((ae = archive_entry_new()) != NULL);
	archive_entry_copy_pathname(ae, name);
	archive_entry_set_filetype(ae, AE_IFLNK);
	archive_entry_set_perm(ae, 0755);
	archive_entry_copy_symlink(ae, target);
	assertEqualIntA(a, ARCHIVE_OK, archive_write_header(a, ae));
	archive_entry_free(ae);
}

DEFINE_TEST(test_write_format_iso9660_symlink_continue)
{
	const size_t buffsize = 512 * 1024;
	const size_t len2 = 2000;
	unsigned char *buff;
	char *target1, *target2;
	size_t len1, used = 0;
	struct archive *a;
	struct archive_entry *ae;
	int i;

	assert((buff = malloc(buffsize)) != NULL);
	assert((target1 = malloc(1001)) != NULL);
	assert((target2 = malloc(len2 + 1)) != NULL);
	for (len1 = 1; len1 <= 1000; len1++) {
		/* Write the archive */
		assert((a = archive_write_new()) != NULL);
		assertEqualIntA(a, ARCHIVE_OK, archive_write_set_format_iso9660(a));
		assertEqualIntA(a, ARCHIVE_OK, archive_write_add_filter_none(a));
		/* Disable Joliet (NULL value) so the layout matches the sweep. */
		assertEqualIntA(a, ARCHIVE_OK,
		    archive_write_set_option(a, "iso9660", "joliet", NULL));
		assertEqualIntA(a, ARCHIVE_OK,
		    archive_write_open_memory(a, buff, buffsize, &used));
		add_long_symlink(a, "a", target1, len1, 'x');
		add_long_symlink(a, "b", target2, len2, 'y');
		assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
		assertEqualInt(ARCHIVE_OK, archive_write_free(a));

		/* Read the archive back */
		assert((a = archive_read_new()) != NULL);
		assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_iso9660(a));
		assertEqualIntA(a, ARCHIVE_OK,
		    archive_read_open_memory(a, buff, used));
		assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
		assertEqualString(".", archive_entry_pathname(ae));
		/* The reader returns the symlinks in on-disk order. */
		for (i = 0; i < 2; i++) {
			const char *pathname;

			assertEqualIntA(a, ARCHIVE_OK,
			    archive_read_next_header(a, &ae));
			assertEqualInt(AE_IFLNK, archive_entry_filetype(ae));
			pathname = archive_entry_pathname(ae);
			if (strcmp(pathname, "a") == 0)
				assertEqualString(target1,
				    archive_entry_symlink(ae));
			else {
				assertEqualString("b", pathname);
				assertEqualString(target2,
				    archive_entry_symlink(ae));
			}
		}
		assertEqualIntA(a, ARCHIVE_EOF, archive_read_next_header(a, &ae));
		assertEqualInt(ARCHIVE_OK, archive_read_free(a));
	}
	free(target2);
	free(target1);
	free(buff);
}

/*
 * Return the length of the longest file identifier, without a ";1"
 * version, in the root directory of the primary volume, or -1 if the
 * directory cannot be read.
 */
static int
longest_root_identifier(const unsigned char *buff, size_t used)
{
	const unsigned char *root, *p;
	size_t loc, size, off;
	int len, longest = 0;

	/* The root Directory Record is at byte 156 of the Primary Volume
	 * Descriptor in sector 16. */
	if (used < 17 * 2048)
		return (-1);
	root = buff + 16 * 2048 + 156;
	loc = root[2] | (root[3] << 8) | (root[4] << 16) |
	    ((size_t)root[5] << 24);
	size = root[10] | (root[11] << 8) | (root[12] << 16) |
	    ((size_t)root[13] << 24);
	if (loc * 2048 + size > used)
		return (-1);
	off = 0;
	while (off < size) {
		p = buff + loc * 2048 + off;
		if (p[0] == 0) {
			/* The rest of this sector is not used. */
			off = (off / 2048 + 1) * 2048;
			continue;
		}
		if (p[0] < 34 || off + p[0] > size)
			return (-1);
		len = p[32];
		if (len > 2 && p[33 + len - 2] == ';')
			len -= 2;
		if (len > longest)
			longest = len;
		off += p[0];
	}
	return (longest);
}

/*
 * Write three files at the given ISO level, check the length of the
 * file identifiers in the root directory, and read the files back.
 */
static void
write_and_check_identifiers(const char *level, const char *names[3],
    int ffmax)
{
	const size_t buffsize = 1024 * 1024;
	unsigned char *buff;
	size_t used = 0;
	struct archive *a;
	struct archive_entry *ae;
	int i, j, found[3];

	assert((buff = malloc(buffsize)) != NULL);
	if (buff == NULL)
		return;

	/* Write the archive. */
	assert((a = archive_write_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_write_set_format_iso9660(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_write_add_filter_none(a));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_write_set_option(a, "iso9660", "iso-level", level));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_write_open_memory(a, buff, buffsize, &used));
	for (i = 0; i < 3; i++) {
		assert((ae = archive_entry_new()) != NULL);
		archive_entry_copy_pathname(ae, names[i]);
		archive_entry_set_mode(ae, AE_IFREG | 0644);
		archive_entry_set_size(ae, 0);
		assertEqualIntA(a, ARCHIVE_OK, archive_write_header(a, ae));
		archive_entry_free(ae);
	}
	assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));

	/* No file identifier may be longer than ffmax. */
	j = longest_root_identifier(buff, used);
	failure("iso-level=%s: the longest identifier has %d characters, "
	    "the limit is %d", level, j, ffmax);
	assert(j > 0 && j <= ffmax);

	/* Read the archive back; every file must be present. */
	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_iso9660(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_open_memory(a, buff, used));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualString(".", archive_entry_pathname(ae));
	memset(found, 0, sizeof(found));
	for (i = 0; i < 3; i++) {
		failure("iso-level=%s: only %d of 3 files were read back",
		    level, i);
		if (!assertEqualIntA(a, ARCHIVE_OK,
		    archive_read_next_header(a, &ae)))
			break;
		for (j = 0; j < 3; j++) {
			if (strcmp(names[j], archive_entry_pathname(ae)) == 0)
				found[j]++;
		}
	}
	for (j = 0; j < 3; j++) {
		failure("iso-level=%s: file %d of 3", level, j + 1);
		assertEqualInt(1, found[j]);
	}
	if (i == 3)
		assertEqualIntA(a, ARCHIVE_EOF,
		    archive_read_next_header(a, &ae));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
	free(buff);
}

/*
 * When two file identifiers collide, the writer adds a number to one of
 * them.  The renamed identifier must not be longer than the limit.
 */
DEFINE_TEST(test_write_format_iso9660_duplicate_identifier_length)
{
	char ext[2][244], noext[2][42];
	const char *names[3];
	int i;

	/*
	 * At ISO level 4 with Rock Ridge, a file identifier may hold up
	 * to 193 bytes so that a SUSP "CE" entry still fits into the
	 * 254-byte Directory Record.  "a." and 240 'b' collide after
	 * truncation to 193 bytes, and the name in front of the dot is
	 * too short for the number.  The renamed identifier had 195
	 * bytes, the Directory Record grew to 256 bytes and its length
	 * byte was written as 0, which hid this record and all later
	 * records in the same sector.
	 */
	for (i = 0; i < 2; i++) {
		ext[i][0] = 'a';
		ext[i][1] = '.';
		memset(ext[i] + 2, 'b', 240);
		ext[i][242] = (char)('0' + i);
		ext[i][243] = '\0';
	}
	names[0] = ext[0];
	names[1] = ext[1];
	names[2] = "zzz";
	write_and_check_identifiers("4", names, 193);

	/*
	 * At ISO levels 2 and 3, a file identifier may hold up to 31
	 * characters.  40 'b' without an extension collide after
	 * truncation to 30 characters.  The renamed identifier had 31
	 * characters before the '.' was added, 32 after.
	 */
	for (i = 0; i < 2; i++) {
		memset(noext[i], 'b', 40);
		noext[i][40] = (char)('0' + i);
		noext[i][41] = '\0';
	}
	names[0] = noext[0];
	names[1] = noext[1];
	write_and_check_identifiers("2", names, 31);
	write_and_check_identifiers("3", names, 31);
}

/*
 * Write the entries without Rock Ridge and Joliet at the given ISO
 * level (a name that ends in '/' is a directory), read them back, and
 * check that no two entries are read back with the same name.
 */
static void
write_and_check_unique_names(const char *level, const char * const names[],
    int n)
{
	const size_t buffsize = 1024 * 1024;
	unsigned char *buff;
	size_t used = 0;
	struct archive *a;
	struct archive_entry *ae;
	char *read_names[3];
	int i, j;

	assert((buff = malloc(buffsize)) != NULL);
	if (buff == NULL)
		return;

	/* Write the archive. */
	assert((a = archive_write_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_write_set_format_iso9660(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_write_add_filter_none(a));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_write_set_option(a, "iso9660", "iso-level", level));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_write_set_option(a, "iso9660", "rockridge", NULL));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_write_set_option(a, "iso9660", "joliet", NULL));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_write_open_memory(a, buff, buffsize, &used));
	for (i = 0; i < n; i++) {
		assert((ae = archive_entry_new()) != NULL);
		archive_entry_copy_pathname(ae, names[i]);
		if (names[i][strlen(names[i]) - 1] == '/')
			archive_entry_set_mode(ae, AE_IFDIR | 0755);
		else
			archive_entry_set_mode(ae, AE_IFREG | 0644);
		archive_entry_set_size(ae, 0);
		assertEqualIntA(a, ARCHIVE_OK, archive_write_header(a, ae));
		archive_entry_free(ae);
	}
	assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));

	/* Read the archive back. */
	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_iso9660(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_open_memory(a, buff, used));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualString(".", archive_entry_pathname(ae));
	for (i = 0; i < n; i++) {
		if (!assertEqualIntA(a, ARCHIVE_OK,
		    archive_read_next_header(a, &ae)))
			break;
		read_names[i] = strdup(archive_entry_pathname(ae));
		for (j = 0; j < i; j++) {
			failure("iso-level=%s: two entries were read back "
			    "as \"%s\"", level, read_names[i]);
			assert(strcmp(read_names[i], read_names[j]) != 0);
		}
	}
	if (i == n)
		assertEqualIntA(a, ARCHIVE_EOF,
		    archive_read_next_header(a, &ae));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
	while (i > 0)
		free(read_names[--i]);
	free(buff);
}

/*
 * A name without an extension and the same name with a final '.' must
 * be read back under different names.  A '.' is added to a file name
 * without an extension (ISO levels 1-3) and removed from a file name
 * whose extension is only '.' (level 4), and the reader removes a final
 * ";1" and '.' from ISO 9660 identifiers.
 */
DEFINE_TEST(test_write_format_iso9660_duplicate_identifier_period)
{
	static const char *levels[] = { "1", "2", "3", "4" };
	static const char *pairs[4][2] = {
		{ "abc", "abc." },	/* Two files. */
		{ "abc/", "abc." },	/* A directory and a file. */
		{ "abc", "abc./" },	/* A file and a directory. */
		{ "abc/", "abc./" },	/* Two directories. */
	};
	char pair[2][32], third[32];
	const char *names[3];
	int i, j;

	for (i = 0; i < 4; i++) {
		for (j = 0; j < 4; j++)
			write_and_check_unique_names(levels[i], pairs[j], 2);
	}

	/*
	 * At ISO levels 2 and 3, 'b' x 30 followed by '0' or '1' collide.
	 * The number for the second one is written at offset 27, so that
	 * the '.' that is added later still fits.  'B' x 27, "000" and
	 * '.' is the identifier of the third file, so the writer must
	 * use another number.
	 */
	for (i = 0; i < 2; i++) {
		memset(pair[i], 'b', 30);
		pair[i][30] = (char)('0' + i);
		pair[i][31] = '\0';
	}
	memset(third, 'b', 27);
	strcpy(third + 27, "000.");
	names[0] = pair[0];
	names[1] = pair[1];
	names[2] = third;
	write_and_check_unique_names("2", names, 3);
	write_and_check_unique_names("3", names, 3);
}
