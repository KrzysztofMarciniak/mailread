/* mbox.c - load mbox, index messages, parse headers. */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mr.h"

char* buf;
size_t buflen;
size_t *mstart, *mend;
int nmsg;

void die(const char* m) {
        fprintf(stderr, "mr: %s\n", m);
        exit(1);
}

int lc(int c) { return tolower((unsigned char)c); }

int ci_ncmp(const char* a, const char* b, size_t n) {
        size_t i;
        int x, y;
        for (i = 0; i < n; i++) {
                x = lc(a[i]);
                y = lc(b[i]);
                if (x != y) return x - y;
                if (!x) return 0;
        }
        return 0;
}

void load(const char* path) {
        FILE* f = fopen(path, "rb");
        long n;
        if (!f) die("cannot open mbox");
        fseek(f, 0, SEEK_END);
        n = ftell(f);
        rewind(f);
        if (n < 0) die("cannot read mbox");
        buf = malloc((size_t)n + 1);
        if (!buf) die("out of memory");
        buflen      = fread(buf, 1, (size_t)n, f);
        buf[buflen] = '\0';
        fclose(f);
}

/* a message starts at a "From " line at file start or after a blank line */
void index_msgs(void) {
        size_t i = 0, e, cap = 64;
        int prevblank = 1;

        mstart = malloc(cap * sizeof *mstart);
        mend   = malloc(cap * sizeof *mend);
        if (!mstart || !mend) die("out of memory");
        nmsg = 0;
        while (i < buflen) {
                e = i;
                while (e < buflen && buf[e] != '\n') e++;
                if (prevblank && e - i >= 5 &&
                    memcmp(buf + i, "From ", 5) == 0) {
                        if ((size_t)nmsg == cap) {
                                cap *= 2;
                                mstart = realloc(mstart, cap * sizeof *mstart);
                                mend   = realloc(mend, cap * sizeof *mend);
                                if (!mstart || !mend) die("out of memory");
                        }
                        if (nmsg > 0) mend[nmsg - 1] = i;
                        mstart[nmsg++] = i;
                }
                prevblank = (e == i || (e - i == 1 && buf[i] == '\r'));
                i         = (e < buflen) ? e + 1 : e;
        }
        if (nmsg > 0) mend[nmsg - 1] = buflen;
}

/* offset of first header line (after the "From " line) */
size_t hdr_start(int n) {
        size_t i = mstart[n - 1];
        while (i < mend[n - 1] && buf[i] != '\n') i++;
        return (i < mend[n - 1]) ? i + 1 : i;
}

/* split [s,e) into headers and body; returns body start, sets *hend */
size_t split(size_t s, size_t e, size_t* hend) {
        size_t i = s, l;
        while (i < e) {
                l = i;
                while (i < e && buf[i] != '\n') i++;
                if (i == l || (i - l == 1 && buf[l] == '\r')) {
                        *hend = l;
                        return (i < e) ? i + 1 : e;
                }
                if (i < e) i++;
        }
        *hend = e;
        return e;
}

/* unfolded value of header `name` in [s,he); returns 1 if found */
int get_header(size_t s, size_t he, const char* name, char* out, size_t max) {
        size_t i = s, l, e, k, o = 0, nl = strlen(name);
        int found = 0;

        out[0] = '\0';
        while (i < he) {
                l = i;
                while (i < he && buf[i] != '\n') i++;
                e = i;
                if (i < he) i++;
                if (e > l && buf[e - 1] == '\r') e--;
                if (found) {
                        if (l < e && (buf[l] == ' ' || buf[l] == '\t')) {
                                if (o + 1 < max) out[o++] = ' ';
                                while (l < e &&
                                       (buf[l] == ' ' || buf[l] == '\t'))
                                        l++;
                                while (l < e && o + 1 < max)
                                        out[o++] = buf[l++];
                                continue;
                        }
                        break;
                }
                if (e - l > nl && buf[l + nl] == ':') {
                        for (k = 0; k < nl && lc(buf[l + k]) == lc(name[k]);
                             k++);
                        if (k == nl) {
                                found = 1;
                                l += nl + 1;
                                while (l < e &&
                                       (buf[l] == ' ' || buf[l] == '\t'))
                                        l++;
                                while (l < e && o + 1 < max)
                                        out[o++] = buf[l++];
                        }
                }
        }
        out[o] = '\0';
        return found;
}

/* parameter (boundary, filename, ...) from a header value */
int get_param(const char* v, const char* name, char* out, size_t max) {
        size_t nl = strlen(name), o = 0;
        const char* p = v;

        out[0] = '\0';
        for (; *p; p++) {
                if ((p == v || p[-1] == ';' || p[-1] == ' ' || p[-1] == '\t') &&
                    ci_ncmp(p, name, nl) == 0 && p[nl] == '=') {
                        p += nl + 1;
                        if (*p == '"') {
                                p++;
                                while (*p && *p != '"' && o + 1 < max)
                                        out[o++] = *p++;
                        } else {
                                while (*p && *p != ';' && *p != ' ' &&
                                       *p != '\t' && o + 1 < max)
                                        out[o++] = *p++;
                        }
                        out[o] = '\0';
                        return 1;
                }
        }
        return 0;
}
