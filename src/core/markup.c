#include "core/markup.h"

#include <ctype.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define MAX_DEPTH 16

typedef enum { TAG_B, TAG_I, TAG_U, TAG_A } TagKind;

typedef struct {
    char   *buf;
    size_t  len, cap;
    bool    oom;
    TagKind stack[MAX_DEPTH];
    size_t  depth;
} Out;

static void put(Out *o, const char *s, size_t n)
{
    if (o->oom)
        return;

    if (o->len + n + 1 > o->cap) {
        size_t cap = o->cap ? o->cap : 64;
        while (cap < o->len + n + 1)
            cap *= 2;

        char *grown = realloc(o->buf, cap);
        if (!grown) {
            o->oom = true;
            return;
        }
        o->buf = grown;
        o->cap = cap;
    }
    memcpy(o->buf + o->len, s, n);
    o->len += n;
    o->buf[o->len] = '\0';
}

static void put_str(Out *o, const char *s)
{
    put(o, s, strlen(s));
}

/* <a> dirender sebagai <u>. */
static const char *tag_name(TagKind k)
{
    return k == TAG_B ? "b" : k == TAG_I ? "i" : "u";
}

static void emit_open(Out *o, TagKind k)
{
    put_str(o, "<");
    put_str(o, tag_name(k));
    put_str(o, ">");
}

static void emit_close(Out *o, TagKind k)
{
    put_str(o, "</");
    put_str(o, tag_name(k));
    put_str(o, ">");
}

static void open_tag(Out *o, TagKind k)
{
    if (o->depth >= MAX_DEPTH)
        return;                       /* terlalu dalam: tag diabaikan, teks tetap tampil */

    o->stack[o->depth++] = k;
    emit_open(o, k);
}

/* Menutup tag k; tag yang bersarang di dalamnya ditutup dulu lalu dibuka lagi. */
static void close_tag(Out *o, TagKind k)
{
    size_t j = o->depth;

    while (j > 0 && o->stack[j - 1] != k)
        j--;
    if (j == 0)
        return;                       /* tidak ada pembukanya: buang */
    j--;                              /* indeks pembuka */

    TagKind reopen[MAX_DEPTH];
    size_t n_reopen = 0;

    while (o->depth > j + 1) {
        TagKind top = o->stack[--o->depth];

        emit_close(o, top);
        reopen[n_reopen++] = top;
    }
    o->depth--;
    emit_close(o, k);

    while (n_reopen > 0) {            /* buka lagi sesuai urutan semula */
        TagKind t = reopen[--n_reopen];

        o->stack[o->depth++] = t;
        emit_open(o, t);
    }
}

/* Panjang entitas XML valid yang diawali '&' pada s (termasuk ';'), atau 0. */
static size_t entity_len(const char *s)
{
    static const char *const named[] = { "&amp;", "&lt;", "&gt;", "&quot;", "&apos;" };

    for (size_t i = 0; i < sizeof(named) / sizeof(named[0]); i++) {
        const size_t n = strlen(named[i]);

        if (strncmp(s, named[i], n) == 0)
            return n;
    }

    if (s[1] == '#') {
        size_t i = 2;
        bool hex = false;

        if (s[i] == 'x' || s[i] == 'X') {
            hex = true;
            i++;
        }
        const size_t start = i;
        while (hex ? isxdigit((unsigned char)s[i]) : isdigit((unsigned char)s[i]))
            i++;
        if (i > start && i - start <= 7 && s[i] == ';')
            return i + 1;
    }
    return 0;
}

/* Teks biasa yang aman untuk markup; '<' di sini selalu di-escape. */
static void put_plain(Out *o, const char *s, const char *end)
{
    for (const char *c = s; c < end; c++) {
        const unsigned char u = (unsigned char)*c;

        if (u == '&') {
            const size_t n = entity_len(c);

            if (n && c + n <= end) {
                put(o, c, n);
                c += n - 1;
            } else {
                put_str(o, "&amp;");
            }
        } else if (u == '<') {
            put_str(o, "&lt;");
        } else if (u == '>') {
            put_str(o, "&gt;");
        } else if (u >= 0x20 || u == '\n' || u == '\t') {
            put(o, c, 1);
        }                             /* karakter kontrol lain dibuang */
    }
}

/* <img ... alt="teks" ...>: tulis teks alt-nya (bila ada). */
static void put_img_alt(Out *o, const char *attrs, const char *end)
{
    for (const char *p = attrs; p + 5 < end; p++) {
        if (strncasecmp(p, "alt=", 4) != 0)
            continue;
        if (p > attrs && !isspace((unsigned char)p[-1]))
            continue;                 /* bukan awal atribut, mis. "data-alt=" */

        const char q = p[4];
        if (q != '"' && q != '\'')
            return;

        const char *v = p + 5;
        const char *e = memchr(v, q, (size_t)(end - v));
        if (e)
            put_plain(o, v, e);
        return;
    }
}

/*
 * s menunjuk '<'. Mengembalikan jumlah byte yang dikonsumsi bila itu tag yang
 * dikenali (dan sudah diproses), atau 0 bila bukan: pemanggil lalu meng-escape '<'.
 */
static size_t handle_tag(Out *o, const char *s)
{
    const char *end = strchr(s, '>');
    if (!end)
        return 0;

    const char *p = s + 1;
    bool closing = false;

    if (*p == '/') {
        closing = true;
        p++;
    }

    char name[8];
    size_t n = 0;
    while (p < end && isalnum((unsigned char)*p)) {
        if (n < sizeof(name) - 1)
            name[n] = (char)tolower((unsigned char)*p);
        n++;
        p++;
    }
    if (n == 0 || n >= sizeof(name))
        return 0;
    name[n] = '\0';

    if (p < end && !isspace((unsigned char)*p) && *p != '/')
        return 0;                     /* mis. "<b2>" atau "<a-b>" */

    const size_t used = (size_t)(end - s) + 1;
    const bool self_close = end > s + 1 && end[-1] == '/';
    TagKind kind;

    if (!strcmp(name, "b"))        kind = TAG_B;
    else if (!strcmp(name, "i"))   kind = TAG_I;
    else if (!strcmp(name, "u"))   kind = TAG_U;
    else if (!strcmp(name, "a"))   kind = TAG_A;
    else if (!strcmp(name, "br")) {
        if (!closing)
            put_str(o, "\n");
        return used;
    } else if (!strcmp(name, "img")) {
        if (!closing)
            put_img_alt(o, p, end);
        return used;
    } else {
        return 0;
    }

    if (self_close)
        return used;                  /* "<b/>" tidak bermakna */
    if (closing)
        close_tag(o, kind);
    else
        open_tag(o, kind);
    return used;
}

char *markup_sanitize(const char *text)
{
    Out o = { 0 };

    if (!text)
        text = "";

    for (size_t i = 0; text[i];) {
        if (text[i] == '<') {
            const size_t used = handle_tag(&o, text + i);

            if (used) {
                i += used;
            } else {
                put_str(&o, "&lt;");
                i++;
            }
        } else {
            const char *start = text + i;
            const char *end = start + 1;

            /* satu karakter (atau entitas) per putaran */
            if (*start == '&') {
                const size_t n = entity_len(start);
                if (n)
                    end = start + n;
            }
            put_plain(&o, start, end);
            i += (size_t)(end - start);
        }
    }

    while (o.depth > 0)
        emit_close(&o, o.stack[--o.depth]);

    if (o.oom) {
        free(o.buf);
        return NULL;
    }
    return o.buf ? o.buf : strdup("");
}
