/*
 * mr - mailread: plain terminal mbox reader. ISO C89.
 *
 *   mr [-f mbox] ls | l [n]   list up to 50 messages starting at n
 *   mr [-f mbox] r <n>        read message n
 *   mr [-f mbox] n            read next message
 *   mr [-f mbox] p            read previous message
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HBUF 2048
#define PBUF 1024
#define PAGE 50
#define MAXATT 32
#define MAXDEPTH 8

static char* buf;
static size_t buflen;
static size_t *mstart, *mend;
static int nmsg;
static char attn[MAXATT][128];
static int natt, ntext;

static void die(const char* m) {
        fprintf(stderr, "mr: %s\n", m);
        exit(1);
}

static int lc(int c) { return tolower((unsigned char)c); }

static int ci_ncmp(const char* a, const char* b, size_t n) {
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

/* ---------- state ---------- */

static const char* statepath(void) {
        static char p[PBUF];
        const char* h = getenv("HOME");
        if (!h || strlen(h) + 12 >= sizeof p) return ".mr_state";
        strcpy(p, h);
        strcat(p, "/.mr_state");
        return p;
}

static int get_cur(void) {
        FILE* f = fopen(statepath(), "r");
        int n   = 0;
        if (f) {
                if (fscanf(f, "%d", &n) != 1) n = 0;
                fclose(f);
        }
        return n;
}

static void set_cur(int n) {
        FILE* f = fopen(statepath(), "w");
        if (f) {
                fprintf(f, "%d\n", n);
                fclose(f);
        }
}

/* ---------- mbox loading / indexing ---------- */

