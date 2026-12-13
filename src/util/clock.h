#ifndef NOTIFD_UTIL_CLOCK_H
#define NOTIFD_UTIL_CLOCK_H

#include <stdint.h>

/* Waktu monotonic dalam milidetik (CLOCK_MONOTONIC), selalu > 0. */
uint64_t clock_now_ms(void);

#endif
