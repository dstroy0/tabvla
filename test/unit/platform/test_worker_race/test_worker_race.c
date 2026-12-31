// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// test_worker_race.c: two workers of the platform count into one word. The word is atomic, and the thread sanitizer has
// nothing to report.
//
// With TABVLA_WORKER_RACE=1 in the environment, the workers also count into a plain word, which is a race. The thread
// sanitizer must report it. A run with no report shows that the sanitizer does not follow the workers. The workflow
// sanitize.yml makes that run before each run of the other suites
#include "base/system_calls/command_line_base.h"
#include "embed_atomic.h"
#include "embed_types.h"
#include "platform/platform.h"
#include "test/support/cli/cli_unity.h"

#define RACE_WORKERS 2u
#define RACE_COUNTS 100000u

static embed_atomic_u32 s_counted = EMBED_ATOMIC_INIT(0u);
// volatile keeps each count of the plain word as an access of its own
static volatile unsigned int v_raced;
static int s_races;

void setUp(void)
{
    cli_unity_begun();
}

void tearDown(void)
{
}

static void worker_counted(void *context)
{
    (void)context;
    for (unsigned int at = 0u; at < RACE_COUNTS; at += 1u)
    {
        (void)EMBED_ATOMIC_ADD_32(&s_counted, 1u);
        if (s_races)
        {
            v_raced = v_raced + 1u;
        }
    }
}

void test_two_workers_count_into_one_word(void)
{
    char given[8];
    s_races = EMBED_CALL(query_name_value_internal.environment_read, QueryNameValueCtx, .name = "TABVLA_WORKER_RACE",
                         .value_out = given, .capacity = EMBED_SIZEOF(given));
    PlatformWorker workers[RACE_WORKERS] = {0};
    unsigned int started = 0u;
    for (unsigned int at = 0u; at < RACE_WORKERS; at += 1u)
    {
        started += platform_worker_started(&workers[at], worker_counted, EMBED_NULL) ? 1u : 0u;
    }
    for (unsigned int at = 0u; at < RACE_WORKERS; at += 1u)
    {
        platform_worker_joined(&workers[at]);
    }
    TEST_ASSERT_EQUAL_UINT(RACE_WORKERS, started);
    TEST_ASSERT_EQUAL_UINT(RACE_WORKERS * RACE_COUNTS, EMBED_ATOMIC_LOAD(&s_counted));
}
