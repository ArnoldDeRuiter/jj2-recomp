/* Stands in for runtime/machine.h, so its time.c and script.c compile into the hooks unchanged: guest memory is simply memory here. */
#pragma once
#include <stdint.h>
#include <stddef.h>

typedef struct { const char *script, *shot_dir, *audio_out; } Config;
extern Config g_config;
extern uint64_t g_now;
extern int g_clock_virtual;
void clock_init(void);
void clock_flip(void);
void clock_peek(void);
void clock_sleep(uint32_t ms);
uint64_t clock_read(void);
uint32_t timer_start(uint32_t ms, uint32_t proc, uint32_t user, int periodic);
int timer_stop(uint32_t id);
extern int64_t g_date_start;
void clock_date(uint16_t out[8]);
int clock_set_date(const char *date, const char *time_of_day);
void sound_run(uint64_t now);
void script_init(void);
void script_run(void);
void script_frame(void);
void machine_exit(int code);
static inline int menu_key(unsigned vk, int down) { (void)vk, (void)down; return 0; }      /* the original has no menu of extras */

#define hle_ptr(address) ((void *)(uintptr_t)(address))
#define hle_ticks_ms() ((uint32_t)(g_now / 1000u))
#define hle_block_begin() ((void)0)
#define hle_block_end() ((void)0)
void hle_call_guest(uint32_t proc, int count, const uint32_t *args);
void hle_input_key(int down, uint32_t vk, uint32_t scan);
int hle_dd_frame(const uint8_t **pixels, int *w, int *h, int *pitch, int *bits, const uint32_t **palette, unsigned *seq);
