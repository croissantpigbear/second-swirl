/**
 * vmu_store.c
 *
 * See vmu_store.h for the design. A bank or game switch goes through these phases, one step per vmu_store_service() call:
 *
 *   PH_IDLE        nothing in hand: look for a request, or save the live image if it is due
 *   PH_SWAP_WAIT   the new image is loaded and offered; core 0 takes it between two frames
 *   PH_FLUSH_OLD   core 0 has let go of the old image: save it if it had unsaved changes
 *
 * "Seqlock": the writer makes a counter odd before it writes and even after. The reader notes the counter, copies, and looks
 * again: unchanged and even means the copy is whole. The writer never waits, which is what core 0 needs.
 *
 * Pure C; the card and the clock come in through the backend, so this is tested on a PC
 * with real threads standing in for the two cores.
 */

#include <stdio.h>
#include <string.h>

#include "vmu_store.h"
#include "vmu_format.h"

#define ATOM_LOAD(p)        __atomic_load_n((p), __ATOMIC_ACQUIRE)
#define ATOM_STORE(p, v)    __atomic_store_n((p), (v), __ATOMIC_RELEASE)

enum { PH_IDLE = 0, PH_SWAP_WAIT, PH_FLUSH_OLD };
enum { SW_NONE = 0, SW_POSTED = 1, SW_DONE = 2, SW_REFUSED = 3 };  /* swap_state: nothing, offered by core 1, taken / not by core 0 */

void vmu_store_policy_default(vmu_store_policy_t *pol)
{
    pol->flush_idle_ms = 2000;
    pol->flush_max_ms = 10000;
    pol->retry_backoff_ms = 5000;
}

uint32_t vmu_store_hash(const uint8_t *bytes, size_t len)
{
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < len; i++)
    {
        h ^= bytes[i];
        h *= 16777619u;
    }
    return h;
}

void vmu_store_filename(uint32_t game_hash, uint8_t bank, char *out, size_t n)
{
    if (game_hash == 0)
        snprintf(out, n, "vmu_%c.bin", 'a' + (bank % VMU_STORE_BANKS));
    else
        snprintf(out, n, "%08lX.V%u", (unsigned long)game_hash, (unsigned)(bank % VMU_STORE_BANKS));
}

void vmu_store_path(const char *dir, uint32_t game_hash, uint8_t bank, char *out, size_t n)
{
    if (dir && dir[0] && game_hash != 0)
        snprintf(out, n, "%s/bank%u.bin", dir, (unsigned)(bank % VMU_STORE_BANKS));
    else
        vmu_store_filename(game_hash, bank, out, n);
}

void vmu_store_init(vmu_store_t *s, const vmu_store_backend_t *be, const vmu_store_policy_t *pol, uint8_t *buf_a, uint8_t *buf_b)
{
    memset(s, 0, sizeof(*s));
    s->be = *be;
    if (pol)
        s->pol = *pol;
    else
        vmu_store_policy_default(&s->pol);
    s->buf[0] = buf_a;
    s->buf[1] = buf_b;
    vmu_format(buf_a);                                       /* a formatted, empty VMU until a bank is loaded */
    memset(buf_b, 0xFF, VMU_STORE_IMAGE_SIZE);
    s->live = buf_a;
    s->stage = buf_b;
    s->bank_req = -1;
    s->swap_ptr = NULL;
    s->retired = NULL;
}

/* ---------------------------------------------------------------- [core0] */

void vmu_store_commit_begin(vmu_store_t *s)
{
    __atomic_fetch_add(&s->gen, 1, __ATOMIC_ACQ_REL);       /* odd: a copy is in progress */
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
}

void vmu_store_commit_end(vmu_store_t *s)
{
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    __atomic_fetch_add(&s->gen, 1, __ATOMIC_RELEASE);        /* even again */
    uint32_t now = s->be.now_ms();
    if (!ATOM_LOAD(&s->dirty))
        ATOM_STORE(&s->first_dirty_ms, now);
    ATOM_STORE(&s->last_commit_ms, now);
    ATOM_STORE(&s->dirty, 1u);
}

