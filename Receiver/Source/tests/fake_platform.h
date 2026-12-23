#ifndef FAKE_PLATFORM_H
#define FAKE_PLATFORM_H
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define FP_TX_CAP 8192
extern uint8_t  fp_tx[FP_TX_CAP];
extern size_t   fp_tx_n;
extern uint64_t fp_now_us;             /* the clock */
extern int      fp_sd_loads, fp_sd_saves, fp_sd_creates;
extern int      fp_oled_calls;
extern uint8_t  fp_oled_last[192];
extern uint8_t  fp_panel[1024];        /* what oled_write_span() has written */
extern long     fp_oled_span_bytes;
extern int      fp_tx_on_rx_block;     /* TX data pushed to the RX state machine's block: must stay 0 */

void fp_reset(void);
void fp_set_rx_words(const uint32_t *words, size_t n);

typedef struct { char name[128]; uint8_t *data; } fp_file_t;
fp_file_t *fp_find_file(const char *name);
void fp_put_file(const char *name, uint8_t (*fill)(int block));
void fp_clear_files(void);
bool fp_dir_exists(const char *dir);
extern int fp_sd_renames;
extern char fp_recent[8][40]; extern int fp_recent_n;     /* what games_note() was given */
void fp_card(bool in, bool another);      /* take the card out, or put it (or another one) in, while running */
extern bool fp_sd_unreadable;            /* the files are there but the card won't read them */
extern int fp_flash_core_inits;
extern char fp_log_text[65536];
extern size_t fp_log_len;
extern int fp_log_restarts;

#endif
