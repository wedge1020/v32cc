/* C23 syntax: [[attributes]], digit separators, u8 / u / U literals, nullptr, constexpr, enum : type, one-argument
 * va_start, labels before declarations, __VA_OPT__, _Pragma, static_assert, __has_c_attribute (NULL is -1 here;
 * t_c23_hosted.c checks it with NULL == 0) */
#include "check.h"
#include <stdarg.h>
#include <stddef.h>

static_assert(1, "one");
static_assert(sizeof(int) == 1);
_Static_assert(1);

/* attributes in declarations */
[[noreturn]] void stop(void);
[[nodiscard]] int must(int x) { return x + 1; }
[[nodiscard("use it")]] static int must2(void) { return 2; }
[[deprecated]] int old_fn(void) { return 3; }
[[deprecated("message")]] int old_var = 4;
[[maybe_unused]] static int unused_global = 5;
int [[maybe_unused]] after_type = 6;
int after_name [[deprecated]] = 7;
[[gnu::used]] static int kept = 8;
[[__gnu__::__used__]] static int kept2 = 9;
[[v32cc::no_yield]] int quick(void) { return 10; }
[[unsequenced]] int pure_ish(int x) { return x; }
[[reproducible]] int repro(int x) { return x; }
[[gnu::address(0x300000)]] int at_fixed;

struct [[gnu::packed]] P { int a [[deprecated]]; [[maybe_unused]] int b; };
enum [[deprecated]] Color { RED, GREEN [[maybe_unused]], BLUE };
typedef int [[maybe_unused]] myint;

[[noreturn]] void stop(void) { for (;;) ; }

/* fixed underlying type */
enum Small : unsigned char { S0, S1, S2 = 200 };
enum Wide : long { W0 = 1, W1 };
enum Fwd : int;
enum Fwd : int { F0 = 3 };
typedef enum : short { T0 = -1, T1 } Tag16;
struct Bits { enum Small s : 3; int pad; };

/* constexpr */
constexpr int K = 4;
constexpr int K2 = K * 2 + 1;
static constexpr unsigned UK = 0x10u;
int karr[K2];
enum { FROM_K = K2 + 1 };

/* digit separators */
int sep1 = 1'000'000;
int sep2 = 0x1'FF;
int sep3 = 0b1'01;
int sep4 = 0'7'7;
float sepf = 1'0.5'0f;

/* variadic macros */
#define LOG(fmt, ...) logf_(fmt __VA_OPT__(,) __VA_ARGS__)
#define SUM(...) sum_(0 __VA_OPT__(+ __VA_ARGS__))
#define CALLN(f, ...) f(__VA_ARGS__ __VA_OPT__(,) 99)
#define COUNTED(first, ...) first __VA_OPT__(* (__VA_ARGS__)) + 1
int logf_(const char *f, ...);
int logf_(const char *f, ...) { int n = 0; va_list ap; va_start(ap); (void)f; n = va_arg(ap, int); va_end(ap); return n; }
int sum_(int x) { return x; }
int plus_(int a, int b) { return a + b; }
int one_(int a) { return a; }

/* _Pragma */
#define PRAGMA(x) _Pragma(#x)
_Pragma("once")
PRAGMA(unknown thing)
int after_pragma = 3;

/* the C99 6.10.3.3 example */
#define hash_hash # ## #
#define mkstr(a) # a
#define in_between(a) mkstr(a)
#define join(c, d) in_between(c hash_hash d)
const char joined[] = join(x, y);

int sum1(int n, ...)
{
    va_list ap;
    int i, s = 0;
    va_start(ap);
    for (i = 0; i < n; i++)
        s += va_arg(ap, int);
    va_end(ap);
    return s;
}

int counter;
int labelled(int x)
{
    goto L1;
    return -1;
L1:
    int a = x * 2;              /* a label directly before a declaration */
    goto L2;
L2:
    [[maybe_unused]] int b = a + 1;
    return a + b;
end:                            /* a label at the end of a block */
}

