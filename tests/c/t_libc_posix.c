/* HOSTED -- the POSIX layer on a fake kernel (v32_set_syscall): descriptors behind stdio, files, directories, processes,
 * signals, terminals, time formatting, the user database, getopt, the environment. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <termios.h>
#include <dirent.h>
#include <pwd.h>
#include <grp.h>
#include <utmp.h>
#include <time.h>
#include <libgen.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <setjmp.h>
#include "check.h"

void v32_set_syscall(int (*fn)(int n, int a, int b, int c));

/* ------------------------------------------------------------------ the fake kernel */
#define NF 12
#define FSIZE 4096
static struct { char name[40]; int data[FSIZE]; int len; int isdir; int used; } fs[NF];
#define NFD 16
static struct { int file; int pos; int flags; int kind; } fdt[NFD];    /* kind: 0 free, 1 file, 2 tty, 3 pipe-ish */
static char tty_in[64] = "first line\nsecond\n";
static int tty_in_pos;
static int tty_out[512];
static int tty_out_len;
static int writes_to_1, writes_to_file, reads_from_file;
static int last_sys, last_a, last_b, last_c;
static int exec_calls;
static char exec_path[64];
static char *exec_argv[8];
static int exec_argc;
static int fork_result = 7;
static int wait_status = 3 << 8;
static struct termios term = { ICRNL | IXON, OPOST, CS8 | CREAD, ISIG | ICANON | ECHO, 0, { 3, 28, 127, 21, 4, 0, 1 }, 0, 0 };
static struct sigaction last_act;
static int alarm_set;
static jmp_buf exit_jb;

static int find(const char *name)
{
    int i;
    for (i = 0; i < NF; i++)
        if (fs[i].used && strcmp(fs[i].name, name) == 0)
            return i;
    return -1;
}

static int make(const char *name, int dir)
{
    int i = find(name);
    if (i >= 0)
        return i;
    for (i = 0; i < NF; i++)
        if (!fs[i].used) {
            fs[i].used = 1;
            strcpy(fs[i].name, name);
            fs[i].len = 0;
            fs[i].isdir = dir;
            return i;
        }
    return -1;
}

static void put_text(const char *name, const char *text)
{
    int i = make(name, 0), n = (int)strlen(text), k;
    for (k = 0; k < n; k++)
        fs[i].data[k] = text[k];
    fs[i].len = n;
}

