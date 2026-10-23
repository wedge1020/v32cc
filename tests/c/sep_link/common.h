#include "check.h"

extern const int table[4];          /* read-only data defined in a.c */
extern int counter;                 /* writable data defined in a.c */
extern int *counter_ptr;            /* initialised with the address of a.c's counter */
int next_id(void);                  /* a.c: uses a static counter */
int lib_square(int x);              /* lib_math.c (archive) */
unsigned lib_udiv(unsigned a, unsigned b);
int lib_sum(const int *p, int n);   /* lib_math.c calls lib_square */
const char *name_of(int i);         /* a.c: string literals */
int helper(void);                   /* a.c; lib_unused.c has another definition */
typedef int (*binop)(int, int);
extern binop ops[2];
int classify(int x);                /* other.c */
