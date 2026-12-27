/* stdio.c -- <stdio.h>: memory files, stdout/stdin hooks, the printf family. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include "v32lock.h"
#include <stdarg.h>

/* ------------------------------------------------------------------- files */

struct __v32_vfile {
    char *name;
    int *data;
    int len, cap;
    int owned;                  /* data was malloc'ed here (else it belongs to the environment: copy before writing) */
    void (*sink)(int);          /* v32_file_sink: writes go to this function, nothing is kept */
    int persist;                /* lives in the backing store (v32_set_store): written back when closed or flushed */
    int dirty;                  /* changed since it was last written back */
};

#define NFILES 16
#define NVFILES 160

FILE __v32_stdio[3] = { { 4, 1 }, { 2, 2 }, { 3, 2 } };
static FILE files[NFILES];
static struct __v32_vfile vfiles[NVFILES];
static void (*out_hook)(int);
static int (*in_hook)(void);
static void (*flush_hook)(void);
static const struct v32_store *store;
static int fd_checked;                  /* has it been decided whether stdin/stdout/stderr are descriptors? */

void v32_set_stdout(void (*put)(int c))
{
    out_hook = put;
    fd_checked = 1;
    __v32_stdio[1].kind = 2;
    __v32_stdio[2].kind = 3;
}

void v32_set_stdin(int (*get)(void))
{
    in_hook = get;
    fd_checked = 1;
    __v32_stdio[0].kind = 4;
}
void v32_set_flush(void (*flush)(void)) { flush_hook = flush; }
void v32_set_store(const struct v32_store *s) { store = s; }

static struct __v32_vfile *vf_find(const char *name)
{
    int i;
    for (i = 0; i < NVFILES; i++)
        if (vfiles[i].name && !strcmp(vfiles[i].name, name))
            return &vfiles[i];
    return NULL;
}

static struct __v32_vfile *vf_create(const char *name)
{
    int i;
    for (i = 0; i < NVFILES; i++)
        if (!vfiles[i].name) {
            vfiles[i].name = strdup(name);
            vfiles[i].data = NULL;
            vfiles[i].len = vfiles[i].cap = vfiles[i].owned = 0;
            vfiles[i].sink = NULL;
            vfiles[i].persist = vfiles[i].dirty = 0;
            return vfiles[i].name ? &vfiles[i] : NULL;
        }
    return NULL;
}

static void vf_drop(struct __v32_vfile *vf)
{
    if (vf->owned)
        free(vf->data);
    free(vf->name);
    vf->name = NULL;
    vf->sink = NULL;
    vf->persist = vf->dirty = 0;
    vf->data = NULL;
    vf->len = vf->cap = vf->owned = 0;
}

/* writes a changed file of the backing store back; 0, or -1 with errno set */
static int vf_sync(struct __v32_vfile *vf)
{
    if (!vf->persist || !vf->dirty || !store)
        return 0;
    if (store->save(vf->name, vf->data, vf->len) < 0)
        return -1;
    vf->dirty = 0;
    return 0;
}

void v32_file_add(const char *name, const int *data, int len)
{
    struct __v32_vfile *vf = vf_find(name);
    if (vf)
        vf_drop(vf);
    vf = vf_create(name);
    if (vf) {
        vf->data = (int *)data;
        vf->len = vf->cap = len;
    }
}

/* A file whose contents are not kept: every word written to it goes to put(), len counts them.  For a program's biggest
 * output, which the environment would rather collect itself than have a copy of in the heap. */
void v32_file_sink(const char *name, void (*put)(int c))
{
    struct __v32_vfile *vf = vf_find(name);
    if (vf)
        vf_drop(vf);
    vf = vf_create(name);
    if (vf)
        vf->sink = put;
}

const int *v32_file_data(const char *name, int *len)
{
    struct __v32_vfile *vf = vf_find(name);
    if (!vf)
        return NULL;
    if (len)
        *len = vf->len;
    return vf->data;
}

/* makes room for n words at the end; a file the environment gave us is copied first */
static int vf_reserve(struct __v32_vfile *vf, int n)
{
    int *p;
    int cap;
    if (vf->owned && n <= vf->cap)
        return 1;
    cap = vf->cap < 64 ? 64 : vf->cap;
    while (cap < n)
        cap *= 2;
    p = (int *)malloc(cap);
    if (!p)
        return 0;
    if (vf->len)
        memcpy(p, vf->data, vf->len);
    if (vf->owned)
        free(vf->data);
    vf->data = p;
    vf->cap = cap;
    vf->owned = 1;
    return 1;
}


/* -------------------------------------------------------- file descriptors */

/* With an operating system (libc/kernel.c) a file opened with fopen is a descriptor, read and written through a buffer; so
 * are stdin, stdout and stderr unless the program connected them to hooks.  Without one, files are the memory files. */
#include <sys/syscall.h>
#include <fcntl.h>

int __v32_have_kernel(void);
int __v32_syscall(int n, int a, int b, int c);
int __v32_result(int r, int def);

#define FDBUF 256
static int fd_exit_registered;

static int fd_is_tty(int fd)
{
    int t[64];
    return __v32_syscall(SYS_ioctl, fd, 0x5401, (int)t) >= 0;     /* TCGETS */
}

static void fd_init(void)
{
    fd_checked = 1;
    if (out_hook || in_hook || !__v32_have_kernel())
        return;
    __v32_stdio[0].kind = 5;
    __v32_stdio[0].fd = 0;
    __v32_stdio[0].bmode = _IOFBF;
    __v32_stdio[1].kind = 5;
    __v32_stdio[1].fd = 1;
    __v32_stdio[1].bmode = fd_is_tty(1) ? _IOLBF : _IOFBF;
    __v32_stdio[2].kind = 5;
    __v32_stdio[2].fd = 2;
    __v32_stdio[2].bmode = _IONBF;
}

static int fd_write_all(int fd, const int *p, int n)
{
    int r;
    while (n > 0) {
        r = __v32_result(__v32_syscall(SYS_write, fd, (int)p, n), EIO);
        if (r <= 0)
            return -1;
        p += r;
        n -= r;
    }
    return 0;
}

static int fd_flush(FILE *f)
{
    int r = 0;
    if (f->wlen > 0) {
        r = fd_write_all(f->fd, f->buf, f->wlen);
        f->wlen = 0;
        if (r < 0)
            f->err = 1;
    }
    return r;
}

static void fd_flush_locked(FILE *f)
{
    int took;
    if (f->kind != 5 || f->wlen <= 0)
        return;                                 /* nothing to write: a stream that another thread is reading is left alone */
    took = V32_RLOCK(f->__lock);
    fd_flush(f);
    V32_RUNLOCK(f->__lock, took);
}

