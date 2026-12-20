#ifndef _V32CC_HOSTED_STDIO_H
#define _V32CC_HOSTED_STDIO_H
#include <stddef.h>
#include <stdarg.h>
#include <sys/types.h>

/* Files are in memory.  stdout and stderr call the hook set with v32_set_stdout (one character at a time; nothing
 * is lost or shown without one).  stdin reads from the hook set with v32_set_stdin (-1 at the end).  Other files
 * are created with fopen("w") or registered by the environment with v32_file_add. */
struct __v32_vfile;
typedef struct {
    int kind;                   /* 0 free, 1 memory file, 2 stdout, 3 stderr, 4 stdin, 5 file descriptor */
    int mode;                   /* 1 read, 2 write, 4 append */
    struct __v32_vfile *vf;     /* the file's contents (memory files) */
    int pos;
    int eof, err, ungot;
    int fd;                     /* kind 5: the descriptor (the kernel's) */
    int *buf;                   /* kind 5: the buffer, bcap words, of which ... */
    int bcap, rpos, rlen;       /*   ... rpos..rlen have been read and not used yet, */
    int wlen;                   /*   ... and wlen are waiting to be written */
    int bmode;                  /*   _IOFBF, _IOLBF or _IONBF */
    int pid;                    /*   popen: the child */
    int tty;                    /*   0 not asked yet, 1 the descriptor is a terminal, 2 it is not */
    int __lock[3];              /* once there are threads: the stream's recursive lock (libc/v32lock.h) */
} FILE;
typedef int fpos_t;

extern FILE __v32_stdio[3];
#define stdin  (&__v32_stdio[0])
#define stdout (&__v32_stdio[1])
#define stderr (&__v32_stdio[2])

#define EOF (-1)
#define BUFSIZ 256
#define FILENAME_MAX 256
#define FOPEN_MAX 16
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#define _IOFBF 0
#define _IOLBF 1
#define _IONBF 2

FILE *fopen(const char *path, const char *mode);
FILE *freopen(const char *path, const char *mode, FILE *f);      /* path must not be NULL */
int fclose(FILE *f);
int fflush(FILE *f);
size_t fread(void *buf, size_t size, size_t count, FILE *f);
size_t fwrite(const void *buf, size_t size, size_t count, FILE *f);
int fgetc(FILE *f);
int getc(FILE *f);
int getchar(void);
int ungetc(int c, FILE *f);
char *fgets(char *buf, int n, FILE *f);
int fputc(int c, FILE *f);
int putc(int c, FILE *f);
int putchar(int c);
int fputs(const char *s, FILE *f);
int puts(const char *s);
int fseek(FILE *f, long off, int whence);
long ftell(FILE *f);
void rewind(FILE *f);
int fgetpos(FILE *f, fpos_t *pos);
int fsetpos(FILE *f, const fpos_t *pos);
int feof(FILE *f);
int ferror(FILE *f);
void clearerr(FILE *f);
int remove(const char *path);
int rename(const char *from, const char *to);
void perror(const char *s);
int setvbuf(FILE *f, char *buf, int mode, size_t size);
void setbuf(FILE *f, char *buf);

int fileno(FILE *f);
FILE *fdopen(int fd, const char *mode);
FILE *popen(const char *cmd, const char *mode);
int pclose(FILE *f);
FILE *tmpfile(void);
char *tmpnam(char *s);
#define L_ctermid 9
char *ctermid(char *s);                 /* "/dev/tty" (into s, or a static buffer when s is NULL) */
ssize_t getline(char **line, size_t *n, FILE *f);
ssize_t getdelim(char **line, size_t *n, int delim, FILE *f);
int dprintf(int fd, const char *fmt, ...);
int vdprintf(int fd, const char *fmt, va_list ap);
int fseeko(FILE *f, off_t off, int whence);
off_t ftello(FILE *f);
int getc_unlocked(FILE *f);
int putc_unlocked(int c, FILE *f);
int getchar_unlocked(void);
int putchar_unlocked(int c);
#define P_tmpdir "/tmp"
#define L_tmpnam 32
#define TMP_MAX 10000

int printf(const char *fmt, ...);
int fprintf(FILE *f, const char *fmt, ...);
int sprintf(char *buf, const char *fmt, ...);
int snprintf(char *buf, size_t n, const char *fmt, ...);
int vprintf(const char *fmt, va_list ap);
int vfprintf(FILE *f, const char *fmt, va_list ap);
int vsprintf(char *buf, const char *fmt, va_list ap);
int vsnprintf(char *buf, size_t n, const char *fmt, va_list ap);

int scanf(const char *fmt, ...);
int fscanf(FILE *f, const char *fmt, ...);
int sscanf(const char *s, const char *fmt, ...);
int vscanf(const char *fmt, va_list ap);
int vfscanf(FILE *f, const char *fmt, va_list ap);
int vsscanf(const char *s, const char *fmt, va_list ap);

/* the environment's side */
void v32_set_stdout(void (*put)(int c));        /* stdout and stderr */
void v32_set_stdin(int (*get)(void));
/* A backing store makes files outlive the program (the console's memory card, see card.c; an operating system's disk).
 * A file that is not in memory is looked for there when it is opened, and written back when it is closed, flushed or
 * rewound.  Every function returns 0 for success and -1 for failure with errno set, except load: 1 found (data is
 * malloc'ed and the caller's), 0 there is no such file. */
struct v32_store {
    int (*load)(const char *name, int **data, int *len);
    int (*save)(const char *name, const int *data, int len);
    int (*erase)(const char *name);
    int (*rename)(const char *from, const char *to);
    int (*size)(const char *name);                  /* the file's length in words, or -1 */
    int (*writable)(void);                          /* can files be created? */
};
void v32_set_store(const struct v32_store *s);
void v32_set_flush(void (*flush)(void));        /* called by fflush(stdout), fflush(stderr) and fflush(NULL) */
void v32_file_add(const char *name, const int *data, int len);          /* a file that exists before the program runs */
const int *v32_file_data(const char *name, int *len);                   /* NULL if there is no such file */
void v32_file_sink(const char *name, void (*put)(int c));               /* a file that is written but not kept: put() gets each word */

#endif
