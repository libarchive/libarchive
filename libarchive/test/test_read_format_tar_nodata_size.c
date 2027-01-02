/* SPDX-License-Identifier: BSD-2-Clause */

#include "test.h"

/*
 * POSIX stores no data for hard links, symlinks, devices, directories
 * and FIFOs ('1' to '6'), whatever their size field says.  Every other
 * typeflag, including unknown ones, is followed by its data and reads as
 * a regular file.
 *
 * archive_read_data() must return exactly the body, and the next header
 * must follow it.  An entry without a body used to report its size field
 * as its end of file, so archive_read_data() returned that many zeros.
 */

#define	BLOCK	512
#define	HUGE_SIZE	((int64_t)1 << 32)

enum { V7, USTAR, GNUTAR };

static void
set_octal(char *field, int digits, int64_t v)
{
	int i;

	for (i = digits - 1; i >= 0; i--, v >>= 3)
		field[i] = (char)('0' + (v & 7));
	field[digits] = '\0';
}

static void
set_checksum(char *h)
{
	unsigned sum = 0;
	int i;

	memset(h + 148, ' ', 8);
	for (i = 0; i < BLOCK; i++)
		sum += (unsigned char)h[i];
	set_octal(h + 148, 6, sum);
}

/* Append a header block, and a data block unless data is NULL. */
static char *
add_entry(char *h, int format, char type, int64_t size, const char *data)
{
	memset(h, 0, 2 * BLOCK);
	strcpy(h, "entry");
	set_octal(h + 100, 7, 0644);
	set_octal(h + 124, 11, size);
	h[156] = type;
	if (type == '1' || type == '2')
		strcpy(h + 157, "target");
	if (format == GNUTAR)
		memcpy(h + 257, "ustar  ", 8);
	else if (format == USTAR)
		memcpy(h + 257, "ustar\0" "00", 8);
	set_checksum(h);
	if (data == NULL)
		return (h + BLOCK);
	memcpy(h + BLOCK, data, strlen(data));
	return (h + 2 * BLOCK);
}

/*
 * Append the entry "next" and the end-of-archive marker, then check that
 * the first entry has the file type (unless 0) and body given, and that
 * "next" follows it.
 */
static void
verify(char *buff, char *p, const char *what, int filetype, const char *data)
{
	struct archive_entry *ae;
	struct archive *a;
	char body[4 * BLOCK];
	size_t total = 0;
	la_ssize_t n;

	p = add_entry(p, USTAR, '0', 0, NULL);
	strcpy(p - BLOCK, "next");
	set_checksum(p - BLOCK);
	memset(p, 0, 2 * BLOCK);
	p += 2 * BLOCK;

	assert((a = archive_read_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_tar(a));
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_open_memory(a, buff, p - buff));
	failure("%s", what);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	if (filetype != 0) {
		failure("%s", what);
		assertEqualInt(filetype, archive_entry_filetype(ae));
	}
	failure("%s", what);
	assertEqualInt(strlen(data), archive_entry_size(ae));

	/* Stop once the buffer is full: no body here is that long. */
	while (total < sizeof(body) && (n = archive_read_data(a,
	    body + total, sizeof(body) - total)) > 0)
		total += (size_t)n;
	failure("%s", what);
	assertEqualInt(strlen(data), total);
	if (total == strlen(data))
		assertEqualMem(data, body, total);

	failure("%s", what);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_next_header(a, &ae));
	assertEqualString("next", archive_entry_pathname(ae));
	assertEqualIntA(a, ARCHIVE_EOF, archive_read_next_header(a, &ae));
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
}

DEFINE_TEST(test_read_format_tar_nodata_size)
{
	/* Regular, contiguous, and unknown types ('Z' is vendor-reserved). */
	static const char regular[] = { '\0', '0', '7', 'z', 'Z' };
	static const char nodata[] = "123456";
	char buff[8 * BLOCK], what[64], *p;
	int format;
	size_t i;

	for (format = V7; format <= GNUTAR; format++) {
		for (i = 0; i < sizeof(regular); i++) {
			snprintf(what, sizeof(what), "format %d, type 0x%02x",
			    format, regular[i]);
			p = add_entry(buff, format, regular[i], 5, "hello");
			verify(buff, p, what, AE_IFREG, "hello");
		}
		/*
		 * The size of a hard link is ignored here: the archive is
		 * old-style or GNU, or a ustar header follows the link.
		 */
		for (i = 0; nodata[i] != '\0'; i++) {
			snprintf(what, sizeof(what), "format %d, type %c",
			    format, nodata[i]);
			p = add_entry(buff, format, nodata[i], HUGE_SIZE, NULL);
			verify(buff, p, what, 0, "");
		}
	}

	/* A pax hard link may have a body. */
	p = add_entry(buff, USTAR, 'x', 11, "11 mtime=1\n");
	p = add_entry(p, USTAR, '1', 5, "hello");
	verify(buff, p, "pax hard link", AE_IFREG, "hello");

	/* A pax size does not give a body to an entry without one. */
	p = add_entry(buff, USTAR, 'x', 19, "19 size=4294967296\n");
	p = add_entry(p, USTAR, '6', 0, NULL);
	verify(buff, p, "pax size on a FIFO", AE_IFIFO, "");

	/* Nor does the real size of a GNU sparse file. */
	p = add_entry(buff, GNUTAR, '6', 0, NULL);
	set_octal(buff + 483, 11, HUGE_SIZE);
	set_checksum(buff);
	verify(buff, p, "GNU real size on a FIFO", AE_IFIFO, "");

	/* A GNU dumpdir is a directory with a body. */
	p = add_entry(buff, GNUTAR, 'D', 4, "Yabc");
	verify(buff, p, "GNU dumpdir", AE_IFDIR, "Yabc");
}