static void fd_flush_all(void)
{
    int i;
    for (i = 0; i < 3; i++)
        fd_flush_locked(&__v32_stdio[i]);
    for (i = 0; i < NFILES; i++)
        fd_flush_locked(&files[i]);
}

static int fd_buffer(FILE *f)
{
    if (f->buf)
        return 1;
    if (f->bmode == _IONBF)
        return 0;
    f->buf = (int *)malloc(FDBUF);
    if (!f->buf)
        return 0;
    f->bcap = FDBUF;
    if (!fd_exit_registered) {
        fd_exit_registered = 1;
        atexit(fd_flush_all);
    }
    return 1;
}

/* takes back what was read ahead and not used, so the descriptor's position is the stream's */
static void fd_unread(FILE *f)
{
    if (f->rlen > f->rpos)
        __v32_syscall(SYS_lseek, f->fd, f->rpos - f->rlen, SEEK_CUR);
    f->rpos = f->rlen = 0;
}

static int fd_putc(int c, FILE *f)
{
    int one;
    if (!(f->mode & 2)) {
        f->err = 1;
        errno = EBADF;
        return EOF;
    }
    fd_unread(f);
    if (!fd_buffer(f)) {
        one = c;
        if (fd_write_all(f->fd, &one, 1) < 0) {
            f->err = 1;
            return EOF;
        }
        return c;
    }
    f->buf[f->wlen++] = c;
    if (f->wlen == f->bcap || (f->bmode == _IOLBF && c == '\n') || f->bmode == _IONBF)
        if (fd_flush(f) < 0)
            return EOF;
    return c;
}

/* is this stream a terminal?  (asked of the kernel once) */
static int fd_istty(FILE *f)
{
    if (!f->tty)
        f->tty = fd_is_tty(f->fd) ? 1 : 2;
    return f->tty == 1;
}

static int fd_getc(FILE *f)
{
    int n;
    if (!(f->mode & 1)) {
        f->err = 1;
        errno = EBADF;
        return EOF;
    }
    if (f->wlen)
        fd_flush(f);
    if (f->rpos >= f->rlen) {
        if (f->fd == 0 || fd_istty(f))
            fd_flush_all();                         /* a prompt must be seen before the answer is waited for */
        if (!f->buf) {
            f->bmode = f->bmode == _IONBF ? _IONBF : _IOFBF;
            f->buf = (int *)malloc(FDBUF);
            f->bcap = f->buf ? FDBUF : 0;
        }
        if (!f->buf) {
            int one;
            n = __v32_result(__v32_syscall(SYS_read, f->fd, (int)&one, 1), EIO);
            if (n <= 0) {
                f->eof = n == 0;
                f->err = n < 0;
                return EOF;
            }
            return one;
        }
        n = __v32_result(__v32_syscall(SYS_read, f->fd, (int)f->buf, f->bcap), EIO);
        if (n <= 0) {
            f->eof = n == 0;
            f->err = n < 0;
            return EOF;
        }
        f->rpos = 0;
        f->rlen = n;
    }
    return f->buf[f->rpos++];
}

static FILE *fd_stream(int fd, int rd, int wr, int app)
{
    int i;
    FILE *f = NULL;
    for (i = 0; i < NFILES; i++)
        if (!files[i].kind) {
            f = &files[i];
            break;
        }
    if (!f) {
        errno = EMFILE;
        return NULL;
    }
    memset(f, 0, sizeof *f);
    f->kind = 5;
    f->mode = (rd ? 1 : 0) | (wr ? 2 : 0) | (app ? 4 : 0);
    f->fd = fd;
    f->bmode = _IOFBF;
    return f;
}

int fileno(FILE *f)
{
    if (f->kind == 5)
        return f->fd;
    if (f->kind == 4)
        return 0;
    if (f->kind == 2)
        return 1;
    if (f->kind == 3)
        return 2;
    errno = EBADF;
    return -1;
}

static FILE *fdopen_u(int fd, const char *mode)
{
    int i, plus = 0;
    for (i = 1; mode[i]; i++)
        if (mode[i] == '+')
            plus = 1;
    if (fd < 0) {
        errno = EBADF;
        return NULL;
    }
    return fd_stream(fd, mode[0] == 'r' || plus, mode[0] != 'r' || plus, mode[0] == 'a');
}

static FILE *fopen_u(const char *path, const char *mode)
{
    int i, rd = 0, wr = 0, app = 0, plus = 0;
    struct __v32_vfile *vf;
    FILE *f = NULL;
    char m = mode[0];
    for (i = 1; mode[i]; i++)
        if (mode[i] == '+')
            plus = 1;
    if (m == 'r') rd = 1;
    else if (m == 'w') wr = 1;
    else if (m == 'a') { wr = 1; app = 1; }
    else { errno = EINVAL; return NULL; }
    if (plus) rd = wr = 1;
    for (i = 0; i < NFILES; i++)
        if (!files[i].kind) {
            f = &files[i];
            break;
        }
    if (!f) { errno = EMFILE; return NULL; }
    if (!fd_checked)
        fd_init();
    vf = vf_find(path);
    if (!vf && !store && __v32_have_kernel()) {
        int flags = plus ? O_RDWR : (m == 'r' ? O_RDONLY : O_WRONLY), fd;
        if (m == 'w') flags |= O_CREAT | O_TRUNC;
        if (m == 'a') flags |= O_CREAT | O_APPEND;
        fd = __v32_result(__v32_syscall(SYS_open, (int)path, flags, 0666), ENOENT);
        if (fd < 0)
            return NULL;
        return fd_stream(fd, rd, wr, app);
    }
    if (!vf && store) {
        /* not in memory: the backing store may have it (or, for writing, will get it) */
        int *data = NULL, len = 0, found = 0;
        if (m != 'w') {
            found = store->load(path, &data, &len);
            if (found < 0)
                return NULL;
        } else if (store->writable() < 0) {
            return NULL;
        }
        if (found || m != 'r') {
            vf = vf_create(path);
            if (!vf) { free(data); errno = ENOSPC; return NULL; }
            vf->persist = 1;
            vf->data = data;
            vf->len = vf->cap = len;
            vf->owned = data != NULL;
            vf->dirty = !found;                 /* "w" and "a" bring the file into being, even if nothing is written */
        }
    }
    if (m == 'r' && !vf) { errno = ENOENT; return NULL; }
    if (!vf) {
        vf = vf_create(path);
        if (!vf) { errno = ENOSPC; return NULL; }
    } else if (m == 'w') {
        vf->dirty = 1;
        vf->len = vf->sink ? 0 : vf->len;
        if (vf->owned)
            free(vf->data);
        vf->data = NULL;
        vf->len = vf->cap = vf->owned = 0;
    }
    f->kind = 1;
    f->mode = (rd ? 1 : 0) | (wr ? 2 : 0) | (app ? 4 : 0);
    f->vf = vf;
    f->pos = 0;
    f->eof = f->err = 0;
    f->ungot = 0;
    return f;
}