void vmu_store_note_game_id(vmu_store_t *s, const uint8_t *bytes, size_t len)
{
    if (len > VMU_STORE_GAMEID_MAX)
        len = VMU_STORE_GAMEID_MAX;
    __atomic_fetch_add(&s->gid_seq, 1, __ATOMIC_ACQ_REL);    /* odd: being written */
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    memcpy(s->gid_bytes, bytes, len);
    s->gid_len = (uint32_t)len;
    s->gid_named = 0;
    s->gid_title_len = 0;
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    __atomic_fetch_add(&s->gid_seq, 1, __ATOMIC_RELEASE);    /* even: published */
}

void vmu_store_note_game(vmu_store_t *s, const uint8_t *id, size_t id_len, const char *title, size_t title_len)
{
    if (id_len > VMU_STORE_GAMEID_MAX)
        id_len = VMU_STORE_GAMEID_MAX;
    if (title_len > VMU_STORE_TITLE_MAX)
        title_len = VMU_STORE_TITLE_MAX;
    __atomic_fetch_add(&s->gid_seq, 1, __ATOMIC_ACQ_REL);    /* odd: being written */
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    memcpy(s->gid_bytes, id, id_len);
    s->gid_len = (uint32_t)id_len;
    if (title_len)
        memcpy(s->gid_title, title, title_len);
    s->gid_title_len = (uint32_t)title_len;
    s->gid_named = 1;
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    __atomic_fetch_add(&s->gid_seq, 1, __ATOMIC_RELEASE);    /* even: published */
}

/* Core 0, between frames: take the image core 1 has ready, if any. Just a change of pointer. Never half-way through a block
 * write, or its first part would go to one image and its last to the other. */
uint8_t *vmu_store_poll_swap(vmu_store_t *s, bool write_in_progress)
{
    if (ATOM_LOAD(&s->swap_state) != SW_POSTED || write_in_progress)
        return NULL;

    if (s->swap_reload && ATOM_LOAD(&s->dirty))
    {
        ATOM_STORE(&s->swap_state, SW_REFUSED);             /* the console has written to this bank since: that is the newest */
        return NULL;
    }
    uint8_t *old = s->live;
    /* Whatever is dirty belongs to the image we are retiring; the incoming image is clean as loaded */
    s->retired_dirty = __atomic_exchange_n(&s->dirty, 0u, __ATOMIC_ACQ_REL);
    s->live = s->swap_ptr;
    s->live_game = s->swap_game;
    s->live_bank = s->swap_bank;
    s->retired = old;
    ATOM_STORE(&s->swap_state, SW_DONE);
    return s->live;
}

void vmu_store_set_maple_running(vmu_store_t *s, bool running)
{
    ATOM_STORE(&s->maple_running, running ? 1u : 0u);
}

/* ---------------------------------------------------------------- any core */

void vmu_store_request_bank(vmu_store_t *s, uint8_t bank)
{
    if (bank < VMU_STORE_BANKS)
        __atomic_store_n(&s->bank_req, (int32_t)bank, __ATOMIC_RELEASE);
}

void vmu_store_get_live(const vmu_store_t *s, uint32_t *game_hash, uint8_t *bank)
{
    if (game_hash) *game_hash = s->live_game;
    if (bank) *bank = (uint8_t)s->live_bank;
}

const char *vmu_store_game_dir(const vmu_store_t *s)
{
    return s->cur_dir;
}

vmu_store_status_t vmu_store_status(const vmu_store_t *s)
{
    vmu_store_status_t st;
    memset(&st, 0, sizeof(st));
    st.bank = (uint8_t)s->live_bank;
    st.game_hash = s->live_game;
    st.sd_available = s->sd;
    st.dirty = s->dirty != 0;
    st.busy = s->phase != PH_IDLE;
    st.switching = s->phase == PH_SWAP_WAIT;
    st.next_bank = (uint8_t)s->tgt_bank;
    st.sd_error = s->sd_error || s->cur_unreadable;
    st.saved_known = s->saved_known;
    st.saved_at_ms = s->saved_at_ms;
    st.saves = s->saves;
    st.loads = s->loads;
    st.failures = s->failures;
    return st;
}

