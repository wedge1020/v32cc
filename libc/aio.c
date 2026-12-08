/* aio.c -- <aio.h> over threads.  A request goes on a queue; up to AIO_THREADS helpers take requests off it and block in read() or write().
 *
 * A signal handler may start the next request (the usual way to use SIGEV_SIGNAL).  Two things make that safe: the queue's lock is only ever held
 * with every signal blocked, and a helper counts itself free BEFORE it sends the signal, so the new request finds it and no thread has to be
 * created (which allocates) from inside the handler.  The helpers block every signal: the program's own threads take them. */
#include <aio.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/syscall.h>

int __v32_syscall(int n, int a, int b, int c);

#define AIO_THREADS 4
#define AIO_STACK   2048
#define OP_READ     1
#define OP_WRITE    2

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t work = PTHREAD_COND_INITIALIZER;
static pthread_mutex_t file_lock = PTHREAD_MUTEX_INITIALIZER;  /* the seek, transfer and seek back of a regular file */
static struct aiocb *head, *tail;               /* waiting, in order */
static struct aiocb *running[AIO_THREADS];
static int nthreads, nfree, queued;             /* nfree: helpers waiting for a request, or on the way to */
static int done_count;                          /* aio_suspend waits for this to change */
static pid_t owner;                             /* the process the helpers belong to: a fork's child has none */

static void block_all(sigset_t *old)
{
    sigset_t all;
    sigfillset(&all);
    pthread_sigmask(SIG_BLOCK, &all, old);
}

static void notify(const struct sigevent *ev)
{
    if (ev->sigev_notify == SIGEV_SIGNAL && ev->sigev_signo > 0)
        kill(getpid(), ev->sigev_signo);
    else if (ev->sigev_notify == SIGEV_THREAD && ev->sigev_notify_function)
        ev->sigev_notify_function(ev->sigev_value);
}

static ssize_t transfer(struct aiocb *cb)
{
    struct stat st;
    off_t was;
    ssize_t n;

    if (fstat(cb->aio_fildes, &st) != 0 || !S_ISREG(st.st_mode)) {
        if (cb->__op == OP_READ)
            return read(cb->aio_fildes, (void *)cb->aio_buf, cb->aio_nbytes);
        return write(cb->aio_fildes, (const void *)cb->aio_buf, cb->aio_nbytes);
    }
    pthread_mutex_lock(&file_lock);
    was = lseek(cb->aio_fildes, 0, SEEK_CUR);
    n = -1;
    if (lseek(cb->aio_fildes, cb->aio_offset, SEEK_SET) >= 0) {
        if (cb->__op == OP_READ)
            n = read(cb->aio_fildes, (void *)cb->aio_buf, cb->aio_nbytes);
        else
            n = write(cb->aio_fildes, (const void *)cb->aio_buf, cb->aio_nbytes);
    }
    if (was >= 0) {
        int e = errno;
        lseek(cb->aio_fildes, was, SEEK_SET);
        errno = e;
    }
    pthread_mutex_unlock(&file_lock);
    return n;
}

static void *helper(void *arg)
{
    int me = (int)arg, e;
    struct aiocb *cb;
    struct sigevent ev;
    ssize_t n;

    pthread_mutex_lock(&lock);
    for (;;) {
        while (!head)
            pthread_cond_wait(&work, &lock);
        cb = head;
        head = cb->__next;
        queued--;
        nfree--;
        running[me] = cb;
        pthread_mutex_unlock(&lock);
        n = transfer(cb);
        e = n < 0 ? errno : 0;
        ev = cb->aio_sigevent;                  /* the program may reuse the aiocb the moment it is marked done */
        pthread_mutex_lock(&lock);
        running[me] = NULL;
        cb->__result = n;
        cb->__error = e;
        nfree++;
        done_count++;
        pthread_mutex_unlock(&lock);
        __v32_syscall(SYS_futex_wake, (int)&done_count, 0x7fffffff, 0);
        notify(&ev);
        pthread_mutex_lock(&lock);
    }
    return NULL;
}

static int start_helper(void)                   /* with the lock held and signals blocked (the new thread inherits that) */
{
    pthread_attr_t attr;
    pthread_t t;
    int r;

    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, AIO_STACK);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    r = pthread_create(&t, &attr, helper, (void *)nthreads);
    if (r == 0) {
        nthreads++;
        nfree++;
    }
    return r;
}

