#ifndef _V32CC_HOSTED_V32CARD_H
#define _V32CC_HOSTED_V32CARD_H
/* Files on the console's memory card: after v32_card_use(), fopen/fclose/fflush/rewind/remove/rename/stat work on
 * the card for every file that is not a memory file of the program (see v32_set_store in <stdio.h>).
 *
 * The card (262144 words) holds the game signature (20 words, every Vircon32 game writes one), a magic number and
 * format version, a directory of V32CARD_MAX_FILES entries (name, start, size) and then the files, each one contiguous.
 * An open file lives in RAM; it is written back when it is closed, flushed or rewound.  Space on the card is found then
 * (first fit), so files can grow and shrink freely.  Sizes are in words (a "byte" written with putc takes a word).
 *
 * A card that is missing, or belongs to another game (a different signature), is never written: fopen for writing
 * fails with errno ENODEV or EACCES.  A blank card is formatted on first write. */

#define V32CARD_MAX_FILES 16
#define V32CARD_NAME_LEN  24            /* longer names are cut */

#define V32CARD_NONE      0             /* no card in the slot */
#define V32CARD_READY     1             /* this program's card */
#define V32CARD_BLANK     2             /* empty (or in a format of its own that is not ours): formatted on first write */
#define V32CARD_FOREIGN   3             /* another game's data: never written */

int  v32_card_use(const char *signature);       /* install the card as the backing store; returns v32_card_state() */
int  v32_card_state(void);
void v32_card_format(void);                     /* erases the card and makes it this program's */
int  v32_card_free_words(void);
int  v32_card_file(int index, char *name);      /* the index-th file (from 0): its name, V32CARD_NAME_LEN words (or
                                                 * NULL), and its size in words; -1 past the last */

#endif