static void load(const char* path) {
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

static void index_msgs(void) {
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
static size_t hdr_start(int n) {
        size_t i = mstart[n - 1];
        while (i < mend[n - 1] && buf[i] != '\n') i++;
        return (i < mend[n - 1]) ? i + 1 : i;
}

/* split [s,e) into headers and body; returns body start, sets *hend */
static size_t split(size_t s, size_t e, size_t* hend) {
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

/* ---------- headers ---------- */

/* unfolded value of header `name` in [s,he); returns 1 if found */
static int get_header(size_t s, size_t he, const char* name, char* out,
                      size_t max) {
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
static int get_param(const char* v, const char* name, char* out, size_t max) {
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

/* ---------- decoders ---------- */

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
static size_t b64dec(const char* in, size_t n, char* out) {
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
static size_t qpdec(const char* in, size_t n, char* out, int hdr) {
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
static void dec_hdr(const char* in, char* out, size_t max) {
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

/* ---------- MIME walking ---------- */

static void do_part(size_t s, size_t e, int depth);

static void emit(const char* p, size_t n) {
        size_t i;
        for (i = 0; i < n; i++)
                if (p[i] != '\r') putchar(p[i]);
}

static void do_multi(size_t s, size_t e, const char* bnd, int depth) {
        size_t bl = strlen(bnd), i = s, l, le, pe, pstart = 0;
        int inpart = 0, closing;

        while (i < e) {
                l = i;
                while (i < e && buf[i] != '\n') i++;
                le = i;
                if (i < e) i++;
                if (le - l >= bl + 2 && buf[l] == '-' && buf[l + 1] == '-' &&
                    memcmp(buf + l + 2, bnd, bl) == 0) {
                        closing = (le - l >= bl + 4 && buf[l + bl + 2] == '-' &&
                                   buf[l + bl + 3] == '-');
                        if (inpart) {
                                pe = l;
                                if (pe > pstart && buf[pe - 1] == '\n') pe--;
                                if (pe > pstart && buf[pe - 1] == '\r') pe--;
                                do_part(pstart, pe, depth + 1);
                        }
                        if (closing) return;
                        pstart = i;
                        inpart = 1;
                }
        }
        if (inpart) do_part(pstart, e, depth + 1);
}

static void do_part(size_t s, size_t e, int depth) {
        size_t he, bs, n, m;
        char ct[PBUF], cd[PBUF], cte[128], bnd[256], fn[256], *tmp;
        int hasfn;

        bs = split(s, e, &he);
        get_header(s, he, "Content-Type", ct, sizeof ct);
        get_header(s, he, "Content-Transfer-Encoding", cte, sizeof cte);
        get_header(s, he, "Content-Disposition", cd, sizeof cd);
        if (!ct[0]) strcpy(ct, "text/plain");

        if (ci_ncmp(ct, "multipart/", 10) == 0) {
                if (depth < MAXDEPTH &&
                    get_param(ct, "boundary", bnd, sizeof bnd))
                        do_multi(bs, e, bnd, depth);
                return;
        }
        hasfn = get_param(cd, "filename", fn, sizeof fn) ||
                get_param(ct, "name", fn, sizeof fn);
        if (hasfn) {
                if (natt < MAXATT) {
                        dec_hdr(fn, attn[natt], sizeof attn[0]);
                        natt++;
                }
                return;
        }
        if (ci_ncmp(ct, "text/plain", 10) != 0) return;

        n   = e - bs;
        tmp = malloc(n + 1);
        if (!tmp) return;
        if (ci_ncmp(cte, "base64", 6) == 0)
                m = b64dec(buf + bs, n, tmp);
        else if (ci_ncmp(cte, "quoted-printable", 16) == 0)
                m = qpdec(buf + bs, n, tmp, 0);
        else {
                memcpy(tmp, buf + bs, n);
                m = n;
        }
        if (ntext > 0) putchar('\n');
        emit(tmp, m);
        if (m && tmp[m - 1] != '\n') putchar('\n');
        free(tmp);
        ntext++;
}

/* ---------- commands ---------- */

static void show(int n) {
        static const char* names[] = {"From", "To", "Cc", "Date", "Subject"};
        char h[HBUF], d[HBUF];
        size_t s, he;
        int k;

        if (nmsg == 0) die("mailbox is empty");
        if (n < 1 || n > nmsg) {
                fprintf(stderr, "mr: no message %d (1-%d)\n", n, nmsg);
                exit(1);
        }
        set_cur(n);
        s = hdr_start(n);
        split(s, mend[n - 1], &he);
        printf("Message %d/%d\n", n, nmsg);
        for (k = 0; k < 5; k++) {
                if (get_header(s, he, names[k], h, sizeof h)) {
                        dec_hdr(h, d, sizeof d);
                        printf("%s: %s\n", names[k], d);
                }
        }
        putchar('\n');
        natt  = 0;
        ntext = 0;
        do_part(s, mend[n - 1], 0);
        if (!ntext) puts("[no text/plain part]");
        if (natt) {
                putchar('\n');
                for (k = 0; k < natt; k++)
                        printf("[attachment: %s]\n", attn[k]);
        }
}

static void ls(int start) {
        char h[HBUF], f[HBUF], dt[HBUF], sb[HBUF];
        size_t s, he;
        int cur = get_cur(), i, end;

        if (start < 1) start = 1;
        end = start + PAGE;
        if (end > nmsg + 1) end = nmsg + 1;
        for (i = start; i < end; i++) {
                s = hdr_start(i);
                split(s, mend[i - 1], &he);
                get_header(s, he, "From", h, sizeof h);
                dec_hdr(h, f, sizeof f);
                get_header(s, he, "Date", dt, sizeof dt);
                get_header(s, he, "Subject", h, sizeof h);
                dec_hdr(h, sb, sizeof sb);
                printf("%c%4d  %-24.24s  %-16.16s  %s\n", i == cur ? '>' : ' ',
                       i, f, dt, sb);
        }
}

static int readable(const char* p) {
        FILE* f = fopen(p, "rb");
        if (!f) return 0;
        fclose(f);
        return 1;
}

static int isnum(const char* s) {
        if (!*s) return 0;
        for (; *s; s++)
                if (!isdigit((unsigned char)*s)) return 0;
        return 1;
}

static void usage(void) {
        fputs("usage: mr [-f mbox] ls|l [n] | r <n> | n | p\n", stderr);
        exit(1);
}

int main(int argc, char** argv) {
        static char cand[PBUF];
        const char *path = NULL, *e, *cmd;
        char** av        = argv + 1;
        int ac           = argc - 1;

        if (ac >= 2 && strcmp(av[0], "-f") == 0) {
                path = av[1];
                av += 2;
                ac -= 2;
        }
        if (ac < 1) usage();
        cmd = av[0];
        if (!(strcmp(cmd, "ls") == 0 || strcmp(cmd, "l") == 0 ||
              strcmp(cmd, "r") == 0 || strcmp(cmd, "n") == 0 ||
              strcmp(cmd, "p") == 0))
                usage();
        if (strcmp(cmd, "r") == 0 && (ac < 2 || !isnum(av[1]))) usage();

        if (!path) {
                e = getenv("MBOX");
                if (e && readable(e)) path = e;
        }
        if (!path) {
                e = getenv("HOME");
                if (e && strlen(e) + 7 < sizeof cand) {
                        strcpy(cand, e);
                        strcat(cand, "/mbox");
                        if (readable(cand)) path = cand;
                }
        }
        if (!path) {
                e = getenv("USER");
                if (e && strlen(e) + 11 < sizeof cand) {
                        strcpy(cand, "/var/mail/");
                        strcat(cand, e);
                        if (readable(cand)) path = cand;
                }
        }
        if (!path) die("no mbox found (use -f <path> or set $MBOX)");

        load(path);
        index_msgs();

        if (strcmp(cmd, "ls") == 0 || strcmp(cmd, "l") == 0)
                ls((ac > 1 && isnum(av[1])) ? atoi(av[1]) : 1);
        else if (strcmp(cmd, "r") == 0)
                show(atoi(av[1]));
        else if (strcmp(cmd, "n") == 0)
                show(get_cur() + 1);
        else
                show(get_cur() - 1);
        return 0;
}