static int fclose_u(FILE *f)
{
    int r = 0, i, others = 0;
    if (f->kind == 5) {
        int status = 0;
        r = fd_flush(f);
        if (__v32_result(__v32_syscall(SYS_close, f->fd, 0, 0), EBADF) < 0)
            r = -1;
        free(f->buf);
        if (f->pid > 0)                         /* popen: the child's status is what pclose returns */
            __v32_syscall(SYS_waitpid, f->pid, (int)&status, 0);
        i = f->pid;
        f->pid = status;
        if (f >= files && f < files + NFILES)
            f->kind = 0;
        else
            f->kind = 2;                        /* stdin/stdout/stderr closed: later output is dropped */
        return i > 0 ? status : (r ? EOF : 0);
    }
    if (f->kind == 1) {
        struct __v32_vfile *vf = f->vf;
        r = vf_sync(vf);
        f->kind = 0;
        if (vf->persist) {                      /* the store has it: no need to keep a copy in memory once nobody has it open */
            for (i = 0; i < NFILES; i++)
                if (files[i].kind == 1 && files[i].vf == vf)
                    others = 1;
            if (!others && !vf->dirty)
                vf_drop(vf);
        }
    }
    return r ? EOF : 0;
}

static int fflush_u(FILE *f)
{
    int i, r = 0;
    if ((!f || f->kind == 2 || f->kind == 3) && flush_hook)
        flush_hook();
    if (f && f->kind == 5)
        return fd_flush(f) < 0 ? EOF : 0;
    if (!f)
        fd_flush_all();
    if (f && f->kind == 1)
        r = vf_sync(f->vf);
    else if (!f)
        for (i = 0; i < NFILES; i++)
            if (files[i].kind == 1 && vf_sync(files[i].vf) < 0)
                r = -1;
    return r ? EOF : 0;
}

static int fputc_u(int c, FILE *f)
{
    if (!fd_checked)
        fd_init();
    if (f->kind == 5)
        return fd_putc(c, f);
    if (f->kind == 2 || f->kind == 3) {
        if (out_hook)
            out_hook(c);
        return c;
    }
    if (f->kind != 1 || !(f->mode & 2)) {
        f->err = 1;
        return EOF;
    }
    if (f->vf->sink) {
        f->vf->sink(c);
        f->vf->len++;
        return c;
    }
    if (f->mode & 4)
        f->pos = f->vf->len;
    if (!vf_reserve(f->vf, f->pos + 1)) {
        f->err = 1;
        errno = ENOMEM;
        return EOF;
    }
    while (f->vf->len < f->pos)             /* seeking past the end leaves zeros */
        f->vf->data[f->vf->len++] = 0;
    f->vf->data[f->pos++] = c;
    if (f->pos > f->vf->len)
        f->vf->len = f->pos;
    f->vf->dirty = 1;
    return c;
}

int putc(int c, FILE *f) { return fputc(c, f); }
int putchar(int c) { return fputc(c, stdout); }

static int fputs_u(const char *s, FILE *f)
{
    for (; *s; s++)
        if (fputc_u(*s, f) == EOF)
            return EOF;
    return 0;
}

static int puts_u(const char *s)
{
    if (fputs(s, stdout) == EOF)
        return EOF;
    return fputc('\n', stdout) == EOF ? EOF : 0;
}

static int fgetc_u(FILE *f)
{
    int c;
    if (f->ungot) {
        c = f->ungot - 1;
        f->ungot = 0;
        return c;
    }
    if (!fd_checked)
        fd_init();
    if (f->kind == 5)
        return fd_getc(f);
    if (f->kind == 4) {
        c = in_hook ? in_hook() : EOF;
        if (c == EOF)
            f->eof = 1;
        return c;
    }
    if (f->kind != 1 || !(f->mode & 1)) {
        f->err = 1;
        return EOF;
    }
    if (f->pos >= f->vf->len) {
        f->eof = 1;
        return EOF;
    }
    return f->vf->data[f->pos++];
}

int getc(FILE *f) { return fgetc(f); }
int getchar(void) { return fgetc(stdin); }

static int ungetc_u(int c, FILE *f)
{
    if (c == EOF || f->ungot)
        return EOF;
    f->ungot = c + 1;                       /* 0 means nothing is pushed back */
    f->eof = 0;
    return c;
}

static char *fgets_u(char *buf, int n, FILE *f)
{
    int i = 0, c;
    if (n <= 0)
        return NULL;
    while (i < n - 1) {
        c = fgetc_u(f);
        if (c == EOF)
            break;
        buf[i++] = (char)c;
        if (c == '\n')
            break;
    }
    if (i == 0)
        return NULL;
    buf[i] = 0;
    return buf;
}

static size_t fread_u(void *buf, size_t size, size_t count, FILE *f)
{
    int *out = (int *)buf;
    size_t total = size * count, got = 0;
    int c, err = f->err;
    if (size == 0 || count == 0)
        return 0;
    /* a word may be -1, which is EOF too: only the stream's flags tell the end of the file and an error from it */
    f->eof = f->err = 0;
    if (f->kind == 1 && (f->mode & 1)) {        /* a memory file: all at once */
        if (f->ungot) {
            out[got++] = f->ungot - 1;
            f->ungot = 0;
        }
        c = f->vf->len - f->pos;
        if (c > (int)(total - got))
            c = (int)(total - got);
        if (c > 0) {
            memcpy(out + got, f->vf->data + f->pos, c);
            f->pos += c;
            got += c;
        }
        if (got < total)
            f->eof = 1;
        f->err = err;
        return got / size;
    }
    while (got < total) {
        c = fgetc_u(f);
        if (c == EOF && (f->eof || f->err))
            break;
        out[got++] = c;
    }
    f->err |= err;
    return got / size;
}

static size_t fwrite_u(const void *buf, size_t size, size_t count, FILE *f)
{
    const int *in = (const int *)buf;
    size_t total = size * count, i;
    int err = f->err;
    if (size == 0 || count == 0)
        return 0;
    if (f->kind == 1 && (f->mode & 2) && !f->vf->sink) {
        if (f->mode & 4)
            f->pos = f->vf->len;
        if (vf_reserve(f->vf, f->pos + (int)total)) {   /* a memory file with room: all at once (without: word by word, as far as it goes) */
            if (f->pos > f->vf->len)            /* seeking past the end leaves zeros */
                memset(f->vf->data + f->vf->len, 0, f->pos - f->vf->len);
            memcpy(f->vf->data + f->pos, in, total);
            f->pos += (int)total;
            if (f->pos > f->vf->len)
                f->vf->len = f->pos;
            f->vf->dirty = 1;
            return count;
        }
    }
    f->err = 0;                                 /* as in fread: a word of -1 is no error */
    for (i = 0; i < total; i++)
        if (fputc_u(in[i], f) == EOF && f->err)
            break;
    f->err |= err;
    return i / size;
}

