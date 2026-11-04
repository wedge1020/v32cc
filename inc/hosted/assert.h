#ifndef _V32CC_HOSTED_ASSERT_H
#define _V32CC_HOSTED_ASSERT_H
/* assert.h may be included again to change NDEBUG */
#undef assert
#ifndef static_assert
#define static_assert _Static_assert
#endif
void __v32_assert_fail(const char *expr, const char *file, int line);
#ifdef NDEBUG
#define assert(e) ((void)0)
#else
#define assert(e) ((e) ? (void)0 : __v32_assert_fail(#e, __FILE__, __LINE__))
#endif
#endif
