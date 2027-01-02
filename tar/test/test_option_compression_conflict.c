/* SPDX-License-Identifier: BSD-2-Clause */

#include "test.h"

DEFINE_TEST(test_option_compression_conflict)
{
	char *p;

	assertMakeFile("f", 0644, "a");

	assert(0 != systemf("%s -cf a.tar --zstd --grzip f 2>t1.err",
	    testprog));
	p = slurpfile(NULL, "t1.err");
	if (assert(p != NULL)) {
		assert(strstr(p,
		    "Can't specify both --grzip and --zstd") != NULL);
		free(p);
	}

	assert(0 != systemf("%s -cf a.tar -z --zstd f 2>t2.err", testprog));
	p = slurpfile(NULL, "t2.err");
	if (assert(p != NULL)) {
		assert(strstr(p, "Can't specify both --zstd and -z") != NULL);
		free(p);
	}
}
