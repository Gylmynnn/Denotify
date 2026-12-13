#include "util/deadline_timer.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/timerfd.h>
#include <unistd.h>

struct DeadlineTimer {
    int fd;
};

DeadlineTimer *deadline_timer_create(void)
{
    DeadlineTimer *t = malloc(sizeof(*t));
    if (!t)
        return NULL;

    t->fd = timerfd_create(CLOCK_MONOTONIC, TFD_CLOEXEC | TFD_NONBLOCK);
    if (t->fd < 0) {
        int err = errno;
        free(t);
        errno = err;
        return NULL;
    }
    return t;
}

void deadline_timer_destroy(DeadlineTimer *t)
{
    if (!t)
        return;

    close(t->fd);
    free(t);
}

int deadline_timer_fd(const DeadlineTimer *t)
{
    return t->fd;
}

int deadline_timer_arm(DeadlineTimer *t, uint64_t deadline_ms)
{
    struct itimerspec spec;

    memset(&spec, 0, sizeof(spec));   /* it_value nol = matikan timer */
    if (deadline_ms != 0) {
        spec.it_value.tv_sec  = (time_t)(deadline_ms / 1000);
        spec.it_value.tv_nsec = (long)(deadline_ms % 1000) * 1000000L;
    }

    if (timerfd_settime(t->fd, TFD_TIMER_ABSTIME, &spec, NULL) < 0)
        return -errno;
    return 0;
}

int deadline_timer_ack(DeadlineTimer *t)
{
    uint64_t expirations;

    if (read(t->fd, &expirations, sizeof(expirations)) < 0 && errno != EAGAIN)
        return -errno;
    return 0;
}