/* ---------------------------------------------------------------- [core1] */

#ifdef VMU_STORE_TEST_HOOKS
/* Test builds copy in 256-byte chunks and call a hook between them, so a test can land a "console write" in the middle of a
 * snapshot deterministically. Production builds use a single memcpy. */
void (*vmu_store_hook_copy)(size_t offset);
static void copy_image(uint8_t *dst, const uint8_t *src)
{
    for (size_t off = 0; off < VMU_STORE_IMAGE_SIZE; off += 256)
    {
        memcpy(dst + off, src + off, 256);
        if (vmu_store_hook_copy)
            vmu_store_hook_copy(off);
    }
}
#else
static void copy_image(uint8_t *dst, const uint8_t *src) { memcpy(dst, src, VMU_STORE_IMAGE_SIZE); }
#endif

/* Read the live image consistently, retrying if the Maple core wrote a block meanwhile. */
static bool snapshot(vmu_store_t *s, uint8_t *dst)
{
    for (int tries = 0; tries < 8; tries++)
    {
        uint32_t g1 = ATOM_LOAD(&s->gen);
        if (g1 & 1u)
            continue;                                        /* a block copy is in flight: it takes microseconds */
        copy_image(dst, s->live);
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        if (__atomic_load_n(&s->gen, __ATOMIC_RELAXED) == g1)
            return true;
    }
    return false;
}

/* Read a bank into `dst`. True if it has a file that could not be read: what is in `dst` must then never be saved to it. */
static bool load_image(vmu_store_t *s, uint8_t *dst, const char *dir, uint32_t game, uint8_t bank)
{
    char name[VMU_STORE_NAME_MAX];
    vmu_store_path(dir, game, bank, name, sizeof(name));
    int r = s->be.load(dst, name);
    if (r != VMU_STORE_LOAD_OK || vmu_is_blank(dst))
        vmu_format(dst);         /* a new bank, or a file written out blank by the original vmu_load(): a formatted, empty VMU.
                                  * Not marked dirty: it reaches the card with the console's first save to it. */
    s->loads++;
    if (r == VMU_STORE_LOAD_FAILED)
    {
        s->failures++;
        s->backoff_until = s->be.now_ms() + s->pol.retry_backoff_ms;
        return true;
    }
    return false;
}

/* Load the wanted image and put it up for the Maple core to adopt (or adopt it ourselves if it is not running yet).
 * `reload`: it is the bank we have already, read from the card again. */
static void begin_switch(vmu_store_t *s, bool reload)
{
    s->tgt_game = s->want_game;
    s->tgt_bank = s->want_bank;
    s->old_game = s->cur_game;
    s->old_bank = s->cur_bank;
    memcpy(s->tgt_dir, s->want_dir, sizeof(s->tgt_dir));
    memcpy(s->old_dir, s->cur_dir, sizeof(s->old_dir));
    s->old_unreadable = s->cur_unreadable;
    s->old_card = s->cur_card;
    s->tgt_unreadable = false;
    s->tgt_card = s->sd ? s->card_no : 0;

    if (s->sd)
        s->tgt_unreadable = load_image(s, s->stage, s->tgt_dir, s->tgt_game, (uint8_t)s->tgt_bank);
    else
        vmu_format(s->stage);                                /* no card: an empty VMU that lives in RAM */

    if (reload && s->cur_card == s->card_no && s->tgt_unreadable)
    {
        s->cur_unreadable = true;                            /* keep what we have; try again later */
        return;
    }
    if (reload && !s->tgt_unreadable && memcmp(s->stage, s->live, VMU_STORE_IMAGE_SIZE) == 0)
    {
        s->cur_card = s->card_no;                            /* no difference: the console need not notice anything */
        s->cur_unreadable = false;
        return;
    }

    s->swap_reload = reload;
    s->swap_ptr = s->stage;
    s->swap_game = s->tgt_game;
    s->swap_bank = s->tgt_bank;
    s->stage = NULL;                                         /* it is the live image's now (or will be) */

    if (!ATOM_LOAD(&s->maple_running))
    {
        uint8_t *old = s->live;
        s->retired_dirty = __atomic_exchange_n(&s->dirty, 0u, __ATOMIC_ACQ_REL);
        s->live = s->swap_ptr;
        s->live_game = s->swap_game;
        s->live_bank = s->swap_bank;
        s->retired = old;
        ATOM_STORE(&s->swap_state, SW_DONE);
    }
    else
    {
        ATOM_STORE(&s->swap_state, SW_POSTED);
    }
    s->phase = PH_SWAP_WAIT;
}

