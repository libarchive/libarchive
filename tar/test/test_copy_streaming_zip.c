/*-
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include "test.h"

DEFINE_TEST(test_copy_streaming_zip)
{
	int r;

	assertMakeFile("file", 0644, "payload");

	/* The gzip filter prevents seeking to the ZIP central directory. */
	r = systemf("%s -czf in.zip.gz --format zip file", testprog);
	if (r != 0 && !canGzip()) {
		skipping("gzip not supported");
		return;
	}
	assertEqualInt(0, r);
	r = systemf("%s -cf out.zip --format zip @in.zip.gz 2>zip.err",
	    testprog);
	assertEqualInt(0, r);
	assertEmptyFile("zip.err");
	r = systemf("%s -xOf out.zip file >out", testprog);
	assertEqualInt(0, r);
	assertFileContents("payload", 7, "out");

	/* Pax needs the size before writing the header. */
	r = systemf("%s -cf out.tar --format pax @in.zip.gz 2>pax.err",
	    testprog);
	assert(r != 0);
	assertNonEmptyFile("pax.err");
	r = systemf("%s -tf out.tar >list", testprog);
	assertEqualInt(0, r);
	assertEmptyFile("list");
}

DEFINE_TEST(test_copy_hardlink_unknown_size)
{
	assertMakeFile("file", 0644, "payload");
	assertMakeHardlink("link", "file");

	/* The ISO9660 reader leaves the size of hard links unset. */
	assertEqualInt(0, systemf("%s -cf in.iso --format iso9660 file link",
	    testprog));
	assertEqualInt(0, systemf("%s -cf out.tar --format pax @in.iso 2>err",
	    testprog));
	assertEmptyFile("err");

	assertMakeDir("out", 0755);
	assertEqualInt(0, systemf("%s -xf out.tar -C out", testprog));
	assertFileContents("payload", 7, "out/file");
	assertIsHardlink("out/file", "out/link");
}