static int fseek_u(FILE *f, long off, int whence)
{
    long base;
    if (f->kind == 5) {
        if (fd_flush(f) < 0)
            return -1;
        if (whence == SEEK_CUR)
            off -= f->rlen - f->rpos;
        f->rpos = f->rlen = 0;
        f->eof = 0;
        f->ungot = 0;
        return __v32_result(__v32_syscall(SYS_lseek, f->fd, (int)off, whence), ESPIPE) < 0 ? -1 : 0;
    }
    if (f->kind != 1)
        return -1;
    base = whence == SEEK_CUR ? f->pos : whence == SEEK_END ? f->vf->len : 0;
    if (base + off < 0)
        return -1;
    f->pos = (int)(base + off);
    f->eof = 0;
    f->ungot = 0;
    return 0;
}

static long ftell_u(FILE *f)
{
    if (f->kind == 5) {
        int at = __v32_result(__v32_syscall(SYS_lseek, f->fd, 0, SEEK_CUR), ESPIPE);
        return at < 0 ? -1 : at - (f->rlen - f->rpos) + f->wlen - (f->ungot != 0);
    }
    return f->kind == 1 ? f->pos - (f->ungot != 0) : -1;
}
static void rewind_u(FILE *f)
{
    if (f->kind == 1)
        vf_sync(f->vf);                 /* a file kept open for good (a score file) is written back here */
    fseek(f, 0, SEEK_SET);
    f->err = 0;
}
int fgetpos(FILE *f, fpos_t *pos) { *pos = (int)ftell(f); return *pos < 0 ? -1 : 0; }
int fsetpos(FILE *f, const fpos_t *pos) { return fseek(f, *pos, SEEK_SET); }
int feof(FILE *f) { return f->eof; }
int ferror(FILE *f) { return f->err; }
void clearerr(FILE *f) { f->eof = f->err = 0; }
static int setvbuf_u(FILE *f, char *buf, int mode, size_t size)
{
    (void)buf;
    (void)size;
    if (f->kind == 5 || f->kind == 2 || f->kind == 3) {
        if (f->kind == 5) {
            fd_flush(f);
            f->bmode = mode;
        }
    }
    return 0;
}

static int remove_u(const char *path)
{
    struct __v32_vfile *vf = vf_find(path);
    int r = -1;
    if (!vf && !store && __v32_have_kernel())
        return __v32_result(__v32_syscall(SYS_unlink, (int)path, 0, 0), ENOENT);
    if (vf && !vf->persist) {
        vf_drop(vf);
        return 0;
    }
    if (vf)
        vf_drop(vf);
    if (store)
        return store->erase(path);
    errno = ENOENT;
    return r;
}

static int rename_u(const char *from, const char *to)
{
    struct __v32_vfile *vf = vf_find(from), *old;
    char *name;
    if (!vf && !store && __v32_have_kernel())
        return __v32_result(__v32_syscall(SYS_rename, (int)from, (int)to, 0), ENOENT);
    if (store && (!vf || vf->persist)) {
        int r;
        if (vf && vf_sync(vf) < 0)
            return -1;
        r = store->rename(from, to);
        if (r == 0) {
            if (vf)
                vf_drop(vf);
            if ((old = vf_find(to)) != NULL)
                vf_drop(old);
        }
        return r;
    }
    if (!vf) {
        errno = ENOENT;
        return -1;
    }
    old = vf_find(to);
    if (old && old != vf)
        vf_drop(old);
    name = strdup(to);
    if (!name) {
        errno = ENOMEM;
        return -1;
    }
    free(vf->name);
    vf->name = name;
    return 0;
}

/* the length of a file in words, or -1 if there is no such file (memory files first, then the backing store) */
int __v32_file_size(const char *path)
{
    struct __v32_vfile *vf = vf_find(path);
    if (vf)
        return vf->len;
    return store ? store->size(path) : -1;
}

static void perror_u(const char *s)
{
    if (s && *s)
        fprintf(stderr, "%s: ", s);
    fprintf(stderr, "%s\n", strerror(errno));
}

/* ------------------------------------------------------- floating point text
 * A float is mant * 2^exp exactly.  Its decimal digits are computed exactly too, with a small bignum (base 10000, least
 * significant limb first): for exp >= 0 the integer mant*2^exp, for exp < 0 the integer mant*5^k that is the value times 10^k. */

#define NLIMB 48

/* digits of v (finite, non-negative) as an integer: returns how many, *k such that v = digits * 10^-k */
static int fp_digits(float v, char *digits, int *k)
{
    float tmp = v;
    unsigned bits = *(unsigned *)&tmp;
    int e = (int)((bits >> 23) & 0xFF);
    unsigned m = bits & 0x7FFFFF;
    int limb[NLIMB];
    int nl = 2, i, j, mul, steps;
    char rev[NLIMB * 4 + 4];
    int n = 0;
    if (e == 0) e = 1; else m |= 0x800000;
    e -= 150;
    limb[0] = (int)(m % 10000u);
    limb[1] = (int)(m / 10000u);
    *k = 0;
    if (m == 0) {
        digits[0] = '0';
        return 1;
    }
    if (e > 0) { mul = 2; steps = e; } else { mul = 5; steps = -e; *k = -e; }
    for (i = 0; i < steps; i++) {
        int carry = 0;
        for (j = 0; j < nl; j++) {
            int t = limb[j] * mul + carry;
            limb[j] = t % 10000;
            carry = t / 10000;
        }
        if (carry)
            limb[nl++] = carry;
    }
    for (j = 0; j < nl; j++) {
        int t = limb[j];
        for (i = 0; i < 4; i++) {
            rev[n++] = (char)('0' + t % 10);
            t /= 10;
        }
    }
    while (n > 1 && rev[n - 1] == '0')
        n--;
    for (i = 0; i < n; i++)
        digits[i] = rev[n - 1 - i];
    return n;
}

/* keep the first `cut` digits of d[0..len) rounding half to even; returns the new length (which may grow by one) */
static int fp_round(char *d, int len, int cut)
{
    int up = 0, i;
    if (cut >= len)
        return len;
    if (cut < 0)
        cut = 0;
    if (d[cut] > '5') {
        up = 1;
    } else if (d[cut] == '5') {
        int rest = 0;
        for (i = cut + 1; i < len; i++)
            if (d[i] != '0')
                rest = 1;
        up = rest || (cut > 0 && ((d[cut - 1] - '0') & 1));
    }
    len = cut;
    if (up) {
        for (i = cut - 1; i >= 0; i--) {
            if (d[i] == '9') {
                d[i] = '0';
            } else {
                d[i]++;
                break;
            }
        }
        if (i < 0) {                /* 99.9 -> 100.0: a new leading digit */
            memmove(d + 1, d, len);
            d[0] = '1';
            len++;
        }
    }
    return len;
}

