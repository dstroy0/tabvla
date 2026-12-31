// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// test_decimal.c: the cases of one source, named below.
// Each function of the source gets a case that shows what it does. The source:
// src/cli/text/decimal.c
#include "embed_types.h"
#include "text/text.h"
#include "src/cli/text/decimal.h"
#include "test/support/cli/cli_unity.h"

void setUp(void)
{
    cli_unity_begun();
}

void tearDown(void)
{
}

static const char *put(unsigned long long value, unsigned int places)
{
    static char s_text[64];
    VerbaLinea out = {s_text, EMBED_SIZEOF(s_text), 0ULL};
    EMBED_CALL(cli_decimal_out.put, CliDecimalOutCfg, .out = &out, .value = value, .places = places);
    TEST_ASSERT_NOT_EQUAL_UINT64(0ULL, mmgr_line_finish(&out));
    return s_text;
}

// the count that `text` gives at `places` places, where the text is a number
static unsigned long long counted(const char *text, unsigned int places)
{
    unsigned long long value = 7ULL;
    TEST_ASSERT_TRUE_MESSAGE(EMBED_CALL(cli_decimal_text.read, CliDecimalTextCfg, .text = text,
                                        .length = CLI_UNITY_LENGTH(text), .places = places, .value = &value),
                             text);
    return value;
}

static void refused(const char *text)
{
    unsigned long long value = 7ULL;
    TEST_ASSERT_FALSE_MESSAGE(EMBED_CALL(cli_decimal_text.read, CliDecimalTextCfg, .text = text,
                                         .length = CLI_UNITY_LENGTH(text), .places = 3u, .value = &value),
                              text);
    TEST_ASSERT_EQUAL_UINT64(0ULL, value);
}

void test_a_count_writes_its_point_and_no_zero_at_its_end(void)
{
    TEST_ASSERT_EQUAL_STRING("0.0", put(0ULL, 3u));
    TEST_ASSERT_EQUAL_STRING("1.25", put(1250ULL, 3u));
    TEST_ASSERT_EQUAL_STRING("12.0", put(12000ULL, 3u));
    TEST_ASSERT_EQUAL_STRING("0.007", put(7ULL, 3u));
    TEST_ASSERT_EQUAL_STRING("0.05", put(50ULL, 3u));
    TEST_ASSERT_EQUAL_STRING("4.2", put(42ULL, 1u));
    TEST_ASSERT_EQUAL_STRING("1.8446744073709551615", put(~0ULL, CLI_DECIMAL_PLACES));
}

void test_a_number_reads_as_its_count_and_a_half_goes_up(void)
{
    TEST_ASSERT_EQUAL_UINT64(1250ULL, counted("1.25", 3u));
    TEST_ASSERT_EQUAL_UINT64(13ULL, counted("1.25", 1u));
    TEST_ASSERT_EQUAL_UINT64(0ULL, counted("0.04", 1u));
    TEST_ASSERT_EQUAL_UINT64(1ULL, counted("0.05", 1u));
    TEST_ASSERT_EQUAL_UINT64(12ULL, counted("12", 0u));
    TEST_ASSERT_EQUAL_UINT64(1ULL, counted("0.5", 0u));
    TEST_ASSERT_EQUAL_UINT64(12000ULL, counted("12", 3u));
    TEST_ASSERT_EQUAL_UINT64(0ULL, counted("-2", 3u));
}

void test_an_exponent_moves_the_point(void)
{
    TEST_ASSERT_EQUAL_UINT64(1500000ULL, counted("1.5e3", 3u));
    TEST_ASSERT_EQUAL_UINT64(1500000ULL, counted("1.5E+3", 3u));
    TEST_ASSERT_EQUAL_UINT64(2ULL, counted("1.5e-3", 3u));
    TEST_ASSERT_EQUAL_UINT64(0ULL, counted("1e-07", 3u));
    TEST_ASSERT_EQUAL_UINT64(0ULL, counted("0e99999999999999999999999", 3u));
    TEST_ASSERT_EQUAL_UINT64(0ULL, counted("9e-99999999999999999999999", 3u));
}

void test_a_number_past_the_count_gives_the_greatest_count(void)
{
    TEST_ASSERT_EQUAL_UINT64(~0ULL, counted("18446744073709551615", 0u));
    TEST_ASSERT_EQUAL_UINT64(~0ULL, counted("18446744073709551616", 0u));
    TEST_ASSERT_EQUAL_UINT64(~0ULL, counted("18446744073709551615.9", 0u));
    TEST_ASSERT_EQUAL_UINT64(~0ULL, counted("12345678901234567890123456789012", 1u));
    TEST_ASSERT_EQUAL_UINT64(~0ULL, counted("1e99999999999999999999999", 3u));
}

void test_a_text_that_is_no_number_is_refused(void)
{
    refused("");
    refused("-");
    refused("x");
    refused(".5");
    refused("1.");
    refused("1.5s");
    refused("1e");
    refused("1e+");
    refused("1e5x");
    refused("1 ");
}
