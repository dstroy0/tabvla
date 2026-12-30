// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// symbols_stored.c: the packed leaves of a branch. A leaf takes a byte for its class and its length in units of 7 bits,
// the low ones first. A byte that is in no leaf takes one byte, and those are the ends of the lines. The leaves of C
// source take 2 bytes each, against the 32 of a CliLeaf.
//
// A class is what a leaf is, but not where. That is its roles, how tightly it binds, the base of its digits, what it
// does and the type that it declares. A source has under a hundred. The table of them grows and never changes an entry.
// Thus a class means the same in each branch
#include "symbols_stored.h"
#include "../editor/highlight_internal.h"
#include "../plugins/plugins_generation.h"
#include "base/pool/pool.h"
#include "embed_atomic.h"
#include "symbols_tree.h"

// a line end, a byte of the text that no leaf has, and the class of the first entry of the table
#define CLI_LEAF_NEWLINE 0u
#define CLI_LEAF_GAP 1u
#define CLI_LEAF_CLASS 2u
#define CLI_LEAF_CLASSES 254u

// the bytes that a leaf takes at max: its class, and a length of 64 bits in units of 7
#define CLI_LEAF_BYTES 11u

// The classes found, `s_classes` of them. Only a job of the tree adds one, and it writes the entry before the count
static CliLeaf s_class[CLI_LEAF_CLASSES];
static embed_atomic_u32 s_classes;

// the texts of the types found, `s_types` of them. A job of the tree writes a text before the count, as for a class
static char s_type[CLI_LEAF_TYPES][CLI_LEAF_TYPE_BYTES];
static embed_atomic_u32 s_types;

// one type that a job of the tree adds, and its number, CLI_LEAF_TYPE_NONE where the table is full
typedef struct
{
    const char *text;
    unsigned int number;
} CliLeafTyped;

static unsigned int cli_leaf_type_found(const char *type)
{
    const unsigned int count = EMBED_ATOMIC_LOAD(&s_types);
    unsigned int at = 0u;
    while ((at < count) && !cellul.eq(&(CatenaFinitaCfg){.src = s_type[at], .other = type, .cap = CLI_LEAF_TYPE_BYTES}))
    {
        at += 1u;
    }
    return (at < count) ? (at + 1u) : 0u;
}

static void cli_leaf_type_job(void *context)
{
    // Explicit cast reads the context as the type that the job adds
    CliLeafTyped *const one = (CliLeafTyped *)context;
    // another lane can add it after this one looked
    one->number = cli_leaf_type_found(one->text);
    const unsigned int count = EMBED_ATOMIC_LOAD(&s_types);
    if (one->number != 0u)
    {
        return;
    }
    if (count == CLI_LEAF_TYPES)
    {
        one->number = CLI_LEAF_TYPE_NONE;
        return;
    }
    (void)cellul.copy(&(CatenaFinitaCfg){.dst = s_type[count], .src = one->text, .cap = CLI_LEAF_TYPE_BYTES});
    EMBED_ATOMIC_STORE(&s_types, count + 1u);
    one->number = count + 1u;
}

unsigned int cli_leaf_type_placed(const char *type)
{
    if (cellul.len(&(CatenaFinitaCfg){.src = type, .cap = CLI_LEAF_TYPE_BYTES}) >= CLI_LEAF_TYPE_BYTES)
    {
        return CLI_LEAF_TYPE_NONE;
    }
    CliLeafTyped one = {type, cli_leaf_type_found(type)};
    if (one.number == 0u)
    {
        cli_tree_run(cli_leaf_type_job, &one);
    }
    return one.number;
}

const char *cli_leaf_type_text(unsigned int type)
{
    return ((type != 0u) && (type != CLI_LEAF_TYPE_NONE)) ? s_type[type - 1u] : EMBED_NULL;
}

// one leaf whose class a job of the tree adds, and its place, CLI_LEAF_CLASSES where the table is full
typedef struct
{
    const CliLeaf *leaf;
    unsigned int place;
} CliLeafClassed;

// whether the leaf is of the class at `at`, a place below the count
EMBED_INLINE int cli_leaf_class_is(const CliLeaf *leaf, unsigned int at)
{
    return (s_class[at].is == leaf->is) && (s_class[at].binds == leaf->binds) && (s_class[at].base == leaf->base) &&
           (s_class[at].does == leaf->does) && (s_class[at].type == leaf->type);
}

EMBED_INLINE unsigned int cli_leaf_class_found(const CliLeaf *leaf)
{
    const unsigned int count = EMBED_ATOMIC_LOAD(&s_classes);
    unsigned int at = 0u;
    while ((at < count) && !cli_leaf_class_is(leaf, at))
    {
        at += 1u;
    }
    return (at < count) ? at : CLI_LEAF_CLASSES;
}

