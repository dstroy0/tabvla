// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// symbols_long_lanes.c: the lanes of symbols_long_lanes.h, on workers of their own. The lanes of the tree can wait for
// a long file, and thus its parts never wait for a lane of the tree
#include "symbols_long_lanes.h"
#include "../machine/cores.h"
#include "base/job_ring/job_workers.h"
#include "platform/platform.h"
#include "symbols_branch.h"
#include "symbols_internal.h"
#include "symbols_stored.h"

// the most lanes of a round, and the places of their ring, a power of two
#define CLI_LONG_LANES 8u
#define CLI_LONG_LANES_SHIFT 3u

// the first room of a part for its declarations and for their names. Both cells grow
#define CLI_LONG_PART_DECLARED 4096u
#define CLI_LONG_PART_NAMES (1u << 16u)

// the round that goes on: its parts, and the next one that no lane took
typedef struct
{
    CliLongPart *part;
    unsigned int count;
    embed_atomic_u32 next;
} CliLongRound;

static CliLongRound s_long_round;

// the cells of the declarations of a part: EMBED_NULL where the pool has no room for them
static CliTreeWalk *cli_long_part_cells(void)
{
    CliTreeWalk *const cells = g_platform_guard->temporary_buf_alloc(EMBED_SIZEOF(*cells), g_code_owner);
    if (cells == EMBED_NULL)
    {
        return EMBED_NULL;
    }
    *cells = (CliTreeWalk){.grows = 1, .symbol_capacity = CLI_LONG_PART_DECLARED, .text_capacity = CLI_LONG_PART_NAMES};
    cells->read_symbols = g_platform_guard->temporary_buf_alloc(
        (unsigned long long)CLI_LONG_PART_DECLARED * EMBED_SIZEOF(CliDeclaration), g_code_owner);
    cells->read_text = g_platform_guard->temporary_buf_alloc(CLI_LONG_PART_NAMES, g_code_owner);
    if ((cells->read_symbols == EMBED_NULL) || (cells->read_text == EMBED_NULL))
    {
        EMBED_CALL(cli_symbols_walk_released, SymbolsCtx, .walk = cells);
        return EMBED_NULL;
    }
    return cells;
}

// The room for the packed leaves of `size` bytes: two a byte, as a leaf of one byte takes its class and its length. The
// last leaf needs the most that a leaf can take
static unsigned int cli_long_part_room(unsigned long long size)
{
    const unsigned long long room = (2ULL * size) + 16ULL;
    // the value is at most CLI_LEAVES_PACKED
    return (room < CLI_LEAVES_PACKED) ? (unsigned int)room : CLI_LEAVES_PACKED;
}

// each part that no lane took colored, up to the last
static void cli_long_parts_taken(void)
{
    for (;;)
    {
        const unsigned int at = EMBED_ATOMIC_ADD_32(&s_long_round.next, 1u);
        if (at >= s_long_round.count)
        {
            return;
        }
        CliLongPart *const part = &s_long_round.part[at];
        part->lines = 0u;
        part->colored = 0;
        part->cells = cli_long_part_cells();
        if (part->cells == EMBED_NULL)
        {
            continue;
        }
        (void)cellul.copy(&(CatenaFinitaCfg){.dst = part->left, .src = part->entered, .cap = CLI_SYMBOLS_STATE});
        part->colored = 1;
        const unsigned int room = cli_long_part_room(part->size);
        part->packed = g_platform_guard->temporary_buf_alloc(room, g_code_owner);
        // the hash goes first, as in the walk of a short file
        part->leaves.hash = EMBED_CALL(cli_leaves_hash, CliLeavesTextCtx, .text = part->text, .size = part->size);
        CliLeavesPack pack;
        EMBED_CALL(cli_leaves_pack_begun, CliLeavesPackCtx, .pack = &pack, .text = part->text, .size = part->size,
                   .packed = part->packed, .room = room);
        EMBED_CALL(cli_symbols_path_read_languages_internal.declared_in, CliSymbolsPathReadLanguagesCtx,
                   .path = part->path, .text = part->text, .size = part->size, .each = cli_leaf_declare,
                   .context = part->cells, .state = part->left, .line = &part->lines, .more = !part->ended,
                   .colored = &part->colored, .pack = &pack);
        const int packed = cli_leaves_pack_ended(&pack) && part->colored;
        part->leaves.bytes = packed ? pack.bytes : 0u;
        part->leaves.count = packed ? pack.count : 0u;
    }
}

// A lane on a worker. One that the pool refuses a pass takes no part, and the other lanes take them all
static int cli_long_lane_ran(void *job)
{
    PlatformPoolPass pass;
    (void)job;
    if (platform_pool_pass_entered(&pass))
    {
        cli_long_parts_taken();
        platform_pool_pass_left(&pass);
    }
    return 1;
}

static EmbedTicketRingSlot s_long_lane_jobs[1u << CLI_LONG_LANES_SHIFT];
static JobWorkers s_long_lane_workers = JOB_WORKERS_INIT(cli_long_lane_ran, s_long_lane_jobs, CLI_LONG_LANES_SHIFT);

unsigned int cli_long_lanes(void)
{
    const unsigned int cores = cli_cores_for_work();
    return (cores < CLI_LONG_LANES) ? cores : CLI_LONG_LANES;
}

void cli_long_lanes_colored(CliLongPart *part, unsigned int count)
{
    const unsigned int lanes = cli_long_lanes();
    const unsigned int most = ((count < lanes) ? count : lanes) - 1u;
    const unsigned int started = (most != 0u) ? job_workers_started(&s_long_lane_workers, most) : 0u;
    const unsigned int others = (started < most) ? started : most;
    embed_u32 ticket[CLI_LONG_LANES];
    s_long_round.part = part;
    s_long_round.count = count;
    EMBED_ATOMIC_STORE(&s_long_round.next, 0u);
    for (unsigned int at = 0u; at < others; at += 1u)
    {
        ticket[at] = job_workers_push(&s_long_lane_workers, &s_long_round);
    }
    cli_long_parts_taken();
    for (unsigned int at = 0u; at < others; at += 1u)
    {
        job_workers_waited(&s_long_lane_workers, ticket[at]);
    }
}

void cli_long_lanes_released(CliLongPart *part, unsigned int count)
{
    for (unsigned int at = 0u; at < count; at += 1u)
    {
        if (part[at].cells != EMBED_NULL)
        {
            EMBED_CALL(cli_symbols_walk_released, SymbolsCtx, .walk = part[at].cells);
        }
        part[at].cells = EMBED_NULL;
        g_platform_guard->buf_release(part[at].packed, g_code_owner);
        part[at].packed = EMBED_NULL;
    }
}