typedef struct {
    int (*put)(void *ctx, int c);
    void *ctx;
    int count;
} out_t;

static void emit(out_t *o, int c)
{
    o->put(o->ctx, c);
    o->count++;
}

static void pad(out_t *o, int c, int n)
{
    while (n-- > 0)
        emit(o, c);
}

/* writes a number's pieces: sign/prefix, zeros, digits, with the field width and flags */
static void field(out_t *o, const char *prefix, int nprefix, const char *body, int nbody, int zeros, int width, int left, int zero_pad)
{
    int total = nprefix + zeros + nbody, i;
    if (!left && !zero_pad)
        pad(o, ' ', width - total);
    for (i = 0; i < nprefix; i++)
        emit(o, prefix[i]);
    if (!left && zero_pad)
        pad(o, '0', width - total);
    pad(o, '0', zeros);
    for (i = 0; i < nbody; i++)
        emit(o, body[i]);
    if (left)
        pad(o, ' ', width - total);
}

/* d[0..len) with the decimal point k digits from the right (len >= k+1) -> "ddd.ddd" with prec decimals */
static int fmt_f(char *body, char *d, int len, int k, int prec, int alt)
{
    int n = 0, i, ip;
    if (k > prec) {
        len = fp_round(d, len, len - (k - prec));
        k = prec;
    }
    ip = len - k;
    for (i = 0; i < ip; i++)
        body[n++] = d[i];
    if (prec > 0 || alt)
        body[n++] = '.';
    for (i = 0; i < k; i++)
        body[n++] = d[ip + i];
    for (; i < prec; i++)
        body[n++] = '0';
    return n;
}

/* -> "d.ddde+XX" with prec decimals */
static int fmt_e(char *body, char *d, int len, int k, int prec, int alt, int upper)
{
    int f = 0, x, n = 0, i, slen;
    char *sd;
    while (f < len - 1 && d[f] == '0')
        f++;
    x = (len - k - 1) - f;
    sd = d + f;
    slen = len - f;
    if (slen == 1 && sd[0] == '0') {
        x = 0;
    } else {
        slen = fp_round(sd, slen, prec + 1);
        if (slen > prec + 1) {              /* 9.99 -> 10.0: one more power of ten */
            x++;
            slen = prec + 1;
        }
    }
    body[n++] = sd[0];
    if (prec > 0 || alt)
        body[n++] = '.';
    for (i = 1; i <= prec; i++)
        body[n++] = i < slen ? sd[i] : '0';
    body[n++] = upper ? 'E' : 'e';
    body[n++] = x < 0 ? '-' : '+';
    if (x < 0)
        x = -x;
    if (x >= 100)
        body[n++] = (char)('0' + x / 100);
    body[n++] = (char)('0' + (x / 10) % 10);
    body[n++] = (char)('0' + x % 10);
    return n;
}

/* %g: drop the trailing zeros of the fraction */
static int strip_zeros(char *body, int n)
{
    int e = n, m, i;
    for (i = 0; i < n; i++)
        if (body[i] == 'e' || body[i] == 'E') {
            e = i;
            break;
        }
    m = e;
    for (i = 0; i < m; i++)
        if (body[i] == '.')
            break;
    if (i == m)
        return n;
    while (m > i + 1 && body[m - 1] == '0')
        m--;
    if (m == i + 1)
        m--;                                /* no fraction left: no point either */
    memmove(body + m, body + e, n - e);
    return m + (n - e);
}

/* %a: hexadecimal floating point, 0x1.8p+1.  Like glibc, a float is shown as the double it converts to (a normalised
 * value with at most 6 hexadecimal digits); a denormal float is normalised.  A precision rounds half to even. */
static void format_hex_float(out_t *o, unsigned bits, int prec, int plus, int space, int alt, int width, int left, int zero_pad, int upper)
{
    char prefix[4];
    char body[48 + 64];
    int np = 0, n = 0, e, lead;
    unsigned m = bits & 0x7FFFFF, frac;
    static const char lo[] = "0123456789abcdef", up[] = "0123456789ABCDEF";
    const char *hex = upper ? up : lo;

    if (bits >> 31)
        prefix[np++] = '-';
    else if (plus)
        prefix[np++] = '+';
    else if (space)
        prefix[np++] = ' ';
    prefix[np++] = '0';
    prefix[np++] = upper ? 'X' : 'x';
    if (prec > 80)
        prec = 80;
    e = (int)((bits >> 23) & 0xFF);
    if (e == 0 && m == 0) {
        lead = 0;
        frac = 0;
        e = 0;
    } else {
        if (e == 0) {                       /* denormal: normalise */
            e = -126;
            while (!(m & 0x800000)) {
                m <<= 1;
                e--;
            }
            m &= 0x7FFFFF;
        } else {
            e -= 127;
        }
        lead = 1;
        frac = m << 1;                      /* 24 bits: six hexadecimal digits */
    }
    if (prec >= 0 && prec < 6) {
        unsigned drop = 24 - 4 * (unsigned)prec, rest = frac & ((1u << drop) - 1), half = 1u << (drop - 1);
        unsigned kept = frac >> drop;
        if (rest > half || (rest == half && ((prec ? kept : (unsigned)lead) & 1))) {
            kept++;
            if (prec == 0 || (kept >> (4 * prec))) {       /* carried out of the fraction into the leading digit */
                kept = prec ? kept & ((1u << (4 * prec)) - 1) : 0;
                lead++;
            }
        }
        frac = kept << drop;
    }
    {
        int ndig = prec < 0 ? 6 : prec, k, digits[6];
        for (k = 0; k < 6; k++)
            digits[k] = (int)((frac >> (20 - 4 * k)) & 15);
        if (prec < 0)
            while (ndig > 0 && digits[ndig - 1] == 0)      /* the shortest exact form */
                ndig--;
        body[n++] = (char)('0' + lead);
        if (ndig > 0 || alt)
            body[n++] = '.';
        for (k = 0; k < ndig; k++)
            body[n++] = k < 6 ? hex[digits[k]] : '0';
    }
    body[n++] = upper ? 'P' : 'p';
    body[n++] = e < 0 ? '-' : '+';
    if (e < 0)
        e = -e;
    if (e >= 100)
        body[n++] = (char)('0' + e / 100);
    if (e >= 10)
        body[n++] = (char)('0' + (e / 10) % 10);
    body[n++] = (char)('0' + e % 10);
    field(o, prefix, np, body, n, 0, width, left, zero_pad);
}

