/* Win32 native UTF-16LE and codepage -> UTF-8 transcoding for embedded libxls (zero libiconv).
 * Isolated in its own translation unit so <windows.h> DWORD does not collide with libxls xlstypes.h. */
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

static char *xls_win_wide_to_utf8(const wchar_t *wide, int wlen)
{
    int utf8_len;
    char *out;

    if (!wide || wlen <= 0) {
        return (char *)calloc(1, 1);
    }

    utf8_len = WideCharToMultiByte(CP_UTF8, 0, wide, wlen, NULL, 0, NULL, NULL);
    if (utf8_len <= 0) {
        return NULL;
    }

    out = (char *)malloc((size_t)utf8_len + 1);
    if (!out) {
        return NULL;
    }

    if (WideCharToMultiByte(CP_UTF8, 0, wide, wlen, out, utf8_len, NULL, NULL) <= 0) {
        free(out);
        return NULL;
    }
    out[utf8_len] = '\0';
    return out;
}

char *xls_win_utf16_to_utf8(const char *s, size_t len)
{
    size_t units;
    size_t actual = 0;
    wchar_t stack_buf[128];
    wchar_t *wide = stack_buf;
    char *out = NULL;

    if (!s || len < 2) {
        return (char *)calloc(1, 1);
    }

    units = len / 2;
    if (units > (size_t)INT_MAX) {
        return NULL;
    }

    if (units > sizeof(stack_buf) / sizeof(stack_buf[0])) {
        wide = (wchar_t *)malloc(units * sizeof(wchar_t));
        if (!wide) {
            return NULL;
        }
    }

    for (size_t i = 0; i < units; ++i) {
        wchar_t ch = (wchar_t)((unsigned char)s[2 * i]
            | ((unsigned int)(unsigned char)s[2 * i + 1] << 8));
        if (ch == 0) {
            break;
        }
        wide[actual++] = ch;
    }

    out = xls_win_wide_to_utf8(wide, (int)actual);
    if (wide != stack_buf) {
        free(wide);
    }
    return out;
}

static UINT xls_win_resolve_codepage(unsigned int codepage)
{
    UINT cp;
    if (codepage == 0 || codepage == 1200 || codepage == 32769) {
        cp = 1252;
    } else if (codepage == 32768) {
        cp = 10000;
    } else if (codepage == 65001) {
        return CP_UTF8;
    } else {
        cp = (UINT)codepage;
    }
    if (!IsValidCodePage(cp)) {
        cp = 1252;
    }
    return cp;
}

char *xls_win_codepage_to_utf8(const char *s, size_t len, unsigned int codepage)
{
    UINT cp;
    int wlen;
    wchar_t *wide;
    char *out;

    if (!s || len == 0) {
        return (char *)calloc(1, 1);
    }
    if (len > (size_t)INT_MAX) {
        return NULL;
    }

    cp = xls_win_resolve_codepage(codepage);
    if (cp == CP_UTF8) {
        out = (char *)malloc(len + 1);
        if (!out) {
            return NULL;
        }
        memcpy(out, s, len);
        out[len] = '\0';
        return out;
    }

    wlen = MultiByteToWideChar(cp, 0, s, (int)len, NULL, 0);
    if (wlen <= 0 && cp != 1252) {
        cp = 1252;
        wlen = MultiByteToWideChar(cp, 0, s, (int)len, NULL, 0);
    }
    if (wlen <= 0) {
        return NULL;
    }

    wide = (wchar_t *)malloc((size_t)wlen * sizeof(wchar_t));
    if (!wide) {
        return NULL;
    }

    if (MultiByteToWideChar(cp, 0, s, (int)len, wide, wlen) <= 0) {
        free(wide);
        return NULL;
    }

    out = xls_win_wide_to_utf8(wide, wlen);
    free(wide);
    return out;
}
#endif
