/* mr.h - shared declarations for mr (mailread). ISO C89. */
#ifndef MR_H
#define MR_H

#include <stddef.h>

#define HBUF 2048
#define PBUF 1024
#define PAGE 50

/* mbox.c: the mbox in memory, message index, header parsing */
extern char* buf;
extern size_t buflen;
extern size_t *mstart, *mend;
extern int nmsg;

void die(const char* m);
int lc(int c);
int ci_ncmp(const char* a, const char* b, size_t n);
void load(const char* path);
void index_msgs(void);
size_t hdr_start(int n);
size_t split(size_t s, size_t e, size_t* hend);
int get_header(size_t s, size_t he, const char* name, char* out, size_t max);
int get_param(const char* v, const char* name, char* out, size_t max);

/* decode.c: base64, quoted-printable, RFC 2047 */
size_t b64dec(const char* in, size_t n, char* out);
size_t qpdec(const char* in, size_t n, char* out, int hdr);
void dec_hdr(const char* in, char* out, size_t max);

/* view.c: output */
void show(int n);
void ls(int start, int all);

/* main.c: current-message state */
int get_cur(void);
void set_cur(int n);

#endif
