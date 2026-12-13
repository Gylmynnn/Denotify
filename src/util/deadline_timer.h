#ifndef NOTIFD_UTIL_DEADLINE_TIMER_H
#define NOTIFD_UTIL_DEADLINE_TIMER_H

#include <stdint.h>

/*
 * Satu timer one-shot berbasis timerfd, diatur ke waktu ABSOLUT
 * (CLOCK_MONOTONIC, sama dengan clock_now_ms()). Fd-nya masuk ke poll().
 */
typedef struct DeadlineTimer DeadlineTimer;

DeadlineTimer *deadline_timer_create(void);
void           deadline_timer_destroy(DeadlineTimer *t);

int deadline_timer_fd(const DeadlineTimer *t);

/* deadline_ms == 0 mematikan timer. Mengembalikan 0 atau -errno. */
int deadline_timer_arm(DeadlineTimer *t, uint64_t deadline_ms);

/* Habiskan event agar fd tidak terus "readable". Mengembalikan 0 atau -errno. */
int deadline_timer_ack(DeadlineTimer *t);

#endif