static void format_float(out_t *o, float v, int conv, int prec, int plus, int space, int alt, int width, int left, int zero_pad)
{
    char sign[2];
    int nsign = 0, k, len, n, upper = conv == 'F' || conv == 'E' || conv == 'G' || conv == 'A';
    char d[NLIMB * 4 + 8];
    char body[NLIMB * 4 + 40];
    unsigned bits = *(unsigned *)&v;
    int lower = upper ? conv + 32 : conv;

    if (bits >> 31)
        sign[nsign++] = '-';
    else if (plus)
        sign[nsign++] = '+';
    else if (space)
        sign[nsign++] = ' ';
    if (((bits >> 23) & 0xFF) == 0xFF) {
        const char *t = (bits & 0x7FFFFF) ? (upper ? "NAN" : "nan") : (upper ? "INF" : "inf");
        field(o, sign, nsign, t, 3, 0, width, left, 0);
        return;
    }
    if (conv == 'a' || conv == 'A') {
        format_hex_float(o, bits, prec, plus, space, alt, width, left, zero_pad, conv == 'A');
        return;
    }
    if (prec < 0)
        prec = 6;
    bits &= 0x7FFFFFFFu;
    v = *(float *)&bits;
    len = fp_digits(v, d, &k);
    if (len < k + 1) {                      /* leading zeros so that there is an integer digit */
        int z = k + 1 - len;
        memmove(d + z, d, len);
        memset(d, '0', z);
        len = k + 1;
    }
    if (lower == 'g') {
        int p = prec == 0 ? 1 : prec, f = 0, x, l2;
        char t[NLIMB * 4 + 8];
        memcpy(t, d, len);
        while (f < len - 1 && t[f] == '0')
            f++;
        x = (len - k - 1) - f;
        if (len - f == 1 && t[f] == '0') {
            x = 0;
        } else {
            l2 = fp_round(t + f, len - f, p);
            if (l2 > p)
                x++;
        }
        if (x < -4 || x >= p)
            n = fmt_e(body, d, len, k, p - 1, alt, upper);
        else
            n = fmt_f(body, d, len, k, p - 1 - x, alt);
        if (!alt)
            n = strip_zeros(body, n);
    } else if (lower == 'e') {
        n = fmt_e(body, d, len, k, prec, alt, upper);
    } else {
        n = fmt_f(body, d, len, k, prec, alt);
    }
    field(o, sign, nsign, body, n, 0, width, left, zero_pad);
}

/* ----------------------------------------------------------------- printf */

static void format_int(out_t *o, unsigned mag, int neg, int conv, int prec, int plus, int space, int alt,
                       int width, int left, int zero_pad)
{
    char digits[40];
    char prefix[3];
    int nd = 0, np = 0, base = 10, zeros = 0, upper = conv == 'X';
    const char *set = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    if (conv == 'x' || conv == 'X') base = 16;
    else if (conv == 'o') base = 8;
    if (conv == 'd' || conv == 'i') {
        if (neg) prefix[np++] = '-';
        else if (plus) prefix[np++] = '+';
        else if (space) prefix[np++] = ' ';
    }
    if (mag == 0 && prec == 0) {
        nd = 0;
    } else {
        do {
            digits[nd++] = set[mag % (unsigned)base];
            mag /= (unsigned)base;
        } while (mag);
    }
    if (alt && base == 16 && nd && !(nd == 1 && digits[0] == '0')) {
        prefix[np++] = '0';
        prefix[np++] = upper ? 'X' : 'x';
    }
    if (prec > nd)
        zeros = prec - nd;
    if (alt && base == 8 && (nd == 0 || (digits[nd - 1] != '0' && zeros == 0)))
        zeros = 1;
    {
        int i;
        char body[40];
        for (i = 0; i < nd; i++)
            body[i] = digits[nd - 1 - i];
        field(o, prefix, np, body, nd, zeros, width, left, zero_pad && prec < 0 && !left);
    }
}

#if defined(__V32CC_LONG_LONG__) && __V32CC_LONG_LONG__ == 64
/* --long-long=64 builds: %lld, %llu, %llx, %jd ... read a two-word value. */
#define V32_LL64 1
static void format_ll(out_t *o, unsigned long long mag, int neg, int conv, int prec, int plus, int space, int alt,
                      int width, int left, int zero_pad)
{
    char digits[72];
    char prefix[3];
    char body[72];
    int nd = 0, np = 0, zeros = 0, upper = conv == 'X', i;
    unsigned base = 10;
    const char *set = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    if (conv == 'x' || conv == 'X') base = 16;
    else if (conv == 'o') base = 8;
    if (conv == 'd' || conv == 'i') {
        if (neg) prefix[np++] = '-';
        else if (plus) prefix[np++] = '+';
        else if (space) prefix[np++] = ' ';
    }
    if (!(mag == 0 && prec == 0)) {
        do {
            /* peel digits with 32-bit arithmetic once the value fits a word */
            if ((unsigned)(mag >> 32) == 0) {
                unsigned m = (unsigned)mag;
                do {
                    digits[nd++] = set[m % base];
                    m /= base;
                } while (m);
                break;
            }
            digits[nd++] = set[(unsigned)(mag % base)];
            mag /= base;
        } while (mag);
    }
    if (alt && base == 16 && nd && !(nd == 1 && digits[0] == '0')) {
        prefix[np++] = '0';
        prefix[np++] = upper ? 'X' : 'x';
    }
    if (prec > nd)
        zeros = prec - nd;
    if (alt && base == 8 && (nd == 0 || (digits[nd - 1] != '0' && zeros == 0)))
        zeros = 1;
    for (i = 0; i < nd; i++)
        body[i] = digits[nd - 1 - i];
    field(o, prefix, np, body, nd, zeros, width, left, zero_pad && prec < 0 && !left);
}
#endif

