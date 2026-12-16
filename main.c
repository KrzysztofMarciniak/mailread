/*
 * mr - mailread: plain terminal mbox reader. ISO C89.
 *
 *   mr [-f mbox] ls|l|list [n|all]   list messages
 *   mr [-f mbox] r|read <n>          read message n
 *   mr [-f mbox] n|next              read next message
 *   mr [-f mbox] p|prev|previous     read previous message
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mr.h"

static const char* statepath(void) {
        static char p[PBUF];
        const char* h = getenv("HOME");
        if (!h || strlen(h) + 12 >= sizeof p) return ".mr_state";
        strcpy(p, h);
        strcat(p, "/.mr_state");
        return p;
}

int get_cur(void) {
        FILE* f = fopen(statepath(), "r");
        int n   = 0;
        if (f) {
                if (fscanf(f, "%d", &n) != 1) n = 0;
                fclose(f);
        }
        return n;
}

void set_cur(int n) {
        FILE* f = fopen(statepath(), "w");
        if (f) {
                fprintf(f, "%d\n", n);
                fclose(f);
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
        fputs(
            "usage: mr [-f mbox] ls|l|list [n|all] | r|read <n> | "
            "n|next | p|prev|previous\n",
            stderr);
        exit(1);
}

/* map command name or alias to 'l', 'r', 'n', 'p'; 0 if unknown */
static int canon(const char* c) {
        if (!strcmp(c, "ls") || !strcmp(c, "l") || !strcmp(c, "list"))
                return 'l';
        if (!strcmp(c, "r") || !strcmp(c, "read")) return 'r';
        if (!strcmp(c, "n") || !strcmp(c, "next")) return 'n';
        if (!strcmp(c, "p") || !strcmp(c, "prev") || !strcmp(c, "previous"))
                return 'p';
        return 0;
}

int main(int argc, char** argv) {
        static char cand[PBUF];
        const char *path = NULL, *e;
        char** av        = argv + 1;
        int ac           = argc - 1, cmd;

        if (ac >= 2 && strcmp(av[0], "-f") == 0) {
                path = av[1];
                av += 2;
                ac -= 2;
        }
        if (ac < 1) usage();
        cmd = canon(av[0]);
        if (!cmd) usage();
        if (cmd == 'r' && (ac < 2 || !isnum(av[1]))) usage();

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

        switch (cmd) {
                case 'l':
                        if (ac > 1 &&
                            (!strcmp(av[1], "all") || !strcmp(av[1], "-a")))
                                ls(1, 1);
                        else
                                ls((ac > 1 && isnum(av[1])) ? atoi(av[1]) : 1,
                                   0);
                        break;
                case 'r':
                        show(atoi(av[1]));
                        break;
                case 'n':
                        show(get_cur() + 1);
                        break;
                default:
                        show(get_cur() - 1);
                        break;
        }
        return 0;
}
