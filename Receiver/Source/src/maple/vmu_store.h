/**
 * vmu_store.h
 *
 * The VMU's contents and their files, arranged so that the core answering the console never waits for the SD card.
 *
 * Two cores are involved:
 *   core 0 ("Maple core")   answers the console. May only call the functions marked [core0]; they never block, never touch the
 *                           SD card and are safe to call between or during frames.
 *   core 1 ("service core") the Bluetooth core. Calls vmu_store_service() every ~20 ms from a BTstack timer; this is the only
 *                           place SD card reads and writes happen.
 *
 * Hand-off rules (all lock-free):
 *   - Writes by the console go straight into the live 128 KiB image. A seqlock counter brackets each block copy so the service
 *     core can take a consistent snapshot to save, retrying if a write landed during the copy.
 *   - A bank or game switch loads the new image into a second 128 KiB buffer, then the Maple core swaps the live pointer between
 *     frames (and never mid-write). The old buffer, now private to the service core, is then saved if it was dirty. Nothing a game
 *     wrote before the swap is lost, and the console is never made to wait for the card.
 *   - Saves are debounced: a dirty image is written once it has been idle for `flush_idle_ms`, or after `flush_max_ms` regardless.
 *
 *   - A bank whose file exists but can't be read shows as an empty VMU with an error, and is not saved over. The service core keeps
 *     trying to read it for as long as the console has written nothing to the empty one.
 *
 *   - The card may come and go at any time. The store knows, for each image, which card it belongs to:
 *       taken out and put back   what is waiting to be saved goes to it then; until then a bank with unsaved changes is not left
 *       first seen late, or another card   if nothing was written meanwhile, the bank is loaded from it. If the console has saved,
 *                                that image is kept, as the first bank that has no file on the card: neither the new saves nor
 *                                those on the card are lost.
 *
 * Files: no game known -> "vmu_a.bin".."vmu_j.bin" (MapleSyrup's names). A game identified by product ID (openMenu) ->
 * "VMU/<title> (<ID>)/bank<n>.bin" (vmu_names.h), found by its ID. Any other game ID -> "<8 hex of hash>.V<bank>". Each game
 * has its own ten banks, all starting as an empty, formatted VMU. (No import from the old shared hash-modulo-10 buckets: the original GameID
 * path could not have run on a console, so the only thing such an import could copy is the manual banks' saves.)
 */

#ifndef VMU_STORE_H
#define VMU_STORE_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define VMU_STORE_IMAGE_SIZE   131072
#define VMU_STORE_BLOCK_SIZE   512
#define VMU_STORE_BANKS        10
#define VMU_STORE_NAME_MAX     128     /* a full file path, e.g. "VMU/<title> (<ID>)/bank0.bin" */
#define VMU_STORE_DIR_MAX      104     /* a game's folder */
#define VMU_STORE_TITLE_MAX    64      /* bytes of game title kept for the folder name */
#define VMU_STORE_GAMEID_MAX   64      /* bytes of GameID payload kept for hashing */

/* What load() can answer. FAILED is not the same as MISSING: the bank has saves on the card that we could not read, so nothing may
 * be written to its file until it has been read. */
enum { VMU_STORE_LOAD_FAILED = -1, VMU_STORE_LOAD_MISSING = 0, VMU_STORE_LOAD_OK = 1 };

typedef struct {
    int      (*load)(uint8_t *image, const char *filename);          /* blocking SD read of the whole image: VMU_STORE_LOAD_* */
    bool     (*save)(const uint8_t *image, const char *filename);    /* blocking SD write; false = failed */
    uint32_t (*now_ms)(void);                                        /* monotonic milliseconds */
    int      (*game_default_bank)(uint32_t game_hash);               /* optional: configured starting bank for a game, or -1 */
    void     (*game_changed)(uint32_t game_hash);                    /* optional: a new game was identified (service core) */
    /* optional: the folder for a game identified by product ID (vmu_store_note_game). Called once per new game on the service
     * core, so it may use the card (find an existing folder, move old files), and again when a card arrives. Write "" to use
     * the hash-based names. */
    void     (*game_dir)(uint32_t game_hash, const char *id, const char *title, char *dir, size_t n);
    /* is there a file for this bank? VMU_STORE_LOAD_*. Needed only to find room for saves made before the card was there. */
    int      (*exists)(const char *filename);
} vmu_store_backend_t;