static void vformat(out_t *o, const char *fmt, va_list ap)
{
    for (; *fmt; fmt++) {
        int left = 0, plus = 0, space = 0, alt = 0, zero = 0, width = 0, prec = -1;
        int conv;
        if (*fmt != '%') {
            emit(o, *fmt);
            continue;
        }
        fmt++;
        for (;; fmt++) {
            if (*fmt == '-') left = 1;
            else if (*fmt == '+') plus = 1;
            else if (*fmt == ' ') space = 1;
            else if (*fmt == '#') alt = 1;
            else if (*fmt == '0') zero = 1;
            else break;
        }
        if (*fmt == '*') {
            width = va_arg(ap, int);
            if (width < 0) {
                left = 1;
                width = -width;
            }
            fmt++;
        } else {
            while (*fmt >= '0' && *fmt <= '9')
                width = width * 10 + (*fmt++ - '0');
        }
        if (*fmt == '.') {
            fmt++;
            prec = 0;
            if (*fmt == '*') {
                prec = va_arg(ap, int);
                fmt++;
            } else {
                while (*fmt >= '0' && *fmt <= '9')
                    prec = prec * 10 + (*fmt++ - '0');
            }
        }
#ifdef V32_LL64
        {
            int nl = 0, wide = 0;
            while (*fmt == 'h' || *fmt == 'l' || *fmt == 'z' || *fmt == 't' || *fmt == 'j' || *fmt == 'L' || *fmt == 'q') {
                if (*fmt == 'l') nl++;
                else if (*fmt == 'j' || *fmt == 'q') wide = 1;
                fmt++;
            }
            if (nl >= 2) wide = 1;
            conv = *fmt;
            if (!conv)
                break;
            if (wide && (conv == 'd' || conv == 'i')) {
                long long v = va_arg(ap, long long);
                format_ll(o, v < 0 ? -(unsigned long long)v : (unsigned long long)v, v < 0, conv, prec, plus, space, 0,
                          width, left, zero);
                continue;
            }
            if (wide && (conv == 'u' || conv == 'x' || conv == 'X' || conv == 'o')) {
                unsigned long long v = va_arg(ap, unsigned long long);
                format_ll(o, v, 0, conv, prec, 0, 0, alt, width, left, zero);
                continue;
            }
            if (wide && conv == 'n') {
                long long *p = va_arg(ap, long long *);
                *p = o->count;
                continue;
            }
        }
#else
        while (*fmt == 'h' || *fmt == 'l' || *fmt == 'z' || *fmt == 't' || *fmt == 'j' || *fmt == 'L' || *fmt == 'q')
            fmt++;
        conv = *fmt;
        if (!conv)
            break;
#endif
        switch (conv) {
        case 'd': case 'i': {
            int v = va_arg(ap, int);
            format_int(o, v < 0 ? -(unsigned)v : (unsigned)v, v < 0, conv, prec, plus, space, 0, width, left, zero);
            break;
        }
        case 'u': case 'x': case 'X': case 'o': {
            unsigned v = va_arg(ap, unsigned);
            format_int(o, v, 0, conv, prec, 0, 0, alt, width, left, zero);
            break;
        }
        case 'p': {
            unsigned v = (unsigned)va_arg(ap, void *);
            format_int(o, v, 0, 'x', prec, 0, 0, 1, width, left, 0);
            break;
        }
        case 'c': {
            char c = (char)va_arg(ap, int);
            field(o, "", 0, &c, 1, 0, width, left, 0);
            break;
        }
        case 's': {
            const char *s = va_arg(ap, const char *);
            int n;
            if (!s)
                s = "(null)";
            n = prec >= 0 ? (int)strnlen(s, prec) : (int)strlen(s);
            field(o, "", 0, s, n, 0, width, left, 0);
            break;
        }
        case 'f': case 'F': case 'e': case 'E': case 'g': case 'G': case 'a': case 'A': {
            float v = va_arg(ap, double);
            format_float(o, v, conv, prec, plus, space, alt, width, left, zero && !left);
            break;
        }
        case 'n': {
            int *p = va_arg(ap, int *);
            *p = o->count;
            break;
        }
        case '%':
            emit(o, '%');
            break;
        default:
            emit(o, '%');
            emit(o, conv);
            break;
        }
    }
}

static int file_put(void *ctx, int c)
{
    return fputc_u(c, (FILE *)ctx);       /* vfprintf holds the stream's lock */
}

typedef struct {
    char *buf;
    size_t cap;
    size_t n;
} str_sink;

static int str_put(void *ctx, int c)
{
    str_sink *s = (str_sink *)ctx;
    if (s->n + 1 < s->cap)
        s->buf[s->n] = (char)c;
    s->n++;
    return c;
}

static int vfprintf_u(FILE *f, const char *fmt, va_list ap)
{
    out_t o;
    o.put = file_put;
    o.ctx = f;
    o.count = 0;
    vformat(&o, fmt, ap);
    return o.count;
}

int vsnprintf(char *buf, size_t n, const char *fmt, va_list ap)
{
    str_sink s;
    out_t o;
    s.buf = buf;
    s.cap = n;
    s.n = 0;
    o.put = str_put;
    o.ctx = &s;
    o.count = 0;
    vformat(&o, fmt, ap);
    if (n)
        buf[s.n < n ? s.n : n - 1] = 0;
    return o.count;
}

int vsprintf(char *buf, const char *fmt, va_list ap)
{
    return vsnprintf(buf, 0x7FFFFFFF, fmt, ap);
}

int vprintf(const char *fmt, va_list ap)
{
    return vfprintf(stdout, fmt, ap);
}

int printf(const char *fmt, ...)
{
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vfprintf(stdout, fmt, ap);
    va_end(ap);
    return n;
}

int fprintf(FILE *f, const char *fmt, ...)
{
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vfprintf(f, fmt, ap);
    va_end(ap);
    return n;
}

int sprintf(char *buf, const char *fmt, ...)
{
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vsnprintf(buf, 0x7FFFFFFF, fmt, ap);
    va_end(ap);
    return n;
}

int snprintf(char *buf, size_t size, const char *fmt, ...)
{
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vsnprintf(buf, size, fmt, ap);
    va_end(ap);
    return n;
}

void setbuf(FILE *f, char *buf) { (void)f; (void)buf; }

/* ------------------------------------------------------------- extras */

static ssize_t getdelim_u(char **line, size_t *n, int delim, FILE *f)
{
    size_t len = 0;
    int c;
    if (!line || !n) {
        errno = EINVAL;
        return -1;
    }
    if (!*line || *n == 0) {
        *n = 120;
        *line = (char *)malloc(*n);
        if (!*line)
            return -1;
    }
    while ((c = fgetc_u(f)) != EOF) {
        if (len + 2 > *n) {
            char *p = (char *)realloc(*line, *n * 2);
            if (!p)
                return -1;
            *line = p;
            *n *= 2;
        }
        (*line)[len++] = (char)c;
        if (c == delim)
            break;
    }
    if (len == 0)
        return -1;
    (*line)[len] = 0;
    return (ssize_t)len;
}

ssize_t getline(char **line, size_t *n, FILE *f) { return getdelim(line, n, '\n', f); }

int vdprintf(int fd, const char *fmt, va_list ap)
{
    va_list ap2;
    int n;
    char *buf;
    va_copy(ap2, ap);
    n = vsnprintf(NULL, 0, fmt, ap2);
    va_end(ap2);
    buf = (char *)malloc((size_t)n + 1);
    if (!buf)
        return -1;
    vsnprintf(buf, (size_t)n + 1, fmt, ap);
    n = n > 0 && __v32_result(__v32_syscall(SYS_write, fd, (int)buf, n), EIO) < 0 ? -1 : n;
    free(buf);
    return n;
}

