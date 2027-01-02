/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 Libarchive Contributors
 * All rights reserved.
 */
#include "test.h"

#if !defined(_WIN32) || defined(__CYGWIN__)
#ifdef HAVE_GETEUID
#define getuid() geteuid()
#endif
#endif

static void
extract_entry(int flags, const char *path, __LA_MODE_T mode, time_t mtime,
    la_int64_t uid, const char *data, const char *hardlink,
    const char *symlink_target)
{
	struct archive *a;
	struct archive_entry *ae;
	size_t len;

	assert((a = archive_write_disk_new()) != NULL);
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_write_disk_set_options(a, flags));

	assert((ae = archive_entry_new()) != NULL);
	archive_entry_copy_pathname(ae, path);
	archive_entry_set_mode(ae, mode);
	archive_entry_set_mtime(ae, mtime, 0);
	if (uid >= 0)
		archive_entry_set_uid(ae, uid);
	if (hardlink != NULL)
		archive_entry_copy_hardlink(ae, hardlink);
	if (symlink_target != NULL)
		archive_entry_copy_symlink(ae, symlink_target);
	if (data != NULL) {
		len = strlen(data);
		archive_entry_set_size(ae, (la_int64_t)len);
	} else {
		len = 0;
	}

	assertEqualIntA(a, ARCHIVE_OK, archive_write_header(a, ae));
	if (data != NULL && archive_entry_size(ae) > 0)
		assertEqualIntA(a, (la_ssize_t)len,
		    archive_write_data(a, data, len));
	assertEqualIntA(a, ARCHIVE_OK, archive_write_finish_entry(a));
	archive_entry_free(ae);

	assertEqualInt(ARCHIVE_OK, archive_write_close(a));
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));
}

static void
assert_reg_intact(const char *path, int mode, const char *contents, long mtime)
{
	assertIsReg(path, mode);
	assertFileContents(contents, (int)strlen(contents), path);
	assertFileMtime(path, mtime, 0);
}