#ifdef VMU_STORE_TEST_HOOKS
void (*vmu_store_hook_gameid)(void);        /* test hook: called after the mailbox bytes were copied */
#endif

/* The game core 0 last heard about, if it is news. False if there is nothing new, or it is being rewritten right now. */
static bool read_game_id(vmu_store_t *s, uint8_t *out, size_t *len, char *title, size_t *title_len, bool *named)
{
    uint32_t q1 = ATOM_LOAD(&s->gid_seq);
    if ((q1 & 1u) || q1 == s->gid_seen_seq)
        return false;
    size_t n = s->gid_len;
    if (n > VMU_STORE_GAMEID_MAX)
        n = VMU_STORE_GAMEID_MAX;
    memcpy(out, s->gid_bytes, n);
    size_t tn = s->gid_title_len;
    if (tn > VMU_STORE_TITLE_MAX)
        tn = VMU_STORE_TITLE_MAX;
    memcpy(title, s->gid_title, tn);
    bool nm = s->gid_named != 0;
#ifdef VMU_STORE_TEST_HOOKS
    if (vmu_store_hook_gameid)
        vmu_store_hook_gameid();
#endif
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    if (__atomic_load_n(&s->gid_seq, __ATOMIC_RELAXED) != q1)
        return false;                                        /* rewritten while we read: next tick */
    s->gid_seen_seq = q1;
    *len = n;
    *title_len = tn;
    *named = nm;
    return true;
}

/* Time to save? Once the console has been quiet for flush_idle_ms (a game writes a save as many blocks in a row), or after
 * flush_max_ms if it never stops. */
static bool flush_due(const vmu_store_t *s, uint32_t now)
{
    if (!ATOM_LOAD(&s->dirty))
        return false;
    uint32_t idle = now - ATOM_LOAD(&s->last_commit_ms);
    uint32_t age = now - ATOM_LOAD(&s->first_dirty_ms);
    return idle >= s->pol.flush_idle_ms || age >= s->pol.flush_max_ms;
}

/* Save the live image: copy it first, so the console can go on writing while the card is busy */
static void do_flush(vmu_store_t *s, uint32_t now)
{
    /* Clear the flag BEFORE the snapshot: a write that lands after this sets it again, so it is never lost. */
    __atomic_exchange_n(&s->dirty, 0u, __ATOMIC_ACQ_REL);
    if (!snapshot(s, s->stage))
    {
        ATOM_STORE(&s->dirty, 1u);                           /* writes kept interrupting: try again next tick */
        return;
    }
    char name[VMU_STORE_NAME_MAX];
    vmu_store_path(s->cur_dir, s->cur_game, (uint8_t)s->cur_bank, name, sizeof(name));
    if (s->be.save(s->stage, name))
    {
        s->saves++;
        s->saved_known = true;
        s->saved_at_ms = now;
        s->sd_error = false;
    }
    else
    {
        s->failures++;
        s->sd_error = true;
        ATOM_STORE(&s->dirty, 1u);                           /* nothing is lost: still dirty, retry after a pause */
        s->backoff_until = now + s->pol.retry_backoff_ms;
    }
}

void vmu_store_card_back(vmu_store_t *s)
{
    s->sd = true;
    s->sd_error = false;
    s->backoff_until = s->be.now_ms();
    s->card_arrived = true;                                  /* the rest happens when the service next runs */
}