int main(void)
{
    int i = 2, r = 0;
    int arr[3] = { 1, 2, 3 };

    /* attributes */
    CHECK(must(1) == 2 && must2() == 2 && old_fn() == 3 && old_var == 4 && unused_global == 5);
    CHECK(after_type == 6 && after_name == 7 && kept == 8 && kept2 == 9 && quick() == 10);
    CHECK(pure_ish(4) == 4 && repro(5) == 5);
    {
        struct P p = { 1, 2 };
        enum Color c = BLUE;
        myint m = 3;
        CHECK(p.a == 1 && p.b == 2 && c == 2 && m == 3);
    }
    [[maybe_unused]] int unused_local = 1;
    [[maybe_unused]] static int unused_static = 1;
    switch (i) {
    case 1:
        r = 1;
        [[fallthrough]];
    case 2:
        r += 2;
        [[fallthrough]];
    default:
        r += 4;
        break;
    }
    CHECK(r == 6);
    [[gnu::unused]] r = r;
    for (i = 0; i < 3; i++) {
        [[likely_unknown_attribute_ignored_with_a_warning_only_if_enabled]] ;
        r++;
    }
    if (r == 9) [[maybe_unused]] r++;
    CHECK(r == 10);
    CHECK(arr[arr[0]] == 2);                /* '[' '[' inside an expression is not an attribute */
    {
        int idx[2] = { 1, 0 };
        CHECK(arr[idx[idx[0]]] == 1);
        CHECK(arr[(int []){ 2 }[0]] == 3);
    }
    CHECK(labelled(5) == 21);
#if __has_c_attribute(nodiscard) == 202003L
    CHECK(1);
#else
    CHECK(0);
#endif
#if __has_c_attribute(noreturn) == 202202L
    CHECK(1);
#else
    CHECK(0);
#endif
#if __has_c_attribute(deprecated) == 201904L
    CHECK(1);
#else
    CHECK(0);
#endif
#if __has_c_attribute(fallthrough) == 201910L
    CHECK(1);
#else
    CHECK(0);
#endif
#if __has_c_attribute(maybe_unused) == 201904L
    CHECK(1);
#else
    CHECK(0);
#endif
#if __has_c_attribute(gnu::used) == 1
    CHECK(1);
#else
    CHECK(0);
#endif
#if __has_c_attribute(no_such_attribute) == 0
    CHECK(1);
#else
    CHECK(0);
#endif
#if __has_attribute(naked) == 1
    CHECK(1);
#else
    CHECK(0);
#endif
#if __has_attribute(__noinline__) == 1
    CHECK(1);
#else
    CHECK(0);
#endif
#if __has_attribute(no_such_attribute) == 0
    CHECK(1);
#else
    CHECK(0);
#endif
#if __has_c_attribute(maybe_unused)
    CHECK(1);
#else
    CHECK(0);
#endif
#ifdef __has_c_attribute
    CHECK(1);
#endif
#ifdef __has_include
    CHECK(1);
#endif

    /* digit separators */
    CHECK(sep1 == 1000000 && sep2 == 0x1FF && sep3 == 5 && sep4 == 077);
    CHECK(sepf == 10.5f);
    CHECK(1'2'3 == 123);
    CHECK(0xAB'CD == 0xABCD);
    CHECK(1'000u == 1000u);
    CHECK('a' == 97 && '\'' == 39);                 /* a quote that is not a separator */

    /* u8 u U */
    {
        CHECK(u8'a' == 97);
        CHECK(u'a' == 97 && U'a' == 97);
        CHECK(u'€' == 0x20AC);
        CHECK(U'\U0001F600' == 0x1F600);
        CHECK(u'€' == 0x20AC);
        CHECK(U'€' == 0x20AC && U'😀' == 0x1F600);
        CHECK(u'a' - 98 > 0);                       /* unsigned */
        CHECK(sizeof(u8"abc") == 4);
        CHECK(u8"é"[0] == 0xC3 && u8"é"[1] == 0xA9 && u8"é"[2] == 0 && sizeof(u8"é") == 3);
        CHECK(sizeof(u"abc") == 4 && u"abc"[2] == 'c');
        CHECK(sizeof(u"€") == 2 && u"€"[0] == 0x20AC && u"€"[1] == 0);
        CHECK(sizeof(u"😀") == 3 && u"😀"[0] == 0xD83D && u"😀"[1] == 0xDE00);
        CHECK(sizeof(U"😀") == 2 && U"😀"[0] == 0x1F600);
        CHECK(sizeof(U"a€b") == 4 && U"a€b"[1] == 0x20AC && U"a€b"[2] == 'b');
        CHECK(u"é"[0] == 0xE9 && U"\U00010000"[0] == 0x10000);
        CHECK(sizeof("é") == 3 && "é"[0] == 0xC3);       /* narrow: UTF-8 */
        CHECK(sizeof(L"é") == 2 && L"é"[0] == 0xE9);
        CHECK(_Generic(u"x"[0], unsigned int: 1, default: 0) == 1);
        CHECK(_Generic(u8"x"[0], char: 1, default: 0) == 1);
        CHECK(_Generic("x"[0], char: 1, default: 0) == 1);
        {
            unsigned short us[] = { 1 };
            unsigned wide[] = U"hi";
            CHECK(wide[0] == 'h' && wide[1] == 'i' && wide[2] == 0 && sizeof(wide) == 3 && us[0] == 1);
        }
    }

    /* nullptr: the value of NULL */
    {
        int *p = nullptr;
        void *q = nullptr;
        nullptr_t np = nullptr;
        CHECK(p == nullptr && q == nullptr && np == nullptr);
        CHECK(p == NULL);
        CHECK((void *)nullptr == NULL);
        CHECK(!p);
        CHECK((p ? 1 : 2) == 2);
        p = &i;
        CHECK(p != nullptr && nullptr != p);
        CHECK(p);
        p = nullptr;
        CHECK(p == NULL);
        CHECK(sizeof(nullptr) == 1);
        CHECK(sizeof(nullptr_t) == 1);
        {
            int nullptr_alt = 0;
            CHECK(nullptr_alt == 0);
        }
    }

    /* constexpr */
    {
        constexpr int local = 3;
        constexpr char ch = 'q';
        int la[local + K];
        CHECK(K == 4 && K2 == 9 && UK == 16 && local == 3 && ch == 'q');
        CHECK(sizeof(karr) == 9 && sizeof(la) == 7);
        CHECK(FROM_K == 10);
        switch (4) {
        case K: r = 1; break;
        default: r = 2;
        }
        CHECK(r == 1);
        CHECK(_Generic(K, int: 1, default: 0) == 1);
        {
            const int *pk = &K;
            CHECK(*pk == 4);
        }
    }

    /* enum with a fixed underlying type */
    CHECK(S0 == 0 && S1 == 1 && S2 == 200 && W1 == 2 && F0 == 3 && T0 == -1 && T1 == 0);
    {
        enum Small s = S2;
        Tag16 t = T0;
        enum Wide w = W1;
        enum Fwd f = F0;
        CHECK(s == 200 && t == -1 && w == 2 && f == 3);
    }

    /* va_start with one argument */
    CHECK(sum1(3, 1, 2, 3) == 6);
    CHECK(sum1(0) == 0);
    CHECK(logf_("x", 5) == 5);

    /* __VA_OPT__ */
    CHECK(LOG("f", 7) == 7);
    CHECK(SUM() == 0);
    CHECK(SUM(5) == 5);
    CHECK(CALLN(plus_, 1) == 100);
    CHECK(CALLN(one_) == 99);
    CHECK(COUNTED(4) == 5);
    CHECK(COUNTED(4, 3) == 13);

    /* _Pragma */
    _Pragma("unknown pragma text")
    PRAGMA(also unknown)
    _Pragma("GCC unroll 2") for (i = 0; i < 2; i++) r++;
    CHECK(after_pragma == 3);

    /* the pasting example of C99 6.10.3.3 */
    CHECK(joined[0] == 'x' && joined[1] == ' ' && joined[2] == '#' && joined[3] == '#' && joined[4] == ' ' &&
          joined[5] == 'y' && joined[6] == 0);

    /* #if values are unsigned when an operand is */
#if (-1) < 0u
    CHECK(0);
#else
    CHECK(1);
#endif
#if -1 > 0u
    CHECK(1);
#else
    CHECK(0);
#endif
#if 0xFFFFFFFF > 0
    CHECK(1);
#else
    CHECK(0);
#endif
#if 4294967295u / 2 == 2147483647
    CHECK(1);
#else
    CHECK(0);
#endif
#if -1 < 0
    CHECK(1);
#else
    CHECK(0);
#endif
#if (-1 >> 1) == -1 && (-6 / 4) == -1 && (-6 % 4) == -2
    CHECK(1);
#else
    CHECK(0);
#endif
#if (0u - 1) > 0 && (0u - 1) / 2 > 0
    CHECK(1);
#else
    CHECK(0);
#endif
#if 1'0 == 10 && 0b1'1 == 3
    CHECK(1);
#else
    CHECK(0);
#endif
#if (1 ? -1 : 0u) > 0
    CHECK(1);
#else
    CHECK(0);
#endif

    /* predefined */
    CHECK(__STDC_NO_COMPLEX__ == 1 && __STDC_NO_VLA__ == 1 && __STDC_NO_THREADS__ == 1);
    CHECK(__STDC_UTF_16__ == 1 && __STDC_UTF_32__ == 1);
    CHECK(__STDC_VERSION__ == 199901L);

    if (i == 12345)
        stop();
    return 0;
}
