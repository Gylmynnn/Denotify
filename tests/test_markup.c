#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/markup.h"
#include "core/notification.h"

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n",                     \
                    __FILE__, __LINE__, #cond);                              \
            exit(1);                                                         \
        }                                                                    \
    } while (0)

static void expect(const char *in, const char *want)
{
    char *got = markup_sanitize(in);

    CHECK(got != NULL);
    if (strcmp(got, want) != 0) {
        fprintf(stderr, "markup_sanitize(\"%s\")\n  got:  \"%s\"\n  want: \"%s\"\n",
                in ? in : "(null)", got, want);
        exit(1);
    }
    free(got);
}

static void test_plain_and_escaping(void)
{
    expect(NULL, "");
    expect("", "");
    expect("hello", "hello");
    expect("a < b & c > d", "a &lt; b &amp; c &gt; d");
    expect("&amp; &lt; &gt; &quot; &apos; &#65; &#x41;", "&amp; &lt; &gt; &quot; &apos; &#65; &#x41;");
    expect("AT&T; x&y", "AT&amp;T; x&amp;y");
    expect("a\x01\x02 b\tc\nd", "a b\tc\nd");           /* kontrol dibuang, \t dan \n tetap */
    expect("emoji \xF0\x9F\x98\x80 ok", "emoji \xF0\x9F\x98\x80 ok");
    expect("5 <3 tag", "5 &lt;3 tag");                  /* '<' tanpa tag valid */
}

static void test_allowed_tags(void)
{
    expect("<b>bold</b> text", "<b>bold</b> text");
    expect("<i>a</i><u>b</u>", "<i>a</i><u>b</u>");
    expect("<B>x</B>", "<b>x</b>");                     /* huruf besar dinormalkan */
    expect("<a href=\"http://x.y/?a=1&b=2\">link</a>", "<u>link</u>");
    expect("line1<br>line2<br/>line3", "line1\nline2\nline3");
    expect("<img src=\"x.png\" alt=\"gambar\"/>", "gambar");
    expect("<img src=\"x.png\"/>", "");
    expect("<img data-alt=\"salah\" src=\"x\" alt=\"benar\">", "benar");
    expect("<img alt=\"a<b&c\">", "a&lt;b&amp;c");       /* alt tetap aman */
}

static void test_unknown_tags_are_escaped(void)
{
    /* Client tidak boleh menyusupkan <span size=...> atau <big> ke Pango. */
    expect("<span size=\"99999\">besar</span>", "&lt;span size=\"99999\"&gt;besar&lt;/span&gt;");
    expect("<script>x</script>", "&lt;script&gt;x&lt;/script&gt;");
    expect("<b2>x</b2>", "&lt;b2&gt;x&lt;/b2&gt;");
    expect("<bold>x</bold>", "&lt;bold&gt;x&lt;/bold&gt;");
    expect("< b>x", "&lt; b&gt;x");
    expect("<b", "&lt;b");                               /* tanpa '>' */
}

static void test_balanced_output(void)
{
    expect("<b>bold", "<b>bold</b>");                    /* tidak ditutup */
    expect("x</b>y", "xy");                              /* penutup tanpa pembuka */
    expect("<b><i>x</i></b>", "<b><i>x</i></b>");
    expect("<b><i>x</b>y</i>", "<b><i>x</i></b><i>y</i>");   /* sarang silang diperbaiki */
    expect("<b><u><i>x</b>y", "<b><u><i>x</i></u></b><u><i>y</i></u>");
    expect("<b/>x", "x");

    /* terlalu dalam: tidak crash, tetap seimbang */
    char deep[512] = "";
    for (int i = 0; i < 40; i++)
        strcat(deep, "<b>");
    strcat(deep, "x");
    char *out = markup_sanitize(deep);
    CHECK(out != NULL);
    int opens = 0, closes = 0;
    for (const char *p = out; (p = strstr(p, "<b>")); p += 3)
        opens++;
    for (const char *p = out; (p = strstr(p, "</b>")); p += 4)
        closes++;
    CHECK(opens == closes && opens > 0 && opens <= 16);
    free(out);
}

static void test_notification_integration(void)
{
    Notification *n = notification_new();

    CHECK(n != NULL);
    CHECK(notification_set_text(n, "app", "", "judul <tidak diubah>",
                                "<b>penting</b> & <span>x</span>") == 0);
    CHECK(strcmp(n->summary, "judul <tidak diubah>") == 0);          /* judul teks biasa */
    CHECK(strcmp(n->body, "<b>penting</b> & <span>x</span>") == 0);  /* asli disimpan */
    CHECK(strcmp(n->body_markup, "<b>penting</b> &amp; &lt;span&gt;x&lt;/span&gt;") == 0);

    /* set_text ulang mengganti markup, tanpa bocor */
    CHECK(notification_set_text(n, "app", "", "j", "polos") == 0);
    CHECK(strcmp(n->body_markup, "polos") == 0);
    notification_destroy(n);
}

static void test_image_validation(void)
{
    static const unsigned char px[64] = { 0 };
    Notification *n = notification_new();

    CHECK(n != NULL);

    /* valid: RGBA 2x2, dan RGB dengan padding (baris terakhir tanpa padding) */
    CHECK(notification_set_image(n, 2, 2, 8, true, 8, 4, px, 16) == 0);
    CHECK(n->image && n->image->width == 2 && n->image->len == 16);
    CHECK(notification_set_image(n, 2, 2, 8, false, 8, 3, px, 14) == 0);
    CHECK(n->image->len == 14 && n->image->channels == 3);

    /* tidak valid: data lama tetap utuh */
    CHECK(notification_set_image(n, 2, 2, 8, true, 16, 4, px, 16) == -EINVAL);   /* 16 bit */
    CHECK(notification_set_image(n, 2, 2, 8, true, 8, 3, px, 16) == -EINVAL);    /* kanal != alpha */
    CHECK(notification_set_image(n, 2, 2, 7, true, 8, 4, px, 16) == -EINVAL);    /* stride < lebar */
    CHECK(notification_set_image(n, 2, 2, 8, true, 8, 4, px, 15) == -EINVAL);    /* data kurang */
    CHECK(notification_set_image(n, 0, 2, 8, true, 8, 4, px, 16) == -EINVAL);
    CHECK(notification_set_image(n, 5000, 1, 20000, true, 8, 4, px, 64) == -EINVAL);
    CHECK(notification_set_image(n, 2, 2, 8, true, 8, 4, NULL, 16) == -EINVAL);
    CHECK(n->image && n->image->channels == 3 && n->image->len == 14);

    CHECK(notification_set_image_path(n, "/tmp/x.png") == 0);
    CHECK(strcmp(n->image_path, "/tmp/x.png") == 0);
    notification_destroy(n);
}

int main(void)
{
    test_plain_and_escaping();
    test_allowed_tags();
    test_unknown_tags_are_escaped();
    test_balanced_output();
    test_notification_integration();
    test_image_validation();

    puts("markup: all tests passed");
    return 0;
}
