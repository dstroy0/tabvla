// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// test_keychain.c: the cases of one source, named below. The source:
// deps/base/includes/platform/windows/windows_keychain.c, or deps/base/includes/platform/posix/posix_keychain.c
//
// The source compiles here a second time, as a program whose name is the second name of tabvla. Its calls put a secret
// under that name into the keychain of the system. The cases then read the secret with the calls of tabvla
#include "base/system_calls/command_line_base.h"
#include "platform/platform_services.h"
#include "base/system_calls/system_calls.h"
#include "program/program_names.h"
#include "utils/test/src/ui/cli/unit/support/cli_unity.h"

static const char s_also[] = PROGRAM_NAME_ALSO;

#undef PROGRAM_NAME
#undef PROGRAM_NAME_ALSO
#define PROGRAM_NAME s_also
#define command_line_keychain_store second_keychain_store
#define command_line_keychain_read second_keychain_read
#define command_line_keychain_forget second_keychain_forget
int second_keychain_store(const ErrMsgServiceCtx *args);
int second_keychain_read(const ServiceCtx *args);
int second_keychain_forget(const ErrMsgServiceCtx *args);
#if defined(_WIN32)
#include "deps/base/includes/platform/windows/windows_keychain.c"
#else
#include "deps/base/includes/platform/posix/posix_keychain.c"
#endif
#undef command_line_keychain_store
#undef command_line_keychain_read
#undef command_line_keychain_forget

#define TEST_SERVICE "names test"
#define TEST_ACCOUNT "case"

static char s_why[ERR_MSG_MAX_LEN];
static char s_secret[NAME_MAX_LEN];

static ErrMsgServiceCtx named(const char *secret, VerbaLinea *err_msg)
{
    return (ErrMsgServiceCtx){.service = TEST_SERVICE, .account = TEST_ACCOUNT, .secret = secret, .err_msg = err_msg};
}

static int secret_read(void)
{
    s_secret[0] = '\0';
    return EMBED_CALL(service_internal.keychain_read, ServiceCtx, .service = TEST_SERVICE, .account = TEST_ACCOUNT,
                      .out = s_secret, .capacity = EMBED_SIZEOF(s_secret));
}

void setUp(void)
{
    cli_unity_begun();
}

void tearDown(void)
{
    VerbaLinea err_msg = {s_why, EMBED_SIZEOF(s_why), 0ULL};
    const ErrMsgServiceCtx one = named(EMBED_NULL, &err_msg);
    (void)err_msg_service_internal.keychain_forget(&one);
}

void test_a_secret_under_the_second_name_reads_until_the_first_has_one(void)
{
    VerbaLinea err_msg = {s_why, EMBED_SIZEOF(s_why), 0ULL};
    const ErrMsgServiceCtx second = named("under the second", &err_msg);
    if (!second_keychain_store(&second))
    {
        TEST_IGNORE_MESSAGE("no keychain on this machine");
    }
    TEST_ASSERT_TRUE(secret_read());
    TEST_ASSERT_EQUAL_STRING("under the second", s_secret);
    const ErrMsgServiceCtx first = named("under the first", &err_msg);
    TEST_ASSERT_TRUE(err_msg_service_internal.keychain_store(&first));
    TEST_ASSERT_TRUE(secret_read());
    TEST_ASSERT_EQUAL_STRING("under the first", s_secret);
    // a secret that the program forgets does not come back under the second name
    TEST_ASSERT_TRUE(err_msg_service_internal.keychain_forget(&first));
    TEST_ASSERT_FALSE(secret_read());
}
