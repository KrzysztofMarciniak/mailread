/* decode.c - base64, quoted-printable, RFC 2047 header decoding. */
#include <stdlib.h>
#include <string.h>

#include "mr.h"

static int b64val(int c) {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+') return 62;
        if (c == '/') return 63;
        return -1;
}

static int hexv(int c) {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
}

/* out must hold at least n bytes */
size_t b64dec(const char* in, size_t n, char* out) {
        unsigned long acc = 0;
        int bits          = 0, v;
        size_t i, o = 0;

        for (i = 0; i < n; i++) {
                v = b64val((unsigned char)in[i]);
                if (v < 0) continue;
                acc = ((acc << 6) | (unsigned long)v) & 0xFFFFFFUL;
                bits += 6;
                if (bits >= 8) {
                        bits -= 8;
                        out[o++] = (char)((acc >> bits) & 0xFF);
                }
        }
        return o;
}

/* out must hold at least n bytes; hdr: '_' means space (RFC 2047) */
size_t qpdec(const char* in, size_t n, char* out, int hdr) {
        size_t i = 0, o = 0;
        char c;

        while (i < n) {
                c = in[i];
                if (c == '=') {
                        if (i + 1 < n && in[i + 1] == '\n') {
                                i += 2;
                                continue;
                        }
                        if (i + 2 < n && in[i + 1] == '\r' &&
                            in[i + 2] == '\n') {
                                i += 3;
                                continue;
                        }
                        if (i + 2 < n && hexv(in[i + 1]) >= 0 &&
                            hexv(in[i + 2]) >= 0) {
                                out[o++] = (char)(hexv(in[i + 1]) * 16 +
                                                  hexv(in[i + 2]));
                                i += 3;
                                continue;
                        }
                }
                if (hdr && c == '_') c = ' ';
                out[o++] = c;
                i++;
        }
        return o;
}

/* RFC 2047 header decoding; charset is ignored, output assumed UTF-8 */
void dec_hdr(const char* in, char* out, size_t max) {
        size_t o      = 0, n, m, k;
        const char *p = in, *q1, *q2, *end, *r;
        char enc, *tmp;
        int lastenc = 0;

        while (*p && o + 1 < max) {
                if (p[0] == '=' && p[1] == '?') {
                        q1 = strchr(p + 2, '?');
                        if (q1 && q1[1] && q1[2] == '?') {
                                enc = q1[1];
                                q2  = q1 + 3;
                                end = strstr(q2, "?=");
                                if (end && (enc == 'B' || enc == 'b' ||
                                            enc == 'Q' || enc == 'q')) {
                                        n   = (size_t)(end - q2);
                                        tmp = malloc(n + 1);
                                        if (tmp) {
                                                if (enc == 'B' || enc == 'b')
                                                        m = b64dec(q2, n, tmp);
                                                else
                                                        m = qpdec(q2, n, tmp,
                                                                  1);
                                                for (k = 0;
                                                     k < m && o + 1 < max; k++)
                                                        out[o++] = tmp[k];
                                                free(tmp);
                                        }
                                        p       = end + 2;
                                        lastenc = 1;
                                        continue;
                                }
                        }
                }
                if (lastenc && (*p == ' ' || *p == '\t')) {
                        r = p;
                        while (*r == ' ' || *r == '\t') r++;
                        if (r[0] == '=' && r[1] == '?') {
                                p = r;
                                continue;
                        }
                }
                lastenc  = 0;
                out[o++] = *p++;
        }
        out[o] = '\0';
}
