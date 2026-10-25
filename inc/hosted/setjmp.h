#ifndef _V32CC_HOSTED_SETJMP_H
#define _V32CC_HOSTED_SETJMP_H
/* a jmp_buf holds the caller's BP, SP and return address (setjmp is not a function that returns a value of its own:
 * it must be called as in `if (setjmp(env) == 0)`; the frame that called it must still exist when longjmp is used) */
typedef int jmp_buf[4];
int setjmp(jmp_buf env);
typedef jmp_buf sigjmp_buf;
#define sigsetjmp(env, savemask) setjmp(env)
#define siglongjmp(env, value) longjmp(env, value)
void longjmp(jmp_buf env, int value);
#endif
