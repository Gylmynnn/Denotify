#ifndef NOTIFD_CORE_MARKUP_H
#define NOTIFD_CORE_MARKUP_H

/*
 * Mengubah isi notifikasi dari client menjadi markup Pango yang aman:
 *   - <b>, <i>, <u> dipertahankan; <a href> menjadi <u> (link belum bisa diklik);
 *   - <img alt="..."> menjadi teks alt-nya; <br> menjadi baris baru;
 *   - tag lain (mis. <span ...>) di-escape sebagai teks biasa, jadi client tidak
 *     bisa mengubah ukuran/warna/font lewat markup;
 *   - '&' liar di-escape, entitas valid dipertahankan;
 *   - tag dijamin seimbang dan bersarang benar.
 * Mengembalikan string baru (free()), atau NULL jika kehabisan memori. NULL -> "".
 */
char *markup_sanitize(const char *text);

#endif