DEFINE_TEST(test_write_disk_no_overwrite)
{
	la_int64_t try_uid = -1;
	int no_overwrite_all;
	int newer_all;
#if !defined(_WIN32) || defined(__CYGWIN__)
	struct stat st;
	uid_t orig_uid;

	assertUmask(022);
	orig_uid = getuid();
	try_uid = (la_int64_t)(orig_uid + 1);
#endif

	no_overwrite_all = ARCHIVE_EXTRACT_NO_OVERWRITE |
	    ARCHIVE_EXTRACT_PERM | ARCHIVE_EXTRACT_TIME |
	    ARCHIVE_EXTRACT_OWNER | ARCHIVE_EXTRACT_ACL;
	newer_all = ARCHIVE_EXTRACT_NO_OVERWRITE_NEWER |
	    ARCHIVE_EXTRACT_PERM | ARCHIVE_EXTRACT_TIME |
	    ARCHIVE_EXTRACT_OWNER | ARCHIVE_EXTRACT_ACL;

	/*
	 * 1. ARCHIVE_EXTRACT_NO_OVERWRITE without PERM (default mode + time):
	 *    existing regular file contents, mode, and mtime must stay intact.
	 */
	assertMakeFile("file_default", 0600, "orig");
	assertUtimes("file_default", 1700000000, 0, 1700000000, 0);
	extract_entry(ARCHIVE_EXTRACT_NO_OVERWRITE | ARCHIVE_EXTRACT_TIME,
	    "file_default", AE_IFREG | 0755, 1600000000, -1, "new",
	    NULL, NULL);
	assert_reg_intact("file_default", 0600, "orig", 1700000000);

#if !defined(_WIN32) || defined(__CYGWIN__)
	assertMakeFile("file_0000", 0600, "zero");
	assertUtimes("file_0000", 1700000000, 0, 1700000000, 0);
	assertChmod("file_0000", 0000);
	extract_entry(ARCHIVE_EXTRACT_NO_OVERWRITE | ARCHIVE_EXTRACT_TIME,
	    "file_0000", AE_IFREG | 0644, 1600000000, -1, "new",
	    NULL, NULL);
	assertFileMode("file_0000", 0000);
	assertFileMtime("file_0000", 1700000000, 0);
	assertChmod("file_0000", 0600);
	assertFileContents("zero", 4, "file_0000");
#endif

	/*
	 * 2. ARCHIVE_EXTRACT_NO_OVERWRITE with PERM, TIME, OWNER, ACL:
	 *    existing regular file metadata and ownership must stay intact.
	 */
	assertMakeFile("file_perm", 0600, "keep");
	assertUtimes("file_perm", 1700000000, 0, 1700000000, 0);
	extract_entry(no_overwrite_all, "file_perm", AE_IFREG | 0755,
	    1600000000, try_uid, "over", NULL, NULL);
	assert_reg_intact("file_perm", 0600, "keep", 1700000000);
#if !defined(_WIN32) || defined(__CYGWIN__)
	assertEqualInt(0, lstat("file_perm", &st));
	assertEqualInt((intmax_t)orig_uid, (intmax_t)st.st_uid);
#endif

	/*
	 * 3. ARCHIVE_EXTRACT_NO_OVERWRITE with existing directory:
	 *    neither a dir entry nor a reg entry may alter the existing dir.
	 */
	assertMakeDir("dir_existing", 0700);
	assertUtimes("dir_existing", 1700000000, 0, 1700000000, 0);
	extract_entry(no_overwrite_all, "dir_existing", AE_IFDIR | 0755,
	    1600000000, try_uid, NULL, NULL, NULL);
	assertIsDir("dir_existing", -1);
#if !defined(_WIN32) || defined(__CYGWIN__)
	assertFileMode("dir_existing", 0700);
#endif
	assertFileMtime("dir_existing", 1700000000, 0);

	extract_entry(no_overwrite_all, "dir_existing", AE_IFREG | 0644,
	    1600000000, try_uid, "data", NULL, NULL);
	assertIsDir("dir_existing", -1);
#if !defined(_WIN32) || defined(__CYGWIN__)
	assertFileMode("dir_existing", 0700);
#endif
	assertFileMtime("dir_existing", 1700000000, 0);

	/*
	 * 4. ARCHIVE_EXTRACT_NO_OVERWRITE with existing regular file vs
	 *    archive dir and archive hardlink.
	 */
	assertMakeFile("file_vs_dir", 0600, "keepdir");
	assertUtimes("file_vs_dir", 1700000000, 0, 1700000000, 0);
	extract_entry(no_overwrite_all, "file_vs_dir", AE_IFDIR | 0755,
	    1600000000, try_uid, NULL, NULL, NULL);
	assert_reg_intact("file_vs_dir", 0600, "keepdir", 1700000000);

	assertMakeFile("hl_target", 0644, "target");
	assertMakeFile("file_vs_hl", 0600, "keephl");
	assertUtimes("file_vs_hl", 1700000000, 0, 1700000000, 0);
	extract_entry(no_overwrite_all, "file_vs_hl", AE_IFREG | 0755,
	    1600000000, try_uid, NULL, "hl_target", NULL);
	assertIsNotHardlink("file_vs_hl", "hl_target");
	assert_reg_intact("file_vs_hl", 0600, "keephl", 1700000000);

#if !defined(_WIN32) || defined(__CYGWIN__)
	if (canSymlink()) {
		assertMakeFile("sym_target", 0600, "target");
		assertUtimes("sym_target", 1700000000, 0, 1700000000, 0);
		assertMakeSymlink("existing_sym", "sym_target", 0);
		extract_entry(no_overwrite_all, "existing_sym",
		    AE_IFREG | 0755, 1600000000, try_uid, "over", NULL, NULL);
		assertIsSymlink("existing_sym", "sym_target", 0);
		assert_reg_intact("sym_target", 0600, "target", 1700000000);

		assertMakeFile("file_vs_sym", 0600, "keepsym");
		assertUtimes("file_vs_sym", 1700000000, 0, 1700000000, 0);
		extract_entry(no_overwrite_all, "file_vs_sym",
		    AE_IFLNK | 0777, 1600000000, try_uid, NULL, NULL,
		    "sym_target");
		assert_reg_intact("file_vs_sym", 0600, "keepsym", 1700000000);

		assertMakeSymlink("newer_sym", "sym_target", 0);
		extract_entry(newer_all, "newer_sym", AE_IFREG | 0755,
		    1000000, try_uid, "over", NULL, NULL);
		assertIsSymlink("newer_sym", "sym_target", 0);
		assert_reg_intact("sym_target", 0600, "target", 1700000000);
	}
#endif

	/*
	 * 5. ARCHIVE_EXTRACT_NO_OVERWRITE_NEWER:
	 *    newer or same-age files must not have contents or metadata
	 *    modified; older files must still be overwritten.
	 */
	assertMakeFile("newer_file", 0600, "newer");
	assertUtimes("newer_file", 1700000000, 0, 1700000000, 0);
	extract_entry(newer_all, "newer_file", AE_IFREG | 0755, 1600000000,
	    try_uid, "older", NULL, NULL);
	assert_reg_intact("newer_file", 0600, "newer", 1700000000);
#if !defined(_WIN32) || defined(__CYGWIN__)
	assertEqualInt(0, lstat("newer_file", &st));
	assertEqualInt((intmax_t)orig_uid, (intmax_t)st.st_uid);
#endif

	assertMakeFile("same_file", 0600, "same");
	assertUtimes("same_file", 1700000000, 0, 1700000000, 0);
	extract_entry(newer_all, "same_file", AE_IFREG | 0755, 1700000000,
	    try_uid, "other", NULL, NULL);
	assert_reg_intact("same_file", 0600, "same", 1700000000);

	assertMakeFile("older_file", 0600, "old");
	assertUtimes("older_file", 1600000000, 0, 1600000000, 0);
	extract_entry(ARCHIVE_EXTRACT_NO_OVERWRITE_NEWER |
	    ARCHIVE_EXTRACT_PERM | ARCHIVE_EXTRACT_TIME,
	    "older_file", AE_IFREG | 0755, 1700000000, -1, "new", NULL, NULL);
	assert_reg_intact("older_file", 0755, "new", 1700000000);

	assertMakeFile("newer_vs_dir", 0600, "newerdir");
	assertUtimes("newer_vs_dir", 1700000000, 0, 1700000000, 0);
	extract_entry(newer_all, "newer_vs_dir", AE_IFDIR | 0755, 1600000000,
	    try_uid, NULL, NULL, NULL);
	assert_reg_intact("newer_vs_dir", 0600, "newerdir", 1700000000);
}

