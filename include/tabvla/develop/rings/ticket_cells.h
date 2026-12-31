// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// ticket_cells.h: a job handed from any thread to one thread through a ticket ring. The job is a pointer, or the token of
// a movable cell. A push waits for the room of its place, and a pop never waits. The caller has the ring, its turnstiles,
// its counts and its wake
#ifndef TICKET_CELLS_H
#define TICKET_CELLS_H
#include "base/system_calls/command_line_base.h"
#include "base/ticket_order/ticket_order.h"
#include "embed_atomic.h"

// `job` pushed at the next ticket of `next`. The call waits on `room` until the thread that pops gives the place back.
// The passes enter at the address `place`, which is one of the caller's own
EMBED_INLINE void ticket_job_pushed(const EmbedTicketRing *ring, EmbedTurnstiles *turnstiles, embed_atomic_u32 *next,
                                    Wake *room, const void *place, void *job)
{
    const embed_u32 ticket = EMBED_ATOMIC_ADD_32(next, 1u);
    unsigned int seen = EMBED_CALL(wake_internal.wake_read, WakeCtx, .wake = room);
    while (!ticket_order_room(ring, ticket))
    {
        EMBED_CALL(wake_internal.wake_wait_seen, WakeCtx, .wake = room, .seen = seen);
        seen = EMBED_CALL(wake_internal.wake_read, WakeCtx, .wake = room);
    }
    const embed_u64 stamp = EMBED_CALL(embed_ticket_stamp, EmbedTicketStampCfg, ticket_order_epoch(), ticket);
    // Explicit cast carries the address as the place that the passes enter at
    const embed_atomic_uptr_value address = (embed_atomic_uptr_value)(embed_word)place;
    embed_u64 found = 0u;
    (void)EMBED_CALL(embed_ticket_ring_pass_grant, EmbedTicketRingPassGrantCfg, turnstiles, address, ring, stamp,
                     &found);
    (void)EMBED_CALL(embed_ticket_ring_pass_push, EmbedTicketRingPassPushCfg, turnstiles, address, ring, stamp, job,
                     &found);
}

// The job at the ticket `taken` popped into `job_out`, and its place given back. `taken` then goes to the next ticket.
// The answer is 1, or 0 with `job_out` as it was where no job waits
EMBED_INLINE int ticket_job_popped(const EmbedTicketRing *ring, EmbedTurnstiles *turnstiles, embed_u32 *taken, Wake *room,
                                   void **job_out)
{
    embed_word stamp = 0u;
    if (!ticket_order_pushed(ring, *taken, &stamp))
    {
        return 0;
    }
    // Explicit cast carries the address of a local of this thread as the place that the passes enter at
    const embed_atomic_uptr_value address = (embed_atomic_uptr_value)(embed_word)&stamp;
    embed_u64 found = 0u;
    (void)EMBED_CALL(embed_ticket_ring_pass_pop, EmbedTicketRingPassPopCfg, turnstiles, address, ring, stamp, job_out,
                     &found);
    (void)EMBED_CALL(embed_ticket_ring_drain_release, EmbedTicketRingDrainReleaseCfg, turnstiles, ring, stamp, &found);
    *taken += 1u;
    // the thread that waits for the room of the place
    EMBED_CALL(wake_internal.wake_all, WakeCtx, .wake = room);
    return 1;
}

// the movable cell `cell` pushed as a job, with its token as the place
EMBED_INLINE void ticket_cell_pushed(const EmbedTicketRing *ring, EmbedTurnstiles *turnstiles, embed_atomic_u32 *next,
                                     Wake *room, const CarcerMovableEntry *cell)
{
    // Explicit cast carries the token of the cell as the job
    ticket_job_pushed(ring, turnstiles, next, room, cell, (void *)(embed_word)cell);
}

// The cell of the next job popped, or EMBED_NULL where no job waits. The caller gives the cell back
EMBED_INLINE const CarcerMovableEntry *ticket_cell_popped(const EmbedTicketRing *ring, EmbedTurnstiles *turnstiles,
                                                          embed_u32 *taken, Wake *room)
{
    void *popped = EMBED_NULL;
    (void)ticket_job_popped(ring, turnstiles, taken, room, &popped);
    // Explicit cast reads the job as the token of the cell
    return (const CarcerMovableEntry *)popped;
}

#endif
