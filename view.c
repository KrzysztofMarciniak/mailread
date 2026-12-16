/* view.c - MIME walking, message display, message list. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mr.h"

#define MAXATT 32
#define MAXDEPTH 8

static char attn[MAXATT][128];
static int natt, ntext;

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

void show(int n) {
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

/* list PAGE messages from start, or everything from start if all is set */
void ls(int start, int all) {
        char h[HBUF], f[HBUF], dt[HBUF], sb[HBUF];
        size_t s, he;
        int cur = get_cur(), i, end;

        if (start < 1) start = 1;
        end = all ? nmsg + 1 : start + PAGE;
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
