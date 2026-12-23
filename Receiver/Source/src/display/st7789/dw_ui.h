/**
 * dw_ui.h
 *
 * Dreamwave TFT user interface: 320x240 landscape (the Design mockup), or 240x320 portrait (dw_ui_set_portrait). Pure C on top of gfx.h, so it
 * runs unchanged on a PC (tests, screenshots) and on the Pico.
 *
 * Usage:
 *     dw_ui_t ui;
 *     dw_ui_init(&ui, &sink);                 // sink = where finished rectangles go (the panel driver)
 *     ui.state.status.bt = UI_BT_CONNECTED;   // update state whenever data changes (any time, any core0 code)
 *     dw_ui_task(&ui, now_ms, 2);             // redraws at most 2 changed widgets per call
 *
 * Only widgets whose inputs changed are redrawn, and only that rectangle is sent to the panel.
 */

#ifndef DW_UI_HEADER_INCLUDED
#define DW_UI_HEADER_INCLUDED

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define DW_UI_W            320
#define DW_UI_H            240
#define DW_UI_VMU_BYTES    192     /* 48x32, 1 bpp, 6 bytes per row, MSB = leftmost pixel */
#define DW_UI_BANKS        10
#define DW_UI_SCRATCH_PX   14400   /* largest widget rectangle, in pixels */

typedef enum { UI_BT_DISCONNECTED = 0, UI_BT_RECONNECTING, UI_BT_PAIRING, UI_BT_CONNECTED } ui_bt_t;
typedef enum { UI_DEV_EMPTY = 0, UI_DEV_SEARCHING, UI_DEV_CONTROLLER, UI_DEV_VMU, UI_DEV_RUMBLE } ui_dev_t;
typedef enum { UI_SD_UNKNOWN = 0, UI_SD_OK, UI_SD_NO_CARD, UI_SD_ERROR } ui_sd_card_t;
typedef enum { UI_SAVE_UNKNOWN = 0, UI_SAVE_SAFE, UI_SAVE_WRITING, UI_SAVE_NOT_STORED } ui_save_t;

typedef struct {
    ui_bt_t  bt;
    uint8_t  reconnect_attempt;     /* 0 = unknown / not shown */
    char     host[16];              /* connected host name, "" if unknown */
    char     detail[24];            /* optional: replaces the text after the state name ("" = the default for the state) */
    char     name[12];              /* optional: replaces the state name itself, e.g. "GAUGE" for a wiring message */
    bool     battery_known;
    uint8_t  battery_pct;           /* 0..100 */
    bool     charging;
} ui_status_t;

typedef struct {
    bool     valid;                 /* false until the receiver has told us about the game */
    bool     title_known;
    char     title[48];
    char     game_id[16];
    uint8_t  bank;                  /* active bank, 0-based */
    uint16_t banks_used;            /* bit n set = bank n contains data */
    bool     switching;             /* a bank switch is in progress */
    uint8_t  next_bank;             /* target bank while switching, 0-based */
} ui_game_t;

typedef struct {
    bool     valid;                 /* false = show a blank screen */
    uint8_t  bits[DW_UI_VMU_BYTES];
} ui_vmu_t;

typedef struct {
    ui_dev_t main_dev;              /* controller port on the controller-side Maple bus */
    ui_dev_t slot1;
    ui_dev_t slot2;
} ui_maple_t;

typedef struct {
    int16_t  latency_ms;            /* < 0 = unknown */
    int16_t  reports_per_s;         /* < 0 = unknown */
    char     label[16];             /* optional heading ("" = "Receiver link") */
    bool     show_pad_battery;      /* a third row: the controller's battery (the mirror) */
    int16_t  pad_battery_pct;       /* 0..100, < 0 = unknown */
} ui_link_t;

typedef struct {
    ui_sd_card_t card;
    uint32_t     free_mb;
    bool         reading;           /* activity indicators */
    bool         writing;
    ui_save_t    save;
    uint8_t      save_bank;         /* bank being saved, 0-based */
    uint8_t      save_pct;          /* 1..100 while writing, 0 = progress not known */
    bool         saved_known;
    uint32_t     saved_at_ms;       /* controller-side time of the last completed save */
} ui_sd_t;

/* The controller state the receiver is sending the Dreamcast, for the controller view (the mirror). Bits as the Maple
 * controller's (and the link's DW_LINK_BTN_*), but 1 = held. */
#define UI_PAD_C      (1u << 0)
#define UI_PAD_B      (1u << 1)
#define UI_PAD_A      (1u << 2)
#define UI_PAD_START  (1u << 3)
#define UI_PAD_UP     (1u << 4)
#define UI_PAD_DOWN   (1u << 5)
#define UI_PAD_LEFT   (1u << 6)
#define UI_PAD_RIGHT  (1u << 7)
#define UI_PAD_Z      (1u << 8)
#define UI_PAD_Y      (1u << 9)
#define UI_PAD_X      (1u << 10)

typedef struct {
    bool     valid;                 /* false until the first state arrives: "waiting for the receiver" */
    uint16_t held;                  /* UI_PAD_* */
    uint8_t  lt, rt;                /* triggers, 0 released .. 255 full */
    uint8_t  jx, jy, j2x, j2y;      /* sticks, 128 = centre, 0 = left / up */
} ui_pad_t;

typedef struct {
    ui_status_t status;
    ui_game_t   game;
    ui_vmu_t    vmu;
    ui_maple_t  maple;
    ui_link_t   link;
    ui_sd_t     sd;
    ui_pad_t    pad;                /* the controller view only */
} dw_ui_state_t;

/** Where finished rectangles go. */
typedef struct {
    /** Return a scratch buffer of at least n_px pixels; wait first if the panel is still using it. */
    uint16_t *(*acquire)(void *ctx, size_t n_px);
    /** Send the w*h RGB565 pixels (native byte order) to screen rect (x,y,w,h). Ownership of px passes to the sink. */
    void (*flush)(void *ctx, int x, int y, int w, int h, uint16_t *px);
    void *ctx;
} dw_ui_sink_t;

#define DW_UI_WIDGETS 10     /* the most widgets either layout has */

typedef struct {
    dw_ui_state_t state;            /* write here */
    dw_ui_sink_t  sink;
    uint32_t      sig[DW_UI_WIDGETS];       /* each widget's signature when it was last drawn */
    bool          drawn[DW_UI_WIDGETS];     /* it has been drawn since the last dw_ui_invalidate() */
    bool          chrome_drawn;             /* so has the background between the widgets */
    bool          portrait;         /* 240x320 layout (dw_ui_set_portrait); default 320x240 */
    bool          controller_view;  /* the controller view in place of the main screen (dw_ui_set_controller_view) */
} dw_ui_t;

void dw_ui_init(dw_ui_t *ui, const dw_ui_sink_t *sink);

/** Use the 240x320 portrait layout (true) or the 320x240 landscape one (false, the default). Redraws everything. */
void dw_ui_set_portrait(dw_ui_t *ui, bool portrait);

/** Show the controller view (true) or the main screen (false). Redraws everything. The status bar stays. */
void dw_ui_set_controller_view(dw_ui_t *ui, bool on);

/** Force everything to be redrawn on the next task. */
void dw_ui_invalidate(dw_ui_t *ui);

/**
 * Redraw widgets whose inputs changed, at most `max_widgets` per call (0 = no limit). Returns how many were
 * redrawn. Call it regularly from the main loop; it also advances time-based parts (blinking, "saved Ns ago").
 */
int dw_ui_task(dw_ui_t *ui, uint32_t now_ms, int max_widgets);

#endif /* DW_UI_HEADER_INCLUDED */