static void cli_leaf_class_job(void *context)
{
    // Explicit cast reads the context as the leaf that the job adds the class of
    CliLeafClassed *const one = (CliLeafClassed *)context;
    // another lane can add it after this one looked
    one->place = cli_leaf_class_found(one->leaf);
    const unsigned int count = EMBED_ATOMIC_LOAD(&s_classes);
    if ((one->place != CLI_LEAF_CLASSES) || (count == CLI_LEAF_CLASSES))
    {
        return;
    }
    s_class[count] = (CliLeaf){.is = one->leaf->is,
                               .binds = one->leaf->binds,
                               .base = one->leaf->base,
                               .does = one->leaf->does,
                               .type = one->leaf->type};
    EMBED_ATOMIC_STORE(&s_classes, count + 1u);
    one->place = count;
}

unsigned long long cli_leaves_hash(const CliLeavesTextCtx *args)
{
    const unsigned long long factor = 0x9e3779b97f4a7c15ULL;
    unsigned long long hash = (args->size * factor) ^ cli_languages_generation();
    // each step maps two words to two words. Thus texts that differ in one word never meet
    unsigned long long at = 0ULL;
    while (at < args->size)
    {
        const unsigned long long left = args->size - at;
        embed_u64 word = 0ULL;
        memor.cpy(&(MemoriaCfg){
            .dst = &word, .src = args->text + at, .bytes = (left < EMBED_SIZEOF(word)) ? left : EMBED_SIZEOF(word)});
        hash = (hash ^ word) * factor;
        hash ^= hash >> 32u;
        at += EMBED_SIZEOF(word);
    }
    return hash;
}

void cli_leaves_pack_begun(const CliLeavesPackCtx *args)
{
    CliLeavesPack *const pack = args->pack;
    pack->line = (CliLeafRead){.text = args->text, .size = args->size, .names = &pack->names};
    pack->text = args->text;
    pack->size = args->size;
    pack->packed = args->packed;
    pack->room = args->room;
    pack->bytes = 0u;
    pack->count = 0u;
    pack->byte = 0ULL;
    pack->refused = args->packed == EMBED_NULL;
    mmgr_buf_zero(pack->near, EMBED_SIZEOF(pack->near));
}

// the bytes of the text up to `to`, which no leaf has
static void cli_leaves_pack_gap(CliLeavesPack *pack, unsigned long long to)
{
    while ((pack->byte < to) && !pack->refused)
    {
        if (pack->bytes == pack->room)
        {
            pack->refused = 1;
            return;
        }
        pack->packed[pack->bytes] = (pack->text[pack->byte] == 0x0a) ? CLI_LEAF_NEWLINE : CLI_LEAF_GAP;
        pack->bytes += 1u;
        pack->byte += 1ULL;
    }
}

static void cli_leaves_pack_leaf(CliLeavesPack *pack, const CliLeaf *leaf)
{
    cli_leaves_pack_gap(pack, leaf->from);
    const unsigned int slot =
        (unsigned int)(((leaf->is ^ ((unsigned long long)leaf->does << 56u)) * 0x9e3779b97f4a7c15ULL) >> 58u);
    unsigned int place = pack->near[slot];
    if ((place >= EMBED_ATOMIC_LOAD(&s_classes)) || !cli_leaf_class_is(leaf, place))
    {
        place = cli_leaf_class_found(leaf);
        pack->near[slot] = (unsigned char)place;
    }
    if (place == CLI_LEAF_CLASSES)
    {
        CliLeafClassed one = {leaf, CLI_LEAF_CLASSES};
        cli_tree_run(cli_leaf_class_job, &one);
        place = one.place;
    }
    // a leaf that starts before the end of the last has no place in a row of lengths
    if ((place == CLI_LEAF_CLASSES) || (leaf->type == CLI_LEAF_TYPE_NONE) || (leaf->from != pack->byte) ||
        ((pack->room - pack->bytes) < CLI_LEAF_BYTES))
    {
        pack->refused = 1;
        return;
    }
    pack->packed[pack->bytes] = (unsigned char)(place + CLI_LEAF_CLASS);
    pack->bytes += 1u;
    unsigned long long length = leaf->to - leaf->from;
    while (length > 0x7fULL)
    {
        pack->packed[pack->bytes] = (unsigned char)((length & 0x7fULL) | 0x80ULL);
        pack->bytes += 1u;
        length >>= 7u;
    }
    pack->packed[pack->bytes] = (unsigned char)length;
    pack->bytes += 1u;
    pack->byte = leaf->to;
    pack->count += 1u;
}