void vmu_store_attach_sd(vmu_store_t *s, bool available)
{
    s->sd = available;
    s->sd_error = false;
    if (!available)
        return;
    s->card_no++;
    if (!ATOM_LOAD(&s->maple_running))
    {
        /* The console is not polling yet, so loading straight into the live image is safe */
        s->cur_unreadable = load_image(s, s->live, s->cur_dir, s->cur_game, (uint8_t)s->cur_bank);
        s->cur_card = s->card_no;
    }
    else
    {
        vmu_store_card_back(s);
    }
}

/* A bank of this game that has no file yet: `first` if possible, never `avoid`. -1: all ten have one. -2: the card won't say. */
static int free_bank(vmu_store_t *s, const char *dir, uint32_t game, uint32_t first, int avoid)
{
    for (uint32_t i = 0; i <= VMU_STORE_BANKS; i++)
    {
        uint32_t b = i == 0 ? first : i - 1;
        if ((int)b == avoid)
            continue;
        char name[VMU_STORE_NAME_MAX];
        vmu_store_path(dir, game, (uint8_t)b, name, sizeof(name));
        int r = s->be.exists ? s->be.exists(name) : VMU_STORE_LOAD_FAILED;
        if (r == VMU_STORE_LOAD_MISSING)
            return (int)b;
        if (r == VMU_STORE_LOAD_FAILED)
            return -2;
    }
    return -1;
}

/* The console saved before this card was there. Its image stays live and becomes a bank that the card has no file for; the
 * ordinary saving does the rest. */
static void keep_as_free_bank(vmu_store_t *s, uint32_t now)
{
    int b = free_bank(s, s->cur_dir, s->cur_game, s->cur_bank, -1);
    if (b < 0)
    {
        s->failures++;
        s->sd_error = true;                                  /* no room: shown as an error, and nothing is overwritten */
        s->backoff_until = now + s->pol.retry_backoff_ms;
        return;
    }
    if (s->want_game == s->cur_game && s->want_bank == s->cur_bank)
        s->want_bank = (uint32_t)b;
    s->cur_bank = (uint32_t)b;
    s->live_bank = (uint32_t)b;                              /* no swap is posted here, so core 0 isn't writing it */
    s->cur_card = s->card_no;
    s->cur_unreadable = false;
}

