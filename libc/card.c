/* card.c -- files on the memory card: the backing store (v32_set_store) behind <stdio.h> for programs that call
 * v32_card_use.  Layout and rules: inc/hosted/v32card.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <v32card.h>
#include <memcard.h>

#define CARD_WORDS      262144
#define SIGNATURE_WORDS 20
#define MAGIC           0x56333246      /* "V32F" */
#define VERSION         2
#define ENTRY_WORDS     (V32CARD_NAME_LEN + 2)
#define DIR_START       (SIGNATURE_WORDS + 2)
#define DATA_START      (DIR_START + V32CARD_MAX_FILES * ENTRY_WORDS)

static const char *signature = "V32 FILES";

struct entry {
    int name[V32CARD_NAME_LEN];         /* name[0] == 0: a free entry */
    int start;
    int size;
};
static struct entry dir[V32CARD_MAX_FILES];

int v32_card_state(void)
{
    int on_card[SIGNATURE_WORDS], header[2];
    int i, ours = 1, blank = 1, ended = 0, expected;

    if (!card_is_connected())
        return V32CARD_NONE;
    card_read_data(on_card, 0, SIGNATURE_WORDS);
    for (i = 0; i < SIGNATURE_WORDS; i++) {
        expected = 0;
        if (!ended) {
            expected = signature[i];
            if (expected == 0)
                ended = 1;
        }
        if (on_card[i] != 0)
            blank = 0;
        if (on_card[i] != expected)
            ours = 0;
    }
    if (blank)
        return V32CARD_BLANK;
    if (!ours)
        return V32CARD_FOREIGN;
    card_read_data(header, SIGNATURE_WORDS, 2);
    if (header[0] != MAGIC || header[1] != VERSION)
        return V32CARD_BLANK;
    card_read_data(dir, DIR_START, V32CARD_MAX_FILES * ENTRY_WORDS);
    return V32CARD_READY;
}

static void write_dir(void)
{
    card_write_data(dir, DIR_START, V32CARD_MAX_FILES * ENTRY_WORDS);
}

void v32_card_format(void)
{
    int sig[SIGNATURE_WORDS], header[2];
    int i, ended = 0;

    for (i = 0; i < SIGNATURE_WORDS; i++) {
        sig[i] = 0;
        if (!ended) {
            sig[i] = signature[i];
            if (sig[i] == 0)
                ended = 1;
        }
    }
    memset(dir, 0, sizeof dir);
    header[0] = MAGIC;
    header[1] = VERSION;
    card_write_data(sig, 0, SIGNATURE_WORDS);
    card_write_data(header, SIGNATURE_WORDS, 2);
    write_dir();
}

/* the card, ready to be written (a blank one is formatted): 0, or -1 with errno set */
static int writable_card(void)
{
    int state = v32_card_state();

    if (state == V32CARD_BLANK) {
        v32_card_format();
        return 0;
    }
    if (state == V32CARD_READY)
        return 0;
    errno = state == V32CARD_NONE ? ENODEV : EACCES;
    return -1;
}

static int same_name(const int *entry_name, const char *name)
{
    int i;

    for (i = 0; i < V32CARD_NAME_LEN - 1; i++) {
        if (entry_name[i] != name[i])
            return 0;
        if (name[i] == 0)
            return 1;
    }
    return 1;                                   /* names are cut to V32CARD_NAME_LEN - 1 characters */
}

/* the directory must have been read (state READY) */
static int lookup(const char *name)
{
    int i;

    for (i = 0; i < V32CARD_MAX_FILES; i++)
        if (dir[i].name[0] != 0 && same_name(dir[i].name, name))
            return i;
    return -1;
}

static void set_name(int *entry_name, const char *name)
{
    int i;

    memset(entry_name, 0, V32CARD_NAME_LEN);
    for (i = 0; i < V32CARD_NAME_LEN - 1 && name[i] != 0; i++)
        entry_name[i] = name[i];
}

