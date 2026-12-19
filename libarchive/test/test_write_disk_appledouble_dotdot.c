/*-
 * Copyright (c) 2026 Tim Kientzle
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

#ifdef HAVE_SYS_XATTR_H
#include <sys/xattr.h>
#endif
#ifdef HAVE_COPYFILE_H
#include <copyfile.h>
#endif

/*
 * On macOS, archive_write_disk treats a regular file named "._NAME" as
 * AppleDouble metadata for "NAME": after writing it, it applies the
 * extended attributes and ACLs it contains to "NAME" and deletes it.
 * NAME was found by just stripping the "._" prefix, so an entry named
 * "._.." applied archive-supplied metadata to the parent of the
 * extraction directory, and "._." to the extraction directory itself;
 * "dir/._" became "dir/", applying it to the containing directory.
 * Such entries, in any directory (e.g. "foo/._.", "../._.." or
 * "bar/._"), must be rejected with ARCHIVE_FAILED.
 *
 * The AppleDouble data is generated at run time with
 * copyfile(COPYFILE_PACK) from a scratch file carrying one extended
 * attribute, so no reference file is needed.  The "._g" entry is a
 * positive control: it proves the generated data really is applied to
 * a target, so the negative checks are not vacuous.
 */

#if defined(__APPLE__) && defined(UF_COMPRESSED) && defined(HAVE_SYS_XATTR_H)\
	&& defined(HAVE_ZLIB_H) && defined(HAVE_COPYFILE_H)

#define XATTR_NAME	"org.libarchive.test.appledouble_dotdot"
#define XATTR_VALUE	"from-archive"

static int
has_test_xattr(const char *path)
{
	return (getxattr(path, XATTR_NAME, NULL, 0, 0, XATTR_NOFOLLOW) >= 0);
}

static void
write_entry(struct archive *a, const char *name, const void *data,
    size_t size, int expected)
{
	struct archive_entry *ae;
	int r;

	assert((ae = archive_entry_new()) != NULL);
	archive_entry_copy_pathname(ae, name);
	archive_entry_set_filetype(ae, AE_IFREG);
	archive_entry_set_perm(ae, 0644);
	archive_entry_set_size(ae, size);
	r = archive_write_header(a, ae);
	assertEqualIntA(a, expected, r);
	/* Write the body whenever the header was accepted, so that an
	 * unfixed library really does apply the metadata. */
	if (r == ARCHIVE_OK)
		assertEqualInt((ssize_t)size,
		    archive_write_data(a, data, size));
	archive_entry_free(ae);
	assertEqualIntA(a, ARCHIVE_OK, archive_write_finish_entry(a));
}
#endif

DEFINE_TEST(test_write_disk_appledouble_dotdot)
{
#if !defined(__APPLE__) || !defined(UF_COMPRESSED) || !defined(HAVE_SYS_XATTR_H)\
	|| !defined(HAVE_ZLIB_H) || !defined(HAVE_COPYFILE_H)
	skipping("macOS-specific AppleDouble test");
#else
	struct archive *a;
	char *blob;
	size_t blob_size;

	/* Build an AppleDouble file carrying one extended attribute. */
	assertMakeFile("src", 0644, "data");
	assertEqualInt(0, setxattr("src", XATTR_NAME, XATTR_VALUE,
	    strlen(XATTR_VALUE), 0, 0));
	assertEqualInt(0, copyfile("src", "packed", NULL,
	    COPYFILE_PACK | COPYFILE_XATTR));
	blob = slurpfile(&blob_size, "packed");
	assert(blob != NULL && blob_size > 0);

	/*
	 * Extract into "a/b".  Every target the rejected entries below
	 * could reach ("a/b", "a", and the test's own work dir) is then
	 * still inside the test's work area, even on an unfixed library.
	 */
	assertMakeDir("a", 0755);
	assertMakeDir("a/b", 0755);
	assertChdir("a/b");
	assert((a = archive_write_disk_new()) != NULL);
	/* AppleDouble metadata used to be applied even without XATTR. */
	assertEqualIntA(a, ARCHIVE_OK, archive_write_disk_set_options(a, 0));

	/* Positive control: "._g" is applied to "g" and then removed. */
	write_entry(a, "g", "data", 4, ARCHIVE_OK);
	write_entry(a, "._g", blob, blob_size, ARCHIVE_OK);

	/* These have no data fork of their own: reject them. */
	write_entry(a, "._..", blob, blob_size, ARCHIVE_FAILED);
	write_entry(a, "._.", blob, blob_size, ARCHIVE_FAILED);
	write_entry(a, "sub/._..", blob, blob_size, ARCHIVE_FAILED);
	write_entry(a, "foo/._.", blob, blob_size, ARCHIVE_FAILED);
	write_entry(a, "../._..", blob, blob_size, ARCHIVE_FAILED);
	write_entry(a, "._", blob, blob_size, ARCHIVE_FAILED);
	write_entry(a, "bar/._", blob, blob_size, ARCHIVE_FAILED);

	assertEqualIntA(a, ARCHIVE_OK, archive_write_free(a));
	assertChdir("../..");

	assert(has_test_xattr("a/b/g"));
	assertFileNotExists("a/b/._g");
	assert(!has_test_xattr("."));
	assert(!has_test_xattr("a"));
	assert(!has_test_xattr("a/b"));
	assert(!has_test_xattr("a/b/sub"));
	assert(!has_test_xattr("a/b/foo"));
	assert(!has_test_xattr("a/b/bar"));
	free(blob);
#endif
}
