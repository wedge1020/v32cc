/* fenv.c -- <fenv.h>: there are no exception flags and one rounding mode (see the header). */
#include <fenv.h>

const fenv_t __v32_fe_dfl_env = { 0 };

int feclearexcept(int excepts) { return excepts != 0; }
int fegetexceptflag(fexcept_t *flagp, int excepts) { *flagp = 0; return excepts != 0; }
int feraiseexcept(int excepts) { return excepts != 0; }
int fesetexceptflag(const fexcept_t *flagp, int excepts) { (void)flagp; return excepts != 0; }
int fetestexcept(int excepts) { (void)excepts; return 0; }
int fegetround(void) { return FE_TONEAREST; }
int fesetround(int round) { return round != FE_TONEAREST; }
int fegetenv(fenv_t *envp) { envp->__round = FE_TONEAREST; return 0; }
int feholdexcept(fenv_t *envp) { envp->__round = FE_TONEAREST; return 0; }
int fesetenv(const fenv_t *envp) { return envp->__round != FE_TONEAREST; }
int feupdateenv(const fenv_t *envp) { return envp->__round != FE_TONEAREST; }
