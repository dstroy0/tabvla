// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// test_mysql.c: the cases of one source, named below.
// Each function of the source gets a case that shows what it does. The source:
// ui/cli/src/databases/mysql.c
//
// The live cases run on the server that tabvla's tests sign in to, MySQL or MariaDB. TABVLA_<name>_ADDRESS gives its
// address, else it is 127.0.0.1:3306. TABVLA_<name>_PASSWORD gives the password of root. With no such server, the
// suite ignores these cases
#include "text/digest.h"
#include "ui/cli/src/databases/mysql.h"
#include "ui/cli/src/databases/mysql_internal.h"
#include "utils/test/src/ui/cli/unit/support/cli_unity.h"

void setUp(void)
{
    cli_unity_begun();
}

void tearDown(void)
{
}

void test_mysql_native_passwords_answer_is_mysqls(void)
{
    static const unsigned char s_scramble[20] = "abcdefghijklmnopqrst";
    unsigned char once[20];
    unsigned char twice[20];
    unsigned char joined[40];
    unsigned char check[20];
    unsigned char answer[32];
    EMBED_CALL(digest_bytes_size.sha1_bytes, DigestBytesSizeCfg, .bytes = "secret", .size = 6ULL, .digest = once);
    EMBED_CALL(digest_bytes_size.sha1_bytes, DigestBytesSizeCfg, .bytes = once, .size = 20ULL, .digest = twice);
    memor.cpy(&(MemoriaCfg){.dst = joined, .src = s_scramble, .bytes = 20u});
    memor.cpy(&(MemoriaCfg){.dst = joined + 20, .src = twice, .bytes = 20u});
    EMBED_CALL(digest_bytes_size.sha1_bytes, DigestBytesSizeCfg, .bytes = joined, .size = 40ULL, .digest = check);
    TEST_ASSERT_EQUAL_UINT(20u, EMBED_CALL(cli_mysql_size_password_internal.answer, CliMysqlSizePasswordCtx,
                                           .password = "secret", .scramble = s_scramble, .size = 20ULL, .caching = 0,
                                           .answer = answer));
    for (unsigned int at = 0u; at < 20u; at += 1u)
    {
        TEST_ASSERT_EQUAL_UINT8(once[at], answer[at] ^ check[at]);
    }
}

void test_an_empty_password_answers_nothing(void)
{
    static const unsigned char s_scramble[20] = "abcdefghijklmnopqrst";
    unsigned char answer[32];
    TEST_ASSERT_EQUAL_UINT(0u,
                           EMBED_CALL(cli_mysql_size_password_internal.answer, CliMysqlSizePasswordCtx, .password = "",
                                      .scramble = s_scramble, .size = 20ULL, .caching = 0, .answer = answer));
}

void test_caching_sha2_passwords_answer_is_32_bytes(void)
{
    static const unsigned char s_scramble[20] = "abcdefghijklmnopqrst";
    unsigned char answer[32];
    TEST_ASSERT_EQUAL_UINT(32u, EMBED_CALL(cli_mysql_size_password_internal.answer, CliMysqlSizePasswordCtx,
                                           .password = "secret", .scramble = s_scramble, .size = 20ULL, .caching = 1,
                                           .answer = answer));
}
