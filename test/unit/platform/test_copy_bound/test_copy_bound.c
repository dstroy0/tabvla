// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// test_copy_bound.c: a copy of MMgr fills an object to its last byte and stops there. The address sanitizer has nothing
// to report.
//
// With TABVLA_COPY_BOUND=1 in the environment, the copy goes past the end of the object. The address sanitizer must
// report it. A run with no report shows that the sanitizer does not see the copies of MMgr. The workflow sanitize.yml
// makes that run before each run of the other suites
#include "base/system_calls/command_line_base.h"
#include "embed_types.h"
#include "memoria_operor/memoria_operor.h"
#include "platform/platform.h"
#include "test/support/cli/cli_unity.h"

#define BOUND_BYTES 40u
#define BOUND_PAST 8u

static unsigned char s_from[BOUND_BYTES + BOUND_PAST];
static unsigned char s_to[BOUND_BYTES];

void setUp(void)
{
    cli_unity_begun();
}

void tearDown(void)
{
}

void test_a_copy_fills_an_object_to_its_last_byte(void)
{
    char given[8];
    const int past = EMBED_CALL(query_name_value_internal.environment_read, QueryNameValueCtx,
                                .name = "TABVLA_COPY_BOUND", .value_out = given, .capacity = EMBED_SIZEOF(given));
    memor.set(&(MemoriaCfg){.dst = s_from, .val = 7, .bytes = EMBED_SIZEOF(s_from)});
    // volatile keeps the count from the compiler, which finds a copy past the end where it knows the count
    const volatile embed_word v_bytes = past ? (BOUND_BYTES + BOUND_PAST) : BOUND_BYTES;
    memor.cpy(&(MemoriaCfg){.dst = s_to, .src = s_from, .bytes = v_bytes});
    TEST_ASSERT_EQUAL_UINT8(7u, s_to[0]);
    TEST_ASSERT_EQUAL_UINT8(7u, s_to[BOUND_BYTES - 1u]);
}