static int kernel(int n, int a, int b, int c)
{
    int i, k, f, got;
    int *buf;
    last_sys = n; last_a = a; last_b = b; last_c = c;
    switch (n) {
    case SYS_open:
        f = find((char *)a);
        if (f < 0) {
            if (!(b & O_CREAT))
                return -ENOENT;
            f = make((char *)a, 0);
            if (f < 0)
                return -ENOSPC;
        }
        if (b & O_TRUNC)
            fs[f].len = 0;
        for (i = 3; i < NFD; i++)
            if (!fdt[i].kind) {
                fdt[i].kind = 1;
                fdt[i].file = f;
                fdt[i].pos = (b & O_APPEND) ? fs[f].len : 0;
                fdt[i].flags = b;
                return i;
            }
        return -EMFILE;
    case SYS_close:
        if (a < 0 || a >= NFD || !fdt[a].kind)
            return -EBADF;
        fdt[a].kind = 0;
        return 0;
    case SYS_read:
        buf = (int *)b;
        if (a < 0 || a >= NFD || !fdt[a].kind)
            return -EBADF;
        if (fdt[a].kind == 2) {                                 /* the terminal: a line at a time */
            got = 0;
            while (got < c && tty_in[tty_in_pos]) {
                buf[got++] = tty_in[tty_in_pos++];
                if (buf[got - 1] == '\n')
                    break;
            }
            return got;
        }
        f = fdt[a].file;
        reads_from_file++;
        for (got = 0; got < c && fdt[a].pos < fs[f].len; got++)
            buf[got] = fs[f].data[fdt[a].pos++];
        return got;
    case SYS_write:
        buf = (int *)b;
        if (a < 0 || a >= NFD || !fdt[a].kind)
            return -EBADF;
        if (a == 1 || a == 2) {
            if (a == 1)
                writes_to_1++;
            for (k = 0; k < c && tty_out_len < 512; k++)
                tty_out[tty_out_len++] = buf[k];
            return c;
        }
        f = fdt[a].file;
        writes_to_file++;
        if (fdt[a].flags & O_APPEND)
            fdt[a].pos = fs[f].len;
        for (k = 0; k < c && fdt[a].pos < FSIZE; k++)
            fs[f].data[fdt[a].pos++] = buf[k];
        if (fdt[a].pos > fs[f].len)
            fs[f].len = fdt[a].pos;
        return k;
    case SYS_lseek:
        if (a < 3 || a >= NFD || !fdt[a].kind)
            return -ESPIPE;
        f = fdt[a].file;
        fdt[a].pos = c == SEEK_SET ? b : c == SEEK_CUR ? fdt[a].pos + b : fs[f].len + b;
        return fdt[a].pos;
    case SYS_unlink:
        f = find((char *)a);
        if (f < 0)
            return -ENOENT;
        fs[f].used = 0;
        return 0;
    case SYS_rename:
        f = find((char *)a);
        if (f < 0)
            return -ENOENT;
        strcpy(fs[f].name, (char *)b);
        return 0;
    case SYS_mkdir:
        if (find((char *)a) >= 0)
            return -EEXIST;
        make((char *)a, 1);
        return 0;
    case SYS_stat: case SYS_fstat: {
        struct stat *st = (struct stat *)b;
        f = n == SYS_stat ? find((char *)a) : (a < NFD && fdt[a].kind == 1 ? fdt[a].file : -1);
        if (f < 0)
            return -ENOENT;
        memset(st, 0, sizeof *st);
        st->st_size = fs[f].len;
        st->st_mode = fs[f].isdir ? S_IFDIR | 0755 : S_IFREG | 0644;
        st->st_ino = f + 1;
        st->st_nlink = 1;
        return 0;
    }
    case SYS_ioctl:
        if (a < 0 || a >= NFD || fdt[a].kind != 2)
            return -ENOTTY;
        if (b == TCGETS) {
            *(struct termios *)c = term;
            return 0;
        }
        if (b == TCSETS || b == TCSETSW || b == TCSETSF) {
            term = *(struct termios *)c;
            return 0;
        }
        if (b == TIOCGWINSZ) {
            ((struct winsize *)c)->ws_row = 24;
            ((struct winsize *)c)->ws_col = 80;
            return 0;
        }
        return -EINVAL;
    case SYS_exit: longjmp(exit_jb, 1); return 0;
    case SYS_getpid: return 42;
    case SYS_getppid: return 41;
    case SYS_getuid: return 100;
    case SYS_fork: return fork_result;
    case SYS_exec:
        exec_calls++;
        strcpy(exec_path, (char *)a);
        for (exec_argc = 0; ((char **)b)[exec_argc] && exec_argc < 8; exec_argc++)
            exec_argv[exec_argc] = ((char **)b)[exec_argc];
        return strcmp((char *)a, "/bin/ok") == 0 || strcmp((char *)a, "/usr/bin/tool") == 0 ? 0 : -ENOENT;
    case SYS_wait: *(int *)a = wait_status >> 8; return 7;
    case SYS_waitpid: *(int *)b = wait_status; return a;
    case SYS_pipe: ((int *)a)[0] = 12; ((int *)a)[1] = 13; fdt[12].kind = fdt[13].kind = 3; return 0;
    case SYS_dup2: return b;
    case SYS_sigaction:
        if (b)
            last_act = *(struct sigaction *)b;
        if (c)
            memset((void *)c, 0, sizeof(struct sigaction));
        return 0;
    case SYS_kill: return 0;
    case SYS_alarm: alarm_set = a; return 0;
    case SYS_access: return find((char *)a) >= 0 ? 0 : -ENOENT;
    case SYS_getcwd: strcpy((char *)a, "/home/user"); return 0;
    case SYS_time: return 86400 * 365;
    }
    return -ENOSYS;
}