static int submit(struct aiocb *cb, int op)
{
    sigset_t old;
    int i, r = 0;

    if (fcntl(cb->aio_fildes, F_GETFD) < 0)
        return -1;                              /* EBADF, or no kernel */
    block_all(&old);
    if (owner != getpid()) {                    /* the first request, or the first one after a fork: start from nothing */
        owner = getpid();
        lock.__state = file_lock.__state = 0;
        head = tail = NULL;
        nthreads = nfree = queued = 0;
        for (i = 0; i < AIO_THREADS; i++)
            running[i] = NULL;
    }
    pthread_mutex_lock(&lock);
    if (queued >= nfree && nthreads < AIO_THREADS)
        r = start_helper();
    if (nthreads == 0) {
        pthread_mutex_unlock(&lock);
        pthread_sigmask(SIG_SETMASK, &old, NULL);
        errno = r ? r : EAGAIN;
        return -1;
    }
    cb->__op = op;
    cb->__error = EINPROGRESS;
    cb->__result = -1;
    cb->__next = NULL;
    if (head)
        tail->__next = cb;
    else
        head = cb;
    tail = cb;
    queued++;
    pthread_cond_signal(&work);
    pthread_mutex_unlock(&lock);
    pthread_sigmask(SIG_SETMASK, &old, NULL);
    return 0;
}

int aio_read(struct aiocb *cb)  { return submit(cb, OP_READ); }
int aio_write(struct aiocb *cb) { return submit(cb, OP_WRITE); }

int aio_error(const struct aiocb *cb)
{
    return cb->__error;
}

ssize_t aio_return(struct aiocb *cb)
{
    if (cb->__error == EINPROGRESS) {
        errno = EINVAL;
        return -1;
    }
    return cb->__result;
}

int aio_suspend(const struct aiocb *const list[], int n, const struct timespec *timeout)
{
    int i, seen, ticks = 0, r;

    if (timeout) {
        long t = (long)timeout->tv_sec * 60 + (timeout->tv_nsec / 1000 * 60 + 999999) / 1000000;
        if (timeout->tv_sec > 30000000)
            t = 0x7fffffff;
        ticks = t < 1 ? 1 : (int)t;
    }
    for (;;) {
        seen = done_count;                      /* before looking: a request that ends after this makes the wait return at once */
        for (i = 0; i < n; i++)
            if (list[i] && list[i]->__error != EINPROGRESS)
                return 0;
        r = __v32_syscall(SYS_futex_wait, (int)&done_count, seen, ticks);
        if (r == -ETIMEDOUT) {
            errno = EAGAIN;
            return -1;
        }
        if (r == -EINTR) {
            errno = EINTR;
            return -1;
        }
    }
}

int aio_cancel(int fd, struct aiocb *cb)
{
    struct aiocb **link, *c, *gone = NULL, *last = NULL;
    sigset_t old;
    int i, busy = 0;

    if (fcntl(fd, F_GETFD) < 0)
        return -1;
    if (owner != getpid())
        return AIO_ALLDONE;
    block_all(&old);
    pthread_mutex_lock(&lock);
    for (link = &head; (c = *link) != NULL; ) {
        if (c->aio_fildes == fd && (!cb || c == cb)) {
            *link = c->__next;
            c->__next = gone;
            gone = c;
            queued--;
        } else {
            last = c;
            link = &c->__next;
        }
    }
    tail = last;
    for (i = 0; i < AIO_THREADS; i++)
        if (running[i] && running[i]->aio_fildes == fd && (!cb || running[i] == cb))
            busy = 1;
    pthread_mutex_unlock(&lock);
    pthread_sigmask(SIG_SETMASK, &old, NULL);
    for (i = 0; (c = gone) != NULL; i++) {      /* the cancelled ones end with ECANCELED, and are announced like any other */
        struct sigevent ev = c->aio_sigevent;
        gone = c->__next;
        c->__result = -1;
        c->__error = ECANCELED;
        done_count++;
        __v32_syscall(SYS_futex_wake, (int)&done_count, 0x7fffffff, 0);
        notify(&ev);
    }
    if (busy)
        return AIO_NOTCANCELED;
    return i ? AIO_CANCELED : AIO_ALLDONE;
}
