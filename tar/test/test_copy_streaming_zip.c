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
