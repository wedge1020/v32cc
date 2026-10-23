/* setjmp.c -- the frame layout is the compiler's: BP, return address at BP+1 (see gen.c).  No registers live across calls. */
#include <setjmp.h>

__attribute__((naked)) int setjmp(jmp_buf env)
{
    asm
    {
        "mov R1, [SP+1]"        /* env */
        "mov [R1], BP"
        "mov R2, SP"
        "iadd R2, 1"            /* the caller's SP once this call has returned */
        "mov [R1+1], R2"
        "mov R3, [SP]"          /* return address */
        "mov [R1+2], R3"
        "mov R0, 0"
        "ret"
    }
}

__attribute__((naked)) void longjmp(jmp_buf env, int value)
{
    asm
    {
        "mov R1, [SP+1]"
        "mov R0, [SP+2]"
        "mov R2, R0"
        "ieq R2, 0"
        "iadd R0, R2"           /* longjmp(env, 0) makes setjmp return 1 */
        "mov BP, [R1]"
        "mov SP, [R1+1]"
        "mov R3, [R1+2]"
        "jmp R3"
    }
}