void cli_leaves_pack_line(const CliLeavesEachCfg *args)
{
    CliLeavesPack *const pack = (CliLeavesPack *)args->context;
    if (pack->refused)
    {
        return;
    }
    // the cell of a line takes the leaves of each line in turn
    pack->line.count = 0u;
    EMBED_CALL(cli_symbols_leaves_line, CliLeavesEachCfg, .context = &pack->line, .leaves = args->leaves);
    pack->refused = pack->line.refused;
    for (unsigned int at = 0u; !pack->refused && (at < pack->line.count); at += 1u)
    {
        cli_leaves_pack_leaf(pack, &pack->line.leaf[at]);
    }
}

int cli_leaves_pack_ended(CliLeavesPack *pack)
{
    g_platform_guard->buf_release(pack->line.leaf, g_leaves_owner);
    pack->line.leaf = EMBED_NULL;
    cli_leaves_pack_gap(pack, pack->size);
    return !pack->refused;
}

void cli_leaves_unpacked(const unsigned char *packed, unsigned int bytes, CliLeafRead *read)
{
    unsigned long long byte = read->base;
    unsigned int at = 0u;
    while (at < bytes)
    {
        const unsigned int class_read = packed[at];
        at += 1u;
        if (class_read < CLI_LEAF_CLASS)
        {
            read->lines += (class_read == CLI_LEAF_NEWLINE) ? 1u : 0u;
            byte += 1ULL;
            continue;
        }
        unsigned long long length = packed[at] & 0x7fu;
        for (unsigned int shift = 7u; (packed[at] & 0x80u) != 0u; shift += 7u)
        {
            at += 1u;
            length |= (unsigned long long)(packed[at] & 0x7fu) << shift;
        }
        at += 1u;
        CliLeaf *const leaf = &read->leaf[read->count];
        *leaf = s_class[class_read - CLI_LEAF_CLASS];
        leaf->from = byte;
        byte += length;
        leaf->to = byte;
        leaf->line = read->lines;
        read->count += 1u;
        if ((leaf->type != 0u) && (read->declared != EMBED_NULL))
        {
            EMBED_CALL(read->declared, DeclaredCfg, .context = read->declared_context, .name = read->text + leaf->from,
                       .length = leaf->to - leaf->from, .type = cli_leaf_type_text(leaf->type), .line = leaf->line);
        }
    }
}

int cli_leaves_cut(const char *text, unsigned long long size)
{
    unsigned long long at = 0ULL;
    int cut = 0;
    while (!cut && ((size - at) > CLI_HIGHLIGHT_CHARACTERS))
    {
        const char *const end = cellul.chr(&(CatenaFinitaCfg){.src = text + at, .cap = size - at, .byte = '\n'});
        const unsigned long long next = (end != EMBED_NULL) ? (unsigned long long)(end - text) : size;
        cut = (next - at) > CLI_HIGHLIGHT_CHARACTERS;
        at = (end != EMBED_NULL) ? (next + 1ULL) : size;
    }
    return cut;
}

int cli_leaves_stored(const CliLeavesStoredCtx *args)
{
    CliTreeLeaves kept = {.path = args->path, .size = args->size};
    if (!cli_tree_leaves_read(&kept))
    {
        return 0;
    }
    // the hash of the text goes only for a text of the size that the branch keeps
    kept.hash = EMBED_CALL(cli_leaves_hash, CliLeavesTextCtx, .text = args->text, .size = args->size);
    kept.packed = g_platform_guard->temporary_buf_alloc(kept.bytes, g_leaves_owner);
    CliLeaf *const leaf = (kept.packed != EMBED_NULL)
                              ? g_platform_guard->temporary_buf_alloc(
                                    ((unsigned long long)kept.count + 1ULL) * EMBED_SIZEOF(CliLeaf), g_leaves_owner)
                              : EMBED_NULL;
    const int found = (leaf != EMBED_NULL) && cli_tree_leaves_read(&kept);
    if (found)
    {
        *args->read = (CliLeafRead){.text = args->text,
                                    .leaf = leaf,
                                    .capacity = kept.count + 1u,
                                    .size = args->size,
                                    .declared = args->each,
                                    .declared_context = args->context};
        cli_leaves_unpacked(kept.packed, kept.bytes, args->read);
        // a last line with no end is a line too
        args->read->lines += ((args->size != 0ULL) && (args->text[args->size - 1ULL] != 0x0a)) ? 1u : 0u;
        args->read->cut = cli_leaves_cut(args->text, args->size);
    }
    else
    {
        g_platform_guard->buf_release(leaf, g_leaves_owner);
    }
    g_platform_guard->buf_release(kept.packed, g_leaves_owner);
    return found;
}
