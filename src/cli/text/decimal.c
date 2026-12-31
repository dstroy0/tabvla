// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// decimal.c: a number with a point as a whole count of its last place. The write divides the count, and the read
// multiplies it by ten for each digit. Thus each step is exact, and only a digit after the last place rounds.
#include "ascii_persona_bitorum/ascii_persona_bitorum.h"
#include "decimal.h"

// the greatest count, which a number past it gives
#define DECIMAL_MOST (~0ULL)
// The greatest power of ten that an exponent asks for here. A number with a digit other than 0 passes each count, or is
// under each place, long before it
#define DECIMAL_POWER_MOST 1000000ULL

void cli_decimal_put(const CliDecimalOutCfg *args)
{
    unsigned long long scale = 1ULL;
    for (unsigned int place = 0u; place < args->places; place += 1u)
    {
        scale *= 10ULL;
    }
    unsigned long long after = args->value % scale;
    unsigned int digits = args->places;
    while ((digits > 1u) && ((after % 10ULL) == 0ULL))
    {
        after /= 10ULL;
        digits -= 1u;
    }
    mmgr_line_decimal(args->out, args->value / scale, 1u);
    mmgr_line_ch(args->out, '.');
    mmgr_line_decimal(args->out, after, digits);
}

// `count` times ten, with `digit` after it: the greatest count where it passes that
static unsigned long long decimal_longer(unsigned long long count, unsigned int digit)
{
    return (count > ((DECIMAL_MOST - digit) / 10ULL)) ? DECIMAL_MOST : ((count * 10ULL) + digit);
}

// whether the byte at `at` of the text is a digit
static int decimal_digit(const CliDecimalTextCfg *args, unsigned long long at)
{
    // Explicit cast reads the byte as its code
    return (at < args->length) && ascii.in(&(AsciiCfg){.type = MMGR_ASCII_NUM, .byte = (embed_u8)args->text[at]});
}

// The end of the digits from `from`
static unsigned long long decimal_digits_end(const CliDecimalTextCfg *args, unsigned long long from)
{
    unsigned long long at = from;
    while (decimal_digit(args, at))
    {
        at += 1ULL;
    }
    return at;
}

// The exponent from `from` to the end of the text, into `power`, below 0 where its sign is a minus. The answer is 1, or 0
// where the bytes there are no exponent. No byte there is the exponent 0
static int decimal_power_read(const CliDecimalTextCfg *args, unsigned long long from, long long *power)
{
    *power = 0LL;
    if (from == args->length)
    {
        return 1;
    }
    if ((args->text[from] != 'e') && (args->text[from] != 'E'))
    {
        return 0;
    }
    unsigned long long at = from + 1ULL;
    const int below = (at < args->length) && (args->text[at] == '-');
    at += (below || ((at < args->length) && (args->text[at] == '+'))) ? 1ULL : 0ULL;
    const unsigned long long digits = at;
    unsigned long long read = 0ULL;
    for (; decimal_digit(args, at); at += 1ULL)
    {
        // Explicit cast takes the value of the digit, 0 to 9
        read = decimal_longer(read, (unsigned int)(args->text[at] - '0'));
    }
    // Explicit cast takes a power of DECIMAL_POWER_MOST at most, far inside a long long
    const long long kept = (long long)((read < DECIMAL_POWER_MOST) ? read : DECIMAL_POWER_MOST);
    *power = below ? -kept : kept;
    return (at > digits) && (at == args->length);
}

int cli_decimal_read(const CliDecimalTextCfg *args)
{
    *args->value = 0ULL;
    const int below = (args->length > 0ULL) && (args->text[0] == '-');
    const unsigned long long whole = below ? 1ULL : 0ULL;
    const unsigned long long point = decimal_digits_end(args, whole);
    const int pointed = (point < args->length) && (args->text[point] == '.');
    const unsigned long long end = pointed ? decimal_digits_end(args, point + 1ULL) : point;
    long long power = 0LL;
    if ((point == whole) || (pointed && (end == (point + 1ULL))) || !decimal_power_read(args, end, &power))
    {
        return 0;
    }
    // The digits that the count still takes. Explicit casts take the length of a text, which a long long holds
    long long left = (long long)(point - whole) + power + (long long)args->places;
    unsigned long long count = 0ULL;
    for (unsigned long long at = whole; (at < end) && (left >= 0LL); at += 1ULL)
    {
        if (at == point)
        {
            continue;
        }
        // Explicit cast takes the value of the digit, 0 to 9
        const unsigned int digit = (unsigned int)(args->text[at] - '0');
        if (left > 0LL)
        {
            count = decimal_longer(count, digit);
        }
        else
        {
            // the first digit after the last place: a half goes up
            count += ((digit >= 5u) && (count != DECIMAL_MOST)) ? 1ULL : 0ULL;
        }
        left -= 1LL;
    }
    // the places that no digit wrote are 0
    for (; (left > 0LL) && (count != 0ULL) && (count != DECIMAL_MOST); left -= 1LL)
    {
        count = decimal_longer(count, 0u);
    }
    *args->value = below ? 0ULL : count;
    return 1;
}
