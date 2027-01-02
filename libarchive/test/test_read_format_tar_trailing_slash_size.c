/* SPDX-License-Identifier: BSD-2-Clause */

#include "test.h"

/*
 * A regular file entry whose name ends in '/' is read as a directory.
 * If its header declares a non-zero size, the data blocks that follow
 * must still be skipped.  Otherwise the reader takes the first data
 * block for the next header, and reads a different list of entries
 * from the same archive than readers that honor the size field.
 *
 * Each archive here holds a directory "dir/" in a regular file header
 * with a 1024-byte body, followed by a regular file "file".  The body
 * either holds a complete tar entry for another "file" (which must not
 * be read) or zeros (which must not be taken as end-of-archive).
 *
 * The archives are built in memory here rather than stored as
 * reference files.
 */

#define	MAGIC_V7	0	/* No magic: pre-POSIX tar. */
#define	MAGIC_USTAR	1	/* POSIX ustar. */
#define	MAGIC_GNU	2	/* Old GNU tar. */

#define	DIR_BODY_SIZE	1024

static const char outer_data[] = "outer file\n";
static const char inner_data[] = "smuggled file\n";

/* Fill in one 512-byte tar header block. */
static void
make_header(char *h, const char *name, char typeflag, size_t size,
    int magic)
{
	unsigned int sum;
	int i;

	memset(h, 0, 512);
	strcpy(h + 0, name);			/* name */
	strcpy(h + 100, "0000755");		/* mode */
	strcpy(h + 108, "0000000");		/* uid */
	strcpy(h + 116, "0000000");		/* gid */
	snprintf(h + 124, 12, "%011o", (unsigned int)size); /* size */
	strcpy(h + 136, "00000000000");		/* mtime */
	h[156] = typeflag;			/* typeflag */
	if (magic == MAGIC_USTAR) {
		memcpy(h + 257, "ustar", 6);	/* magic */
		memcpy(h + 263, "00", 2);	/* version */
	} else if (magic == MAGIC_GNU) {
		memcpy(h + 257, "ustar  ", 8);	/* magic and version */
	}

	/* Checksum is computed with the checksum field set to spaces. */
	memset(h + 148, ' ', 8);
	for (sum = 0, i = 0; i < 512; i++)
		sum += (unsigned char)h[i];
	snprintf(h + 148, 8, "%06o", sum);	/* "NNNNNN\0 " */
}

/* Append a header and its data blocks; return the new end. */
static char *
add_entry(char *p, const char *name, char typeflag, const char *data,
    size_t size, int magic)
{
	make_header(p, name, typeflag, size, magic);
	p += 512;
	if (data != NULL)
		memcpy(p, data, size);
	return (p + ((size + 511) & ~(size_t)511));
}

/*
 * Build the archive described above.  The header of "dir/" uses
 * `typeflag` and `magic`; if `pax` is set, its name and size come from
 * a pax extended header instead.  If `smuggle` is set, the body of
 * "dir/" holds an entry for "file"; otherwise it is all zeros.
 * Returns the archive size.
 */
static size_t
make_archive(char *buff, size_t buff_size, char typeflag, int magic,
    int pax, int smuggle)
{
	char body[DIR_BODY_SIZE];
	char *p = buff;
	const char *pax_body = "13 path=dir/\n" "13 size=1024\n";

	memset(buff, 0, buff_size);
	memset(body, 0, sizeof(body));
	if (smuggle)
		add_entry(body, "file", '0', inner_data, strlen(inner_data),
		    MAGIC_USTAR);

	if (pax) {
		p = add_entry(p, "PaxHeader/dir", 'x', pax_body,
		    strlen(pax_body), magic);
		/* The ustar header carries a different name and size. */
		make_header(p, "dir", typeflag, 0, magic);
		p += 512;
		memcpy(p, body, sizeof(body));
		p += sizeof(body);
	} else
		p = add_entry(p, "dir/", typeflag, body, sizeof(body), magic);
	p = add_entry(p, "file", '0', outer_data, strlen(outer_data),
	    MAGIC_USTAR);
	p += 1024;	/* Two zero blocks mark end-of-archive. */
	assert((size_t)(p - buff) <= buff_size);
	return (p - buff);
}

/* Read the archive and verify it holds "dir/" and then the outer "file". */
static void
verify_archive(const char *buff, size_t size)
{
	struct archive *a;
	struct archive_entry *ae;
	char data[64];

	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_all(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_filter_all(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_open_memory(a, buff, size));

	/* "dir/" is a directory with no data. */
	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualString("dir/", archive_entry_pathname(ae));
	assertEqualInt(AE_IFDIR, archive_entry_filetype(ae));
	assertEqualInt(0, archive_entry_size(ae));
	assertEqualInt(0, archive_read_data(a, data, sizeof(data)));

	/* The next entry is the one after the body of "dir/". */
	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualString("file", archive_entry_pathname(ae));
	assertEqualInt(AE_IFREG, archive_entry_filetype(ae));
	assertEqualInt(strlen(outer_data), archive_entry_size(ae));
	memset(data, 0, sizeof(data));
	assertEqualInt(strlen(outer_data),
	    archive_read_data(a, data, sizeof(data)));
	assertEqualString(outer_data, data);

	assertEqualIntA(a, ARCHIVE_EOF, archive_read_next_header(a, &ae));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_close(a));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
}

/* The same check, skipping the data of each entry without reading it. */
static void
verify_archive_skip(const char *buff, size_t size)
{
	struct archive *a;
	struct archive_entry *ae;

	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_all(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_filter_all(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_open_memory(a, buff, size));

	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualString("dir/", archive_entry_pathname(ae));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualString("file", archive_entry_pathname(ae));
	assertEqualInt(strlen(outer_data), archive_entry_size(ae));
	assertEqualIntA(a, ARCHIVE_EOF, archive_read_next_header(a, &ae));

	assertEqualIntA(a, ARCHIVE_OK, archive_read_close(a));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
}

static void
verify(char typeflag, int magic, int pax)
{
	char buff[512 * 10];
	size_t size;

	size = make_archive(buff, sizeof(buff), typeflag, magic, pax, 1);
	verify_archive(buff, size);
	verify_archive_skip(buff, size);

	size = make_archive(buff, sizeof(buff), typeflag, magic, pax, 0);
	verify_archive(buff, size);
	verify_archive_skip(buff, size);
}

/* A "dir/" whose body is cut short is a truncated archive. */
static void
verify_truncated(void)
{
	char buff[512 * 10];
	struct archive *a;
	struct archive_entry *ae;
	char *p;

	memset(buff, 0, sizeof(buff));
	make_header(buff, "dir/", '0', DIR_BODY_SIZE, MAGIC_USTAR);
	p = buff + 512 + 512;	/* Only half of the body is present. */

	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_all(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_open_memory(a, buff,
	    p - buff));
	assertEqualIntA(a, ARCHIVE_FATAL, archive_read_next_header(a, &ae));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_close(a));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
}

DEFINE_TEST(test_read_format_tar_trailing_slash_size)
{
	/* ustar, with a regular file typeflag of '0' or '\0'. */
	verify('0', MAGIC_USTAR, 0);
	verify('\0', MAGIC_USTAR, 0);

	/* Old GNU tar. */
	verify('0', MAGIC_GNU, 0);

	/* Pre-POSIX tar, which had no directory typeflag. */
	verify('\0', MAGIC_V7, 0);

	/* pax, with the name and size taken from an extended header. */
	verify('0', MAGIC_USTAR, 1);

	verify_truncated();
}