/*
 * ACLs on directories are deferred before we find out that the
 * directory already exists.
 */
DEFINE_TEST(test_write_disk_no_overwrite_dir_acl)
{
#if defined(_WIN32) && !defined(__CYGWIN__)
	skipping("Not yet verified on Windows");
#else
	struct archive *a;
	struct archive_entry *ae;

	assertMakeDir("dir", 0700);
	assert((a = archive_write_disk_new()) != NULL);
	archive_write_disk_set_options(a, ARCHIVE_EXTRACT_NO_OVERWRITE
	    | ARCHIVE_EXTRACT_PERM | ARCHIVE_EXTRACT_ACL);
	assert((ae = archive_entry_new()) != NULL);
	archive_entry_copy_pathname(ae, "dir");
	archive_entry_set_mode(ae, AE_IFDIR | 0777);
	assertEqualInt(ARCHIVE_OK, archive_entry_acl_add_entry(ae,
	    ARCHIVE_ENTRY_ACL_TYPE_ALLOW, ARCHIVE_ENTRY_ACL_READ_DATA,
	    ARCHIVE_ENTRY_ACL_USER, 1, NULL));
	assertEqualIntA(a, ARCHIVE_OK, archive_write_header(a, ae));
	assertEqualIntA(a, ARCHIVE_OK, archive_write_finish_entry(a));
	archive_entry_free(ae);
	assertEqualIntA(a, ARCHIVE_OK, archive_write_close(a));
	assertEqualInt(ARCHIVE_OK, archive_write_free(a));
	assertFileMode("dir", 0700);

	/* This only notices on platforms with NFSv4-style ACLs. */
	assert((a = archive_read_disk_new()) != NULL);
	assert((ae = archive_entry_new()) != NULL);
	archive_entry_copy_pathname(ae, "dir");
	assertEqualIntA(a, ARCHIVE_OK,
	    archive_read_disk_entry_from_file(a, ae, -1, NULL));
	assertEqualInt(0, archive_entry_acl_count(ae,
	    ARCHIVE_ENTRY_ACL_TYPE_ALLOW));
	archive_entry_free(ae);
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
#endif
}
