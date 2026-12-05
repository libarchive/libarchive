/*-
 * Copyright (c) 2026 phenomenon0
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR(S) ``AS IS'' AND ANY EXPRESS
 * OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR(S) BE LIABLE FOR ANY DIRECT,
 * INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
 * STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING
 * IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */
#include "test.h"

static uint32_t
rar5_test_crc32(const uint8_t *buf, size_t len)
{
	uint32_t crc = 0xffffffffU;
	size_t i;
	int j;

	for (i = 0; i < len; i++) {
		crc ^= buf[i];
		for (j = 0; j < 8; j++)
			crc = (crc >> 1) ^ (0xedb88320U & (0U - (crc & 1U)));
	}
	return (~crc);
}

static void
rar5_put_le32(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)(v & 0xffU);
	p[1] = (uint8_t)((v >> 8) & 0xffU);
	p[2] = (uint8_t)((v >> 16) & 0xffU);
	p[3] = (uint8_t)((v >> 24) & 0xffU);
}

/*
 * Build a minimal valid-CRC RAR5 archive containing a single file header
 * with the supplied extra_data payload and trailing payload bytes.
 */
static size_t
build_rar5_with_extra(uint8_t *out, size_t out_cap,
    const uint8_t *extra_data, size_t extra_len)
{
	static const uint8_t sig[8] = {
		0x52, 0x61, 0x72, 0x21, 0x1a, 0x07, 0x01, 0x00
	};
	static const uint8_t main_hdr[4] = {
		0x03, /* header_size = 3 */
		0x01, /* HEAD_MAIN */
		0x00, /* flags = 0 */
		0x00  /* archive_flags = 0 */
	};
	uint8_t body[128];
	size_t body_len = 0;
	size_t pos = 0;
	uint32_t crc;

	assert(extra_len < 64);
	assert(out_cap >= 256);

	/* Signature */
	memcpy(out + pos, sig, sizeof(sig));
	pos += sizeof(sig);

	/* Main header */
	crc = rar5_test_crc32(main_hdr, sizeof(main_hdr));
	rar5_put_le32(out + pos, crc);
	pos += 4;
	memcpy(out + pos, main_hdr, sizeof(main_hdr));
	pos += sizeof(main_hdr);

	/* File header body (all vints < 128 -> 1 byte each) */
	body[body_len++] = 0x02; /* HEAD_FILE */
	body[body_len++] = 0x03; /* HFL_EXTRA_DATA | HFL_DATA */
	body[body_len++] = (uint8_t)extra_len;
	body[body_len++] = 0x04; /* packed data_size = 4 */
	body[body_len++] = 0x00; /* file_flags = 0 */
	body[body_len++] = 0x00; /* unpacked_size = 0 */
	body[body_len++] = 0x00; /* attributes = 0 */
	body[body_len++] = 0x00; /* compression_info = 0 (STORE) */
	body[body_len++] = 0x01; /* host_os = Unix */
	body[body_len++] = 0x01; /* name_len = 1 */
	body[body_len++] = 'a';  /* name = "a" */
	memcpy(body + body_len, extra_data, extra_len);
	body_len += extra_len;

	/* File header CRC covers header_size vint + body */
	out[pos + 4] = (uint8_t)body_len;
	memcpy(out + pos + 5, body, body_len);
	crc = rar5_test_crc32(out + pos + 4, 1 + body_len);
	rar5_put_le32(out + pos, crc);
	pos += 5 + body_len;

	/* Trailing bytes so read_ahead does not hit premature EOF */
	memset(out + pos, 0x41, 16);
	pos += 16;

	return (pos);
}

static void
assert_rar5_extra_fatal(const uint8_t *extra_data, size_t extra_len,
    const char *expected_err_substr)
{
	uint8_t buf[256];
	size_t len;
	struct archive *a;
	struct archive_entry *ae;
	const char *err;

	len = build_rar5_with_extra(buf, sizeof(buf), extra_data, extra_len);
	a = archive_read_new();
	assert(a != NULL);
	assertEqualIntA(a, ARCHIVE_OK, archive_read_support_format_rar5(a));
	assertEqualIntA(a, ARCHIVE_OK, archive_read_open_memory(a, buf, len));
	assertEqualIntA(a, ARCHIVE_FATAL, archive_read_next_header(a, &ae));
	err = archive_error_string(a);
	assert(err != NULL);
	if (err != NULL && expected_err_substr != NULL)
		assert(strstr(err, expected_err_substr) != NULL);
	assertEqualInt(ARCHIVE_OK, archive_read_free(a));
}

/*
 * Verify bounds checks in process_head_file_extra(), parse_file_extra_owner(),
 * parse_file_extra_redir(), and parse_file_extra_version() reject extra
 * records that would over-read past extra_data_size or underflow unsigned
 * size accounting.
 */
DEFINE_TEST(test_read_format_rar5_extra_field_bounds)
{
	/*
	 * 1. EX_UOWNER (id=0x06): OWNER_USER_NAME with name_size equal to
	 * remaining extra_data_size (forgetting varint_len).
	 * extra_field_size=5, id=6 (EX_UOWNER), flags=1 (OWNER_USER_NAME),
	 * name_size=3 (with only 2 bytes left after the varint).
	 */
	static const uint8_t owner_user_offby1[] = {
		0x05, 0x06, 0x01, 0x03, 'a', 'b'
	};

	/*
	 * 2. EX_UOWNER (id=0x06): OWNER_GROUP_NAME with name_size equal to
	 * remaining extra_data_size (forgetting varint_len).
	 */
	static const uint8_t owner_group_offby1[] = {
		0x05, 0x06, 0x02, 0x03, 'g', 'r'
	};

	/*
	 * 3. EX_UOWNER (id=0x06): OWNER_USER_UID set, but 0 bytes remain for
	 * the UID varint inside extra_data_size.
	 */
	static const uint8_t owner_uid_truncated[] = {
		0x02, 0x06, 0x04
	};

	/*
	 * 4. process_head_file_extra(): extra_data_size=1 containing only
	 * extra_field_size=0, so reading extra_field_id exceeds extra_data_size
	 * and extra_field_size < var_size would underflow uint64_t.
	 */
	static const uint8_t field_size_zero[] = {
		0x00
	};

	/*
	 * 5. EX_VERSION (id=0x04): truncated before the version varint.
	 */
	static const uint8_t version_truncated[] = {
		0x02, 0x04, 0x00
	};

	/*
	 * 6. EX_REDIR (id=0x05): truncated before redir_flags varint.
	 */
	static const uint8_t redir_truncated[] = {
		0x02, 0x05, 0x01
	};

	assert_rar5_extra_fatal(owner_user_offby1, sizeof(owner_user_offby1),
	    "Owner name is too long");
	assert_rar5_extra_fatal(owner_group_offby1, sizeof(owner_group_offby1),
	    "Group name is too long");
	assert_rar5_extra_fatal(owner_uid_truncated, sizeof(owner_uid_truncated),
	    "owner");
	assert_rar5_extra_fatal(field_size_zero, sizeof(field_size_zero),
	    "extra-field");
	assert_rar5_extra_fatal(version_truncated, sizeof(version_truncated),
	    "file version");
	assert_rar5_extra_fatal(redir_truncated, sizeof(redir_truncated),
	    "link target");
}
