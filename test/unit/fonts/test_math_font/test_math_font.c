// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// test_math_font.c: the math font of the preview, share/fonts/tabvla_math.ttf. The font reader of export reads it, and
// each alphabet and symbol of the case has an outline
#include "graphics/font/font.h"
#include "utils/test/support/suite.h"

static FontContours s_contours;

static unsigned char s_bytes[FONT_BYTES];

static unsigned int s_ranges[FONT_RANGES][3];

static Font s_font;

// the outline of `glyph` at 32 pixels into the contours
static void outlined(unsigned int glyph)
{
    const float scale = 32.0f / s_font.units;
    const float matrix[6] = {scale, 0.0f, 0.0f, scale, 0.0f, 0.0f};
    s_contours.points = 0u;
    s_contours.contours = 0u;
    s_contours.matrices = 0u;
    EMBED_CALL(font_glyph_matrix.outline, FontGlyphMatrixCfg, .font = &s_font, .glyph = glyph, .matrix = matrix,
               .depth = 0u, .out = &s_contours);
}

void setUp(void)
{
    cli_unity_begun();
}

void tearDown(void)
{
}

// the math font of the preview, read by the same reader, has its letters, its alphabets and its symbols
void test_the_math_font_reads_with_each_alphabet_and_symbol_drawn(void)
{
    char tree[PATH_MAX_LEN];
    char path[PATH_MAX_LEN];
    char why[256];
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    TEST_ASSERT_TRUE(EMBED_CALL(tree_internal.tree_find, TreeCtx, .tree = tree));
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = tree, .err_msg = &err_msg,
               .relative = "share/fonts/tabvla_math.ttf", .joined = path);
    const unsigned long long size = platform_file_sized_read(path, s_bytes, EMBED_SIZEOF(s_bytes));
    TEST_ASSERT_NOT_EQUAL(PLATFORM_UNREAD, size);
    TEST_ASSERT_TRUE(EMBED_CALL(font_data.read, FontDataCfg, .font_out = &s_font, .data = s_bytes, .size = size,
                                .ranges = s_ranges));
    TEST_ASSERT_EQUAL_FLOAT(1000.0f, s_font.units);
    static const unsigned int characters[6] = {0x41u, 0x1D434u, 0x210Eu, 0x3B1u, 0x2207u, 0x222Bu};
    for (unsigned int at = 0u; at < 6u; at++)
    {
        const unsigned int glyph =
            EMBED_CALL(font_character.glyph, FontCfg, .font = &s_font, .character = characters[at]);
        TEST_ASSERT_GREATER_THAN_UINT(0u, glyph);
        outlined(glyph);
        TEST_ASSERT_GREATER_THAN_UINT(0u, s_contours.contours);
    }
}
