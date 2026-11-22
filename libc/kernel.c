/* kernel.c -- the way into the operating system.  Under v32nix a user program reaches the kernel through a gate whose
 * address the kernel leaves in a cell of the boot-info block (UGATE_CELL, 0x3FFFC1); the call is made by pushing the
 * three arguments and the number and CALLing it, the result comes back in R0 (user/usys.c there).  On a bare console there
 * is no kernel (see __v32_have_kernel): the POSIX functions then fall back on the memory files and the memory card, or
 * fail with ENOSYS.
 *
 * A test (or another kernel) can instead install its own handler with v32_set_syscall. */
#include <errno.h>
#include <sys/syscall.h>

#define UGATE_CELL 4194241              /* 0x3FFFC1 */

static int (*handler)(int n, int a, int b, int c);

void v32_set_syscall(int (*fn)(int n, int a, int b, int c))
{
    handler = fn;
}

static int gate_call(int n, int a, int b, int c)
{
    asm
    {
        "MOV R1, {c}"
        "PUSH R1"
        "MOV R1, {b}"
        "PUSH R1"
        "MOV R1, {a}"
        "PUSH R1"
        "MOV R1, {n}"
        "PUSH R1"
        "MOV R1, [4194241]"
        "CALL R1"
        "IADD SP, 4"
    }
}

static int gate_cell(void)
{
    asm
    {
        "MOV R0, [4194241]"
    }
}

static int stack_pointer(void)
{
    asm
    {
        "MOV R0, SP"
    }
}

/* Is there a kernel to talk to?  The cell is not a reliable sign by itself: on a bare console it is in the stack's reach
 * (the BIOS leaves its own data there).  The sign is the stack: the program must be running in the user window, as
 * v32nix's programs do (inc/memlayout.h there: kernel below 0x100000, window 0x100000 to 0x180000, stack at the top of the
 * window); a bare console's stack is at the top of RAM.  The gate must then be non-zero and outside the window: in the
 * kernel's RAM, or in the cartridge, where v32nix's own syscall() is (VH-1; until 2026-11-22 only 0x1000..0x100000). */
#define USER_LO 0x100000
#define USER_HI 0x180000

int __v32_have_kernel(void)
{
    int gate, sp;
    if (handler)
        return 1;
    gate = gate_cell();
    if (gate == 0 || (gate >= USER_LO && gate < USER_HI))
        return 0;
    sp = stack_pointer();
    return sp >= USER_LO && sp <= USER_HI;
}

/* the raw call: the result as the kernel gave it */
int __v32_syscall(int n, int a, int b, int c)
{
    if (handler)
        return handler(n, a, b, c);
    if (!__v32_have_kernel())
        return -ENOSYS;
    return gate_call(n, a, b, c);
}

/* the C-library view of a result: a negative one sets errno and becomes -1.  A kernel that says plain -1 (xv6 does) gets
 * the call's most likely reason, def. */
int __v32_result(int r, int def)
{
    if (r >= 0)
        return r;
    errno = r == -1 ? def : -r;
    return -1;
}
