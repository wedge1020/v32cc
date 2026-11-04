/* stdalign.h -- alignment (C11).  Every object is a whole number of 32-bit words, so alignment is always 1 word:
 * _Alignas is checked and ignored, and alignof / _Alignof is 1. */
#ifndef _V32CC_STDALIGN_H
#define _V32CC_STDALIGN_H

#define alignas _Alignas
#define alignof _Alignof
#define __alignas_is_defined 1
#define __alignof_is_defined 1

#endif
