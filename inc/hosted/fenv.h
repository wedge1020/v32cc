#ifndef _V32CC_HOSTED_FENV_H
#define _V32CC_HOSTED_FENV_H
/* <fenv.h> (C99), an honest stub.  The CPU has no floating-point exception flags a program can read (an invalid operation is either
 * quiet or a hardware error that goes to the BIOS error handler) and one rounding mode, to nearest.  So no FE_DIVBYZERO,
 * FE_INEXACT, ... macros exist (FE_ALL_EXCEPT is 0), FE_TONEAREST is the only rounding mode macro, and:
 *   feclearexcept, feraiseexcept, fesetexceptflag   return 0 for an empty set of exceptions and nonzero otherwise (nothing can be done)
 *   fetestexcept                                    returns 0 (no flag is ever set)
 *   fegetexceptflag                                 stores 0, returns 0 for an empty set
 *   fegetround                                      returns FE_TONEAREST
 *   fesetround                                      returns 0 for FE_TONEAREST and nonzero for any other value
 *   fegetenv, fesetenv, feholdexcept, feupdateenv   store or accept the (empty) environment and return 0
 * Math functions report errors through errno only (math_errhandling is MATH_ERRNO). */
typedef int fexcept_t;
typedef struct { int __round; } fenv_t;

#define FE_ALL_EXCEPT 0
#define FE_TONEAREST 0

extern const fenv_t __v32_fe_dfl_env;
#define FE_DFL_ENV (&__v32_fe_dfl_env)

int feclearexcept(int excepts);
int fegetexceptflag(fexcept_t *flagp, int excepts);
int feraiseexcept(int excepts);
int fesetexceptflag(const fexcept_t *flagp, int excepts);
int fetestexcept(int excepts);
int fegetround(void);
int fesetround(int round);
int fegetenv(fenv_t *envp);
int feholdexcept(fenv_t *envp);
int fesetenv(const fenv_t *envp);
int feupdateenv(const fenv_t *envp);

#endif