int dprintf(int fd, const char *fmt, ...)
{
    va_list ap;
    int r;
    va_start(ap, fmt);
    r = vdprintf(fd, fmt, ap);
    va_end(ap);
    return r;
}

int fseeko(FILE *f, off_t off, int whence) { return fseek(f, off, whence); }
off_t ftello(FILE *f) { return (off_t)ftell(f); }
int getc_unlocked(FILE *f) { return fgetc_u(f); }
int putc_unlocked(int c, FILE *f) { return fputc_u(c, f); }
int getchar_unlocked(void) { return fgetc_u(stdin); }
int putchar_unlocked(int c) { return fputc_u(c, stdout); }

char *tmpnam(char *s)
{
    static char name[L_tmpnam];
    static int counter;
    char *p = s ? s : name;
    snprintf(p, L_tmpnam, "/tmp/tmp%d", ++counter);
    return p;
}

/* freopen: the stream is closed (errors ignored), then path is opened with fopen and the result takes over the same FILE object.
 * A null path (change the mode of the open file) is not supported: NULL with EINVAL. */
static FILE *freopen_u(const char *path, const char *mode, FILE *f)
{
    FILE *n;
    if (!path) {
        errno = EINVAL;
        return NULL;
    }
    fclose(f);
    n = fopen(path, mode);
    if (!n)
        return NULL;
    if (n != f) {
        int lk0 = f->__lock[0], lk1 = f->__lock[1], lk2 = f->__lock[2];    /* the caller holds f's lock */
        *f = *n;
        f->__lock[0] = lk0;
        f->__lock[1] = lk1;
        f->__lock[2] = lk2;
        n->kind = 0;                        /* the slot fopen took is free again; f owns what it had */
    }
    return f;
}

FILE *tmpfile(void)
{
    char name[L_tmpnam];
    FILE *f;
    tmpnam(name);
    f = fopen(name, "w+");
    if (f)
        remove(name);
    return f;
}

/* ------------------------------------------------------------- locking
 * Once there is a second thread (v32lock.h) every stream operation holds the stream's own recursive lock, and whatever opens, closes,
 * names or removes files holds __v32_files_lock as well.  One lock per stream, not one for all: a thread waiting in fgets(stdin)
 * must not stop another one's printf.  The *_unlocked functions take no lock. */
int __v32_files_lock[3];

#define LOCKED(lk, type, call) { type r_; int t_ = V32_RLOCK(lk); r_ = call; V32_RUNLOCK(lk, t_); return r_; }
#define LOCKED_VOID(lk, call)  { int t_ = V32_RLOCK(lk); call; V32_RUNLOCK(lk, t_); }

int fputc(int c, FILE *f) LOCKED(f->__lock, int, fputc_u(c, f))
int fputs(const char *s, FILE *f) LOCKED(f->__lock, int, fputs_u(s, f))
int puts(const char *s) LOCKED(stdout->__lock, int, puts_u(s))
int fgetc(FILE *f) LOCKED(f->__lock, int, fgetc_u(f))
int ungetc(int c, FILE *f) LOCKED(f->__lock, int, ungetc_u(c, f))
char *fgets(char *buf, int n, FILE *f) LOCKED(f->__lock, char *, fgets_u(buf, n, f))
size_t fread(void *buf, size_t size, size_t count, FILE *f) LOCKED(f->__lock, size_t, fread_u(buf, size, count, f))
size_t fwrite(const void *buf, size_t size, size_t count, FILE *f) LOCKED(f->__lock, size_t, fwrite_u(buf, size, count, f))
int fseek(FILE *f, long off, int whence) LOCKED(f->__lock, int, fseek_u(f, off, whence))
long ftell(FILE *f) LOCKED(f->__lock, long, ftell_u(f))
void rewind(FILE *f) LOCKED_VOID(f->__lock, rewind_u(f))
int setvbuf(FILE *f, char *buf, int mode, size_t size) LOCKED(f->__lock, int, setvbuf_u(f, buf, mode, size))
int vfprintf(FILE *f, const char *fmt, va_list ap) LOCKED(f->__lock, int, vfprintf_u(f, fmt, ap))
ssize_t getdelim(char **line, size_t *n, int delim, FILE *f) LOCKED(f->__lock, ssize_t, getdelim_u(line, n, delim, f))
void perror(const char *s) LOCKED_VOID(stderr->__lock, perror_u(s))
FILE *fopen(const char *path, const char *mode) LOCKED(__v32_files_lock, FILE *, fopen_u(path, mode))
FILE *fdopen(int fd, const char *mode) LOCKED(__v32_files_lock, FILE *, fdopen_u(fd, mode))
int remove(const char *path) LOCKED(__v32_files_lock, int, remove_u(path))
int rename(const char *from, const char *to) LOCKED(__v32_files_lock, int, rename_u(from, to))

int fflush(FILE *f)
{
    int r, t;
    if (!f) {
        t = V32_RLOCK(__v32_files_lock);
        r = fflush_u(NULL);                     /* fd_flush_all locks each stream it writes */
        V32_RUNLOCK(__v32_files_lock, t);
        return r;
    }
    LOCKED(f->__lock, int, fflush_u(f))
}

int fclose(FILE *f)
{
    int r, t = V32_RLOCK(__v32_files_lock), u = V32_RLOCK(f->__lock);
    r = fclose_u(f);
    V32_RUNLOCK(f->__lock, u);
    V32_RUNLOCK(__v32_files_lock, t);
    return r;
}

FILE *freopen(const char *path, const char *mode, FILE *f)
{
    FILE *r;
    int t = V32_RLOCK(__v32_files_lock), u = V32_RLOCK(f->__lock);
    r = freopen_u(path, mode, f);
    V32_RUNLOCK(f->__lock, u);
    V32_RUNLOCK(__v32_files_lock, t);
    return r;
}

/* scanf.c reads under the stream's lock it took itself */
int __v32_fgetc_u(FILE *f) { return fgetc_u(f); }
int __v32_ungetc_u(int c, FILE *f) { return ungetc_u(c, f); }

/* in the child of a fork in a threaded program (pthread.c): no other thread is left to let go of a lock */
void __v32_stdio_after_fork(void)
{
    int i;
    for (i = 0; i < 3; i++)
        __v32_stdio[i].__lock[0] = __v32_stdio[i].__lock[1] = __v32_stdio[i].__lock[2] = 0;
    for (i = 0; i < NFILES; i++)
        files[i].__lock[0] = files[i].__lock[1] = files[i].__lock[2] = 0;
    __v32_files_lock[0] = __v32_files_lock[1] = __v32_files_lock[2] = 0;
}