typedef struct {
    uint32_t flush_idle_ms;     /* default 2000 */
    uint32_t flush_max_ms;      /* default 10000 */
    uint32_t retry_backoff_ms;  /* default 5000 */
} vmu_store_policy_t;

typedef struct {
    uint8_t  bank;              /* bank now live (0-9) */
    uint32_t game_hash;         /* game now live, 0 = none identified */
    bool     sd_available;
    bool     dirty;             /* changes not yet on the card */
    bool     busy;              /* a switch or flush is in progress */
    bool     switching;
    uint8_t  next_bank;         /* target bank while switching */
    bool     sd_error;          /* the last card operation failed, or the live bank could not be read (then it isn't saved either) */
    bool     saved_known;
    uint32_t saved_at_ms;       /* when the last save completed */
    uint32_t saves, loads, failures;
    /* not from the store: filled in by vmu.c for the screens */
    bool     banks_known;       /* all ten banks have been looked at */
    uint16_t banks_used;        /* bit n: bank n holds a save */
    uint8_t  notice;            /* RX_NOTICE_* (rx_screen_draw.h) */
} vmu_store_status_t;

typedef struct vmu_store vmu_store_t;

/* The struct is public only so it can be allocated statically. Treat the fields as private. */
struct vmu_store {
    vmu_store_backend_t be;
    vmu_store_policy_t  pol;
    uint8_t *buf[2];
    uint8_t *volatile live;                 /* read by the Maple core */
    uint8_t *stage;                         /* service core only */

    /* Maple core -> service core */
    volatile uint32_t gen;                  /* seqlock: odd while a block copy is in progress */
    volatile uint32_t dirty;
    volatile uint32_t last_commit_ms;
    volatile uint32_t first_dirty_ms;
    volatile uint32_t gid_seq;              /* seqlock over the GameID mailbox */
    volatile uint32_t gid_len;
    uint8_t           gid_bytes[VMU_STORE_GAMEID_MAX];
    volatile uint32_t gid_named;            /* gid_bytes is a printable product ID (openMenu), with an optional title */
    volatile uint32_t gid_title_len;
    char              gid_title[VMU_STORE_TITLE_MAX];
    volatile uint32_t maple_running;

    /* any core -> service core */
    volatile int32_t  bank_req;             /* -1 none, else a bank */

    /* swap hand-off */
    volatile uint32_t swap_state;           /* 0 none, 1 posted, 2 done, 3 refused */
    uint8_t *volatile swap_ptr;
    volatile uint32_t swap_game;
    volatile uint32_t swap_bank;
    uint8_t *volatile retired;
    volatile uint32_t retired_dirty;
    volatile uint32_t live_game, live_bank; /* what the live image really is (written by the Maple core at swap) */