/* where `size` words fit, not counting entry `skip`'s own room; -1: nowhere */
static int find_room(int size, int skip)
{
    int start = DATA_START, i, moved;

    do {
        moved = 0;
        for (i = 0; i < V32CARD_MAX_FILES; i++) {
            struct entry *e = &dir[i];

            if (i == skip || e->name[0] == 0 || e->size == 0)
                continue;
            if (start < e->start + e->size && e->start < start + size) {
                start = e->start + e->size;
                moved = 1;
            }
        }
    } while (moved);
    return start + size > CARD_WORDS ? -1 : start;
}

int v32_card_free_words(void)
{
    int i, used = 0;

    if (v32_card_state() != V32CARD_READY)
        return CARD_WORDS - DATA_START;
    for (i = 0; i < V32CARD_MAX_FILES; i++)
        if (dir[i].name[0] != 0)
            used += dir[i].size;
    return CARD_WORDS - DATA_START - used;
}

/* the index-th file of this program's card (from 0): its name, as a C string, into name (V32CARD_NAME_LEN words, or
 * NULL), and its size in words; -1 past the last one, or when the card is not this program's */
int v32_card_file(int index, char *name)
{
    int i, k;

    if (index < 0 || v32_card_state() != V32CARD_READY)
        return -1;
    for (i = 0; i < V32CARD_MAX_FILES; i++)
        if (dir[i].name[0] != 0 && index-- == 0) {
            if (name) {
                for (k = 0; k < V32CARD_NAME_LEN - 1 && dir[i].name[k] != 0; k++)
                    name[k] = dir[i].name[k];
                name[k] = 0;
            }
            return dir[i].size;
        }
    return -1;
}

/* ---- the store ---------------------------------------------------------------- */

static int card_load(const char *name, int **data, int *len)
{
    int state = v32_card_state(), index, size;
    int *p;

    if (state == V32CARD_NONE) {
        errno = ENODEV;
        return -1;
    }
    index = state == V32CARD_READY ? lookup(name) : -1;
    if (index < 0)
        return 0;
    size = dir[index].size;
    p = NULL;
    if (size > 0) {
        p = (int *)malloc(size);
        if (!p) {
            errno = ENOMEM;
            return -1;
        }
        card_read_data(p, dir[index].start, size);
    }
    *data = p;
    *len = size;
    return 1;
}

static int card_save(const char *name, const int *data, int len)
{
    int index, start, i;

    if (writable_card() < 0)
        return -1;
    index = lookup(name);
    if (index < 0)
        for (i = 0; i < V32CARD_MAX_FILES && index < 0; i++)
            if (dir[i].name[0] == 0)
                index = i;
    start = index < 0 ? -1 : find_room(len, index);
    if (start < 0) {
        errno = ENOSPC;
        return -1;
    }
    if (len > 0)
        card_write_data((void *)data, start, len);
    set_name(dir[index].name, name);
    dir[index].start = start;
    dir[index].size = len;
    write_dir();
    return 0;
}

static int card_erase(const char *name)
{
    int index;

    if (v32_card_state() != V32CARD_READY || (index = lookup(name)) < 0) {
        errno = ENOENT;
        return -1;
    }
    dir[index].name[0] = 0;
    dir[index].size = 0;
    write_dir();
    return 0;
}

static int card_rename(const char *from, const char *to)
{
    int index, other;

    if (v32_card_state() != V32CARD_READY || (index = lookup(from)) < 0) {
        errno = ENOENT;
        return -1;
    }
    other = lookup(to);
    if (other >= 0 && other != index) {         /* replaces it, as rename does */
        dir[other].name[0] = 0;
        dir[other].size = 0;
    }
    set_name(dir[index].name, to);
    write_dir();
    return 0;
}

static int card_size(const char *name)
{
    int index;

    if (v32_card_state() != V32CARD_READY || (index = lookup(name)) < 0)
        return -1;
    return dir[index].size;
}

static const struct v32_store card_store = { card_load, card_save, card_erase, card_rename, card_size, writable_card };

int v32_card_use(const char *sig)
{
    if (sig)
        signature = sig;
    v32_set_store(&card_store);
    return v32_card_state();
}