static void setup(void)
{
    memset(fs, 0, sizeof fs);
    memset(fdt, 0, sizeof fdt);
    fdt[0].kind = fdt[1].kind = fdt[2].kind = 2;
}

int main(void)
{
    FILE *f, *g;
    char line[100], *lp = NULL, *s;
    size_t cap = 0;
    int i, c, fd, status, fds[2];
    struct stat st;
    struct termios t;
    struct sigaction sa;
    sigset_t set;
    DIR *d;
    struct dirent *de;
    struct passwd *pw;
    struct group *gr;
    struct utmp ut, *up;
    char buf[100];
    time_t tm;
    char *argv_a[] = { "prog", "-a", "-b", "val", "-cX", "file1", "file2", NULL };
    int opt;

    setup();
    v32_set_syscall(kernel);

    /* ---- stdio on descriptors ---- */
    printf("hello %d", 5);
    CHECK(tty_out_len == 0);                                    /* a line is not complete: nothing written */
    printf("\nnext");
    CHECK(tty_out_len == 8 && writes_to_1 == 1 && tty_out[7] == '\n');   /* line buffered on a terminal */
    fflush(stdout);
    CHECK(tty_out_len == 12);
    fprintf(stderr, "e!");
    CHECK(tty_out[12] == 'e');                                  /* stderr is not buffered */

    CHECK(fgets(line, sizeof line, stdin) != NULL && strcmp(line, "first line\n") == 0);
    CHECK(scanf("%s", buf) == 1 && strcmp(buf, "second") == 0);
    CHECK(fileno(stdin) == 0 && fileno(stdout) == 1 && fileno(stderr) == 2);

    f = fopen("a.txt", "w");
    CHECK(f != NULL && fileno(f) >= 3);
    for (i = 0; i < 300; i++)
        fputc('a' + i % 26, f);
    CHECK(writes_to_file == 1);                                 /* 256 words went at once, the rest waits */
    fprintf(f, "\nend\n");
    CHECK(fclose(f) == 0);
    CHECK(writes_to_file == 2);
    CHECK(fs[find("a.txt")].len == 305);

    f = fopen("a.txt", "r");
    reads_from_file = 0;
    CHECK(fgetc(f) == 'a' && fgetc(f) == 'b');
    CHECK(ftell(f) == 2);
    CHECK(fseek(f, 100, SEEK_SET) == 0 && fgetc(f) == 'a' + 100 % 26);
    CHECK(fseek(f, -2, SEEK_END) == 0 && fgetc(f) == 'd');
    CHECK(fseek(f, 0, SEEK_SET) == 0);
    CHECK(getline(&lp, &cap, f) == 301 && lp[300] == '\n' && cap >= 302);
    CHECK(getline(&lp, &cap, f) == 4 && strcmp(lp, "end\n") == 0);
    CHECK(getline(&lp, &cap, f) == -1 && feof(f));
    fclose(f);

    f = fopen("a.txt", "a");
    fputs("more\n", f);
    fclose(f);
    CHECK(fs[find("a.txt")].len == 310);

    f = fopen("b.txt", "w+");
    fprintf(f, "%d %d\n", 12, 34);
    rewind(f);
    CHECK(fscanf(f, "%d %d", &i, &c) == 2 && i == 12 && c == 34);
    fseek(f, 0, SEEK_SET);
    fputc('X', f);                                              /* read then write on one stream */
    fclose(f);
    CHECK(fs[find("b.txt")].data[0] == 'X' && fs[find("b.txt")].data[1] == '2');

    CHECK(fopen("nothing", "r") == NULL && errno == ENOENT);
    CHECK(remove("b.txt") == 0 && find("b.txt") < 0);
    CHECK(remove("b.txt") == -1 && errno == ENOENT);
    CHECK(rename("a.txt", "c.txt") == 0 && find("c.txt") >= 0);

    fd = open("d.txt", O_RDWR | O_CREAT, 0644);
    CHECK(fd >= 3 && write(fd, "abc", 3) == 3 && lseek(fd, 0, SEEK_SET) == 0);
    CHECK(read(fd, buf, 10) == 3 && buf[1] == 'b');
    g = fdopen(fd, "r");
    CHECK(g != NULL && fileno(g) == fd);
    dprintf(1, "dp%d", 7);
    CHECK(tty_out[tty_out_len - 1] == '7');
    fclose(g);
    CHECK(open("zzz", O_RDONLY) == -1 && errno == ENOENT);

    CHECK(stat("c.txt", &st) == 0 && st.st_size == 310 && S_ISREG(st.st_mode));
    CHECK(stat("nope", &st) == -1 && errno == ENOENT);
    CHECK(mkdir("dir", 0755) == 0 && mkdir("dir", 0755) == -1 && errno == EEXIST);
    CHECK(stat("dir", &st) == 0 && S_ISDIR(st.st_mode));
    CHECK(access("c.txt", F_OK) == 0 && getcwd(buf, sizeof buf) == buf && strcmp(buf, "/home/user") == 0);

    /* ---- directories: 32-word entries ---- */
    {
        int dd = make("dirdata", 1), k;
        memset(fs[dd].data, 0, sizeof fs[dd].data);
        fs[dd].data[0] = 5; for (k = 0; "."[k]; k++) fs[dd].data[1 + k] = ".\0"[k];
        fs[dd].data[32] = 0;                                    /* a free slot */
        fs[dd].data[64] = 9; strcpy((char *)buf, "file1"); for (k = 0; k < 5; k++) fs[dd].data[65 + k] = "file1"[k];
        fs[dd].len = 96;
    }
    d = opendir("dirdata");
    CHECK(d != NULL);
    de = readdir(d);
    CHECK(de && de->d_ino == 5 && strcmp(de->d_name, ".") == 0);
    de = readdir(d);
    CHECK(de && de->d_ino == 9 && strcmp(de->d_name, "file1") == 0);
    CHECK(readdir(d) == NULL);
    rewinddir(d);
    CHECK(readdir(d)->d_ino == 5);
    closedir(d);
    CHECK(opendir("missing") == NULL && errno == ENOENT);

    /* ---- processes ---- */
    CHECK(getpid() == 42 && getppid() == 41 && getuid() == 100);
    CHECK(fork() == 7);
    CHECK(execl("/bin/ok", "ok", "x", "y", (char *)NULL) == 0 && exec_argc == 3 && strcmp(exec_argv[2], "y") == 0);
    CHECK(execl("/bin/none", "none", (char *)NULL) == -1 && errno == ENOENT);
    exec_calls = 0;
    setenv("PATH", "/bin:/usr/bin", 1);
    CHECK(execlp("tool", "tool", "-v", (char *)NULL) == 0 && strcmp(exec_path, "/usr/bin/tool") == 0 && exec_calls == 2);
    CHECK(waitpid(7, &status, 0) == 7 && WIFEXITED(status) && WEXITSTATUS(status) == 3);
    wait_status = 9;                                            /* killed by SIGKILL */
    CHECK(waitpid(7, &status, 0) == 7 && WIFSIGNALED(status) && WTERMSIG(status) == 9 && !WIFEXITED(status));
    wait_status = 3 << 8;
    CHECK(wait(&status) == 7 && WEXITSTATUS(status) == 3);      /* a kernel that reports only the exit code (xv6) */
    CHECK(system("echo hi") == (3 << 8));
    fork_result = 0;                                            /* now we are the child of system(): it execs the shell */
    if (setjmp(exit_jb) == 0)
        system("echo hi");
    CHECK(strcmp(exec_path, "/bin/sh") == 0 && strcmp(exec_argv[1], "-c") == 0 && strcmp(exec_argv[2], "echo hi") == 0);
    CHECK(last_sys == SYS_exit && last_a == 127);               /* the shell was not there: the child exits 127 */
    fork_result = 7;
    {
        FILE *p = popen("ls", "r");
        CHECK(p != NULL && fileno(p) == 12);
        CHECK(pclose(p) == (3 << 8));
    }
    fork_result = 0;
    if (setjmp(exit_jb) == 0)
        popen("ls | wc", "w");
    CHECK(strcmp(exec_argv[2], "ls | wc") == 0);
    fork_result = 7;

    /* ---- signals ---- */
    CHECK(signal(SIGINT, SIG_IGN) == SIG_DFL);
    CHECK(last_act.sa_handler == SIG_IGN && last_act.sa_restorer == __v32_sigreturn && (last_act.sa_flags & SA_RESTART));
    CHECK(kill(7, SIGTERM) == 0 && last_sys == SYS_kill && last_b == SIGTERM);
    CHECK(raise(SIGUSR1) == 0 && last_a == 42 && last_b == SIGUSR1);
    memset(&sa, 0, sizeof sa);
    sigemptyset(&sa.sa_mask);
    sigaddset(&sa.sa_mask, SIGINT);
    CHECK(sigismember(&sa.sa_mask, SIGINT) == 1 && sigismember(&sa.sa_mask, SIGTERM) == 0);
    sigfillset(&set);
    sigdelset(&set, SIGQUIT);
    CHECK(sigismember(&set, SIGQUIT) == 0 && sigismember(&set, SIGHUP) == 1);
    CHECK(sigaction(SIGKILL, &sa, NULL) == -1 && errno == EINVAL);
    CHECK(strcmp(strsignal(SIGINT), "Interrupt") == 0);
    alarm(5);
    CHECK(alarm_set == 5);

    /* ---- terminal ---- */
    CHECK(isatty(0) && isatty(1) && !isatty(fd));
    CHECK(tcgetattr(0, &t) == 0 && (t.c_lflag & ICANON) && (t.c_lflag & ECHO) && t.c_cc[VMIN] == 1);
    t.c_lflag &= ~(ICANON | ECHO);
    t.c_cc[VMIN] = 1;
    CHECK(tcsetattr(0, TCSANOW, &t) == 0 && !(term.c_lflag & ICANON));
    cfmakeraw(&t);
    CHECK(!(t.c_lflag & ISIG) && (t.c_cflag & CS8));
    CHECK(tcgetattr(5, &t) == -1 && errno == ENOTTY);
    {
        struct winsize w;
        CHECK(ioctl(1, TIOCGWINSZ, &w) == 0 && w.ws_row == 24 && w.ws_col == 80);
    }

    /* ---- time ---- */
    tm = 0;
    CHECK(strcmp(ctime(&tm), "Thu Jan  1 00:00:00 1970\n") == 0);
    tm = 1000000000;
    CHECK(strcmp(asctime(gmtime(&tm)), "Sun Sep  9 01:46:40 2001\n") == 0);
    CHECK(strftime(buf, sizeof buf, "%Y-%m-%d %H:%M:%S %a %b %j %%", gmtime(&tm)) == 33 && strcmp(buf, "2001-09-09 01:46:40 Sun Sep 252 %") == 0);
    CHECK(strftime(buf, 5, "%Y-%m-%d", gmtime(&tm)) == 0);
    CHECK(time(NULL) == 86400 * 365);

    /* ---- the user database ---- */
    put_text("/etc/passwd", "root:x:0:0:Super User:/root:/bin/sh\nalice:x:100:50:Alice A.:/home/alice:/bin/sh\n");
    put_text("/etc/group", "wheel:x:0:root\nstaff:x:50:alice,bob\n");
    pw = getpwuid(100);
    CHECK(pw && strcmp(pw->pw_name, "alice") == 0 && pw->pw_gid == 50 && strcmp(pw->pw_dir, "/home/alice") == 0);
    CHECK(getpwnam("root")->pw_uid == 0 && getpwnam("nobody") == NULL && getpwuid(77) == NULL);
    gr = getgrgid(50);
    CHECK(gr && strcmp(gr->gr_name, "staff") == 0 && strcmp(gr->gr_mem[1], "bob") == 0 && gr->gr_mem[2] == NULL);
    CHECK(getgrnam("wheel")->gr_gid == 0);

    /* ---- utmp ---- */
    memset(&ut, 0, sizeof ut);
    ut.ut_type = USER_PROCESS;
    ut.ut_pid = 12;
    strcpy(ut.ut_line, "tty1");
    strcpy(ut.ut_id, "t1");
    strcpy(ut.ut_user, "alice");
    ut.ut_time = 1000;
    utmpname("/var/run/utmp");
    CHECK(pututline(&ut) != NULL);
    strcpy(ut.ut_user, "bob");
    strcpy(ut.ut_line, "tty2");
    strcpy(ut.ut_id, "t2");
    ut.ut_pid = 13;
    CHECK(pututline(&ut) != NULL);
    endutent();
    setutent();
    up = getutent();
    CHECK(up && strcmp(up->ut_user, "alice") == 0 && up->ut_time == 1000);
    up = getutent();
    CHECK(up && strcmp(up->ut_line, "tty2") == 0 && up->ut_pid == 13);
    CHECK(getutent() == NULL);
    endutent();

    /* ---- getopt ---- */
    optind = 1;
    s = NULL;
    c = 0;
    while ((opt = getopt(7, argv_a, "ab:c::")) != -1) {
        if (opt == 'a') c |= 1;
        else if (opt == 'b') { c |= 2; s = optarg; }
        else if (opt == 'c') c |= 4;
    }
    CHECK(c == 7 && strcmp(s, "val") == 0 && optind == 5 && strcmp(argv_a[optind], "file1") == 0);
    {
        char *bad[] = { "p", "-z", NULL };
        optind = 1;
        opterr = 0;
        CHECK(getopt(2, bad, "ab") == '?' && optopt == 'z');
    }

    /* ---- the environment ---- */
    CHECK(getenv("NOPE") == NULL);
    CHECK(setenv("HOME", "/home/alice", 0) == 0 && strcmp(getenv("HOME"), "/home/alice") == 0);
    CHECK(setenv("HOME", "/x", 0) == 0 && strcmp(getenv("HOME"), "/home/alice") == 0);
    CHECK(setenv("HOME", "/x", 1) == 0 && strcmp(getenv("HOME"), "/x") == 0);
    putenv("EDITOR=ed");
    CHECK(strcmp(getenv("EDITOR"), "ed") == 0);
    CHECK(unsetenv("EDITOR") == 0 && getenv("EDITOR") == NULL && getenv("HOME") != NULL);
    CHECK(setenv("a=b", "x", 1) == -1 && errno == EINVAL);

    /* ---- strings ---- */
    {
        char text[] = "a,b;;c", *save, *tok;
        tok = strtok_r(text, ",;", &save);
        CHECK(strcmp(tok, "a") == 0);
        tok = strtok_r(NULL, ",;", &save);
        CHECK(strcmp(tok, "b") == 0);
        tok = strtok_r(NULL, ",;", &save);
        CHECK(strcmp(tok, "c") == 0 && strtok_r(NULL, ",;", &save) == NULL);
        {
            char t2[] = "x:y::z", *p = t2;
            CHECK(strcmp(strsep(&p, ":"), "x") == 0 && strcmp(strsep(&p, ":"), "y") == 0 && *strsep(&p, ":") == 0 && strcmp(strsep(&p, ":"), "z") == 0 && strsep(&p, ":") == NULL);
        }
        CHECK(strcasecmp("Hello", "hELLO") == 0 && strncasecmp("abcd", "ABCX", 3) == 0 && strcasecmp("a", "b") < 0);
        CHECK(strlcpy(buf, "abcdef", 4) == 6 && strcmp(buf, "abc") == 0);
        {
            char p1[] = "/usr/lib/", p2[] = "file", p3[] = "/", p4[] = "/usr/lib/";
            char p5[] = "/usr/lib/", p6[] = "name";
            CHECK(strcmp(basename(p1), "lib") == 0 && strcmp(basename(p2), "file") == 0 && strcmp(basename(p3), "/") == 0);
            CHECK(strcmp(dirname(p4), "/usr") == 0 && strcmp(dirname(p6), ".") == 0);
            (void)p5;
        }
        CHECK(strcmp(strndup("abcdef", 3), "abc") == 0);
    }
    CHECK(strcmp(strerror(ENOENT), "no such file or directory") == 0 && strcmp(strerror(ENOTTY), "inappropriate ioctl for device") == 0);

    fflush(NULL);
    v32_set_syscall(NULL);
    return 0;
}