    /* service core private */
    uint32_t gid_seen_seq;
    uint32_t want_game, want_bank;
    uint32_t cur_game, cur_bank;
    uint32_t tgt_game, tgt_bank;            /* a posted switch */
    uint32_t old_game, old_bank;            /* the image being retired */
    char     want_dir[VMU_STORE_DIR_MAX];   /* each game's folder ("" = hash-based names), kept with its game number */
    char     cur_dir[VMU_STORE_DIR_MAX];
    char     tgt_dir[VMU_STORE_DIR_MAX];
    char     old_dir[VMU_STORE_DIR_MAX];
    uint32_t phase;
    uint32_t card_no;                       /* counts the cards seen: 0 = none yet, the same card coming back keeps its number */
    uint32_t cur_card, tgt_card, old_card;  /* the card each image was loaded from or belongs to, 0 = none: it exists only here */
    bool     card_arrived;                  /* a card came (back): look at the live bank and the game's folder again */
    char     want_id[VMU_STORE_GAMEID_MAX + 1], want_title[VMU_STORE_TITLE_MAX + 1];    /* for that; "" = not a named game */
    volatile uint32_t swap_reload;          /* the posted image is the same bank, read again: only wanted if nothing was written */
    bool     cur_unreadable;                /* the live bank's file exists but could not be read: never save over it */
    bool     tgt_unreadable, old_unreadable;    /* the same for a posted switch, and for the image being retired */
    bool     sd;
    bool     sd_error;
    bool     saved_known;
    uint32_t saved_at_ms;
    uint32_t backoff_until;
    uint32_t saves, loads, failures;
    bool     starting;
};

/** Set up with two 128 KiB buffers owned by the caller. The live image starts as a formatted, empty VMU (vmu_format.h). */
void vmu_store_init(vmu_store_t *s, const vmu_store_backend_t *be, const vmu_store_policy_t *pol, uint8_t *buf_a, uint8_t *buf_b);
void vmu_store_policy_default(vmu_store_policy_t *pol);

/** The image the console reads and writes. The Maple core reads this pointer to see swaps. */
static inline uint8_t *vmu_store_live(const vmu_store_t *s) { return s->live; }

/** FNV-1a, the hash the original firmware used (so per-game configuration keys keep working). */
uint32_t vmu_store_hash(const uint8_t *bytes, size_t len);

/** File name for a game/bank. */
void vmu_store_filename(uint32_t game_hash, uint8_t bank, char *out, size_t n);
/** The file a bank is saved in: "<dir>/bank<n>.bin" when the game has a folder, otherwise vmu_store_filename(). */
void vmu_store_path(const char *dir, uint32_t game_hash, uint8_t bank, char *out, size_t n);

/* ---- [core0] Maple core: never blocks, never touches the card ---- */
void vmu_store_commit_begin(vmu_store_t *s);                 /* just before a block is copied into the live image */
void vmu_store_commit_end(vmu_store_t *s);                   /* just after */
void vmu_store_note_game_id(vmu_store_t *s, const uint8_t *bytes, size_t len);
/* [core0] a game identified by a printable product ID (openMenu), with its title (may be empty) for the folder name.
 * The game number is the same hash of the ID that vmu_store_note_game_id(id) would give. */
void vmu_store_note_game(vmu_store_t *s, const uint8_t *id, size_t id_len, const char *title, size_t title_len);
/** Call between frames. Returns the new live image if a switch was applied, else NULL. Pass true while a write is part-way. */
uint8_t *vmu_store_poll_swap(vmu_store_t *s, bool write_in_progress);
void vmu_store_set_maple_running(vmu_store_t *s, bool running);

/* ---- any core ---- */
void vmu_store_request_bank(vmu_store_t *s, uint8_t bank);   /* within the current game */
void vmu_store_get_live(const vmu_store_t *s, uint32_t *game_hash, uint8_t *bank);

/* ---- [core1] service core ---- */
void vmu_store_attach_sd(vmu_store_t *s, bool available);     /* a card we have not seen before is there / there is none */
void vmu_store_card_back(vmu_store_t *s);                    /* the card that went (attach_sd(false)) is there again */
void vmu_store_service(vmu_store_t *s);                      /* at most one blocking card operation per call */
vmu_store_status_t vmu_store_status(const vmu_store_t *s);
/* [service core] the live game's folder, e.g. "VMU/Sonic Adventure (T-8101N)", or "" (no named game, or hash-based names). */
const char *vmu_store_game_dir(const vmu_store_t *s);

#endif /* VMU_STORE_H */
