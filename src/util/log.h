#ifndef NOTIFD_UTIL_LOG_H
#define NOTIFD_UTIL_LOG_H

typedef enum {
    LOGLEVEL_DEBUG,
    LOGLEVEL_INFO,
    LOGLEVEL_WARN,
    LOGLEVEL_ERROR,
} LogLevel;

void log_write(LogLevel level, const char *fmt, ...)
    __attribute__((format(printf, 2, 3)));

#define log_debug(...) log_write(LOGLEVEL_DEBUG, __VA_ARGS__)
#define log_info(...)  log_write(LOGLEVEL_INFO,  __VA_ARGS__)
#define log_warn(...)  log_write(LOGLEVEL_WARN,  __VA_ARGS__)
#define log_error(...) log_write(LOGLEVEL_ERROR, __VA_ARGS__)

#endif
