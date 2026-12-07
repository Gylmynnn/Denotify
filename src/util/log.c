#include "util/log.h"

#include <stdarg.h>
#include <stdio.h>

static const char *const level_names[] = {
    [LOGLEVEL_DEBUG] = "DEBUG",
    [LOGLEVEL_INFO]  = "INFO",
    [LOGLEVEL_WARN]  = "WARN",
    [LOGLEVEL_ERROR] = "ERROR",
};

void log_write(LogLevel level, const char *fmt, ...)
{
    va_list ap;

    fprintf(stderr, "[%s] ", level_names[level]);

    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);

    fputc('\n', stderr);
}