/* Core 1's step, about every 20 ms: carry on with a switch in hand, else start what was asked for, else save if due */
void vmu_store_service(vmu_store_t *s)
{
    uint32_t now = s->be.now_ms();

    if (s->phase == PH_SWAP_WAIT)
    {
        uint32_t sw = ATOM_LOAD(&s->swap_state);
        if (sw == SW_REFUSED)
        {
            s->stage = s->swap_ptr;                          /* not needed after all */
            ATOM_STORE(&s->swap_state, SW_NONE);
            s->phase = PH_IDLE;
            return;
        }
        if (sw != SW_DONE)
            return;                                          /* the Maple core has not had a gap between frames yet */
        s->stage = s->retired;                               /* the old image is ours now */
        s->cur_game = s->tgt_game;
        s->cur_bank = s->tgt_bank;
        memcpy(s->cur_dir, s->tgt_dir, sizeof(s->cur_dir));
        s->cur_unreadable = s->tgt_unreadable;
        s->cur_card = s->tgt_card;
        ATOM_STORE(&s->swap_state, SW_NONE);
        /* (with the card away, an image that belongs to it waits for it; one that never had a card is gone, as always) */
        if (s->retired_dirty && !s->old_unreadable && (s->sd || (s->old_card != 0 && s->old_card == s->card_no)))
            s->phase = PH_FLUSH_OLD;
        else
            s->phase = PH_IDLE;
        return;
    }

    if (s->phase == PH_FLUSH_OLD)
    {
        if (!s->sd || now < s->backoff_until)
            return;
        if (s->old_card != s->card_no)
        {
            int b = free_bank(s, s->old_dir, s->old_game, s->old_bank, s->old_game == s->cur_game ? (int)s->cur_bank : -1);
            if (b < 0)
            {
                s->failures++;
                s->sd_error = true;
                s->backoff_until = now + s->pol.retry_backoff_ms;
                if (b == -1)
                    s->phase = PH_IDLE;                      /* no room for it anywhere */
                return;
            }
            s->old_bank = (uint32_t)b;
            s->old_card = s->card_no;
        }
        char name[VMU_STORE_NAME_MAX];
        vmu_store_path(s->old_dir, s->old_game, (uint8_t)s->old_bank, name, sizeof(name));
        if (s->be.save(s->stage, name))
        {
            s->saves++;
            s->saved_known = true;
            s->saved_at_ms = now;
            s->sd_error = false;
            s->phase = PH_IDLE;
        }
        else
        {
            s->failures++;
            s->sd_error = true;
            s->backoff_until = now + s->pol.retry_backoff_ms;
        }
        return;
    }

    /* idle: read requests */
    uint8_t id[VMU_STORE_GAMEID_MAX + 1];
    char title[VMU_STORE_TITLE_MAX + 1];
    size_t id_len = 0, title_len = 0;
    bool named = false;
    if (read_game_id(s, id, &id_len, title, &title_len, &named) && id_len > 0)
    {
        uint32_t h = vmu_store_hash(id, id_len);
        if (h != 0 && h != s->want_game)
        {
            int def = s->be.game_default_bank ? s->be.game_default_bank(h) : -1;
            s->want_game = h;
            s->want_bank = (def >= 0 && def < VMU_STORE_BANKS) ? (uint32_t)def : 0u;
            s->want_dir[0] = '\0';
            s->want_id[0] = '\0';
            if (named && s->be.game_dir)
            {
                id[id_len] = 0;
                title[title_len] = 0;
                memcpy(s->want_id, id, id_len + 1);
                memcpy(s->want_title, title, title_len + 1);
                s->be.game_dir(h, (const char *)id, title, s->want_dir, sizeof(s->want_dir));
                s->want_dir[sizeof(s->want_dir) - 1] = '\0';
            }
            if (s->be.game_changed)
                s->be.game_changed(h);
        }
    }
    int32_t br = __atomic_exchange_n(&s->bank_req, -1, __ATOMIC_ACQ_REL);
    if (br >= 0 && br < VMU_STORE_BANKS)
        s->want_bank = (uint32_t)br;

    if (s->card_arrived && s->sd)
    {
        s->card_arrived = false;
        if (s->want_id[0] && s->be.game_dir)
        {
            /* the game may have a folder on this card, under another title */
            s->be.game_dir(s->want_game, s->want_id, s->want_title, s->want_dir, sizeof(s->want_dir));
            s->want_dir[sizeof(s->want_dir) - 1] = '\0';
            if (s->want_game == s->cur_game)
                memcpy(s->cur_dir, s->want_dir, sizeof(s->cur_dir));
        }
        if (!ATOM_LOAD(&s->dirty))
            s->starting = true;                              /* nothing waiting to be saved: what the card has counts */
    }
    if (s->sd && s->cur_card != s->card_no && ATOM_LOAD(&s->dirty) && now >= s->backoff_until)
    {
        keep_as_free_bank(s, now);
        return;
    }

    bool switching = s->want_game != s->cur_game || s->want_bank != s->cur_bank;
    if (s->starting)
    {
        s->starting = false;
        if (!switching)
        {
            begin_switch(s, true);
            return;
        }
    }
    if (switching)
    {
        if (!s->sd && s->cur_card != 0 && s->cur_card == s->card_no && ATOM_LOAD(&s->dirty))
            return;                                          /* its card is away: stay until these changes are saved */
        begin_switch(s, false);
        return;
    }
    if (s->cur_unreadable)
    {
        if (s->sd && now >= s->backoff_until && !ATOM_LOAD(&s->dirty))
            s->starting = true;                              /* nothing written yet: try to read it again (next step) */
        return;                                              /* and in any case, don't save over it */
    }
    if (s->sd && s->cur_card == s->card_no && now >= s->backoff_until && flush_due(s, now))
        do_flush(s, now);
}
