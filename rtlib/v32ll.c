/* v32ll.c -- libv32ll, the run-time library of v32cc's 64-bit long long (--long-long=64, docs/LONGLONG.md).
 *
 * Compiled with --long-long=64.  The compiler turns every operation on a long long into a call of one of these
 * functions (src/parse_wide.c), so nothing here may do long long arithmetic itself: each value is read and written as
 * its two words, the low one first, with 32-bit unsigned arithmetic, which the CPU does directly.
 *
 * Division by zero divides a word by zero, so it stops the program as an int division by zero does. */

#if !defined(__V32CC_LONG_LONG__) || __V32CC_LONG_LONG__ != 64
#error "libv32ll is compiled with --long-long=64"
#endif

typedef long long ll;

#define LO(p) (((unsigned *)(p))[0])
#define HI(p) (((unsigned *)(p))[1])

/* ---------------------------------------------------------------- a 64-bit value in two words */

static ll make(unsigned lo, unsigned hi)
{
    ll r;
    LO(&r) = lo;
    HI(&r) = hi;
    return r;
}

ll __v32ll_from_i(int i) { return make((unsigned)i, i < 0 ? 0xFFFFFFFFu : 0u); }
ll __v32ll_from_u(unsigned u) { return make(u, 0u); }
int __v32ll_test(ll a) { return (LO(&a) | HI(&a)) != 0u; }

ll __v32ll_add(ll a, ll b)
{
    unsigned lo = LO(&a) + LO(&b);
    return make(lo, HI(&a) + HI(&b) + (lo < LO(&a)));
}

ll __v32ll_sub(ll a, ll b)
{
    return make(LO(&a) - LO(&b), HI(&a) - HI(&b) - (LO(&a) < LO(&b)));
}

ll __v32ll_and(ll a, ll b) { return make(LO(&a) & LO(&b), HI(&a) & HI(&b)); }
ll __v32ll_or(ll a, ll b)  { return make(LO(&a) | LO(&b), HI(&a) | HI(&b)); }
ll __v32ll_xor(ll a, ll b) { return make(LO(&a) ^ LO(&b), HI(&a) ^ HI(&b)); }
ll __v32ll_not(ll a)       { return make(~LO(&a), ~HI(&a)); }

ll __v32ll_neg(ll a)
{
    unsigned lo = ~LO(&a) + 1u;
    return make(lo, ~HI(&a) + (lo == 0u));
}

/* a < b: -1, a == b: 0, a > b: 1 */
int __v32ll_cmp(ll a, ll b)
{
    int ha = (int)HI(&a), hb = (int)HI(&b);
    if (ha != hb)
        return ha < hb ? -1 : 1;
    if (LO(&a) != LO(&b))
        return LO(&a) < LO(&b) ? -1 : 1;
    return 0;
}

int __v32ll_ucmp(ll a, ll b)
{
    if (HI(&a) != HI(&b))
        return HI(&a) < HI(&b) ? -1 : 1;
    if (LO(&a) != LO(&b))
        return LO(&a) < LO(&b) ? -1 : 1;
    return 0;
}

/* ---------------------------------------------------------------- shifts: the count is taken modulo 64 */

ll __v32ll_shl(ll a, int n)
{
    unsigned lo = LO(&a), hi = HI(&a);
    n &= 63;
    if (n == 0)
        return a;
    if (n >= 32)
        return make(0u, lo << (n - 32));
    return make(lo << n, (hi << n) | (lo >> (32 - n)));
}

ll __v32ll_shr(ll a, int n)
{
    unsigned lo = LO(&a), hi = HI(&a);
    n &= 63;
    if (n == 0)
        return a;
    if (n >= 32)
        return make(hi >> (n - 32), 0u);
    return make((lo >> n) | (hi << (32 - n)), hi >> n);
}

ll __v32ll_sar(ll a, int n)
{
    unsigned lo = LO(&a);
    int hi = (int)HI(&a);
    n &= 63;
    if (n == 0)
        return a;
    if (n >= 32)
        return make((unsigned)(hi >> (n - 32)), hi < 0 ? 0xFFFFFFFFu : 0u);
    return make((lo >> n) | ((unsigned)hi << (32 - n)), (unsigned)(hi >> n));
}

/* ---------------------------------------------------------------- multiplication */

/* the 64-bit product of two words: *lo, *hi */
static void mul32(unsigned a, unsigned b, unsigned *lo, unsigned *hi)
{
    unsigned al = a & 0xFFFFu, ah = a >> 16, bl = b & 0xFFFFu, bh = b >> 16;
    unsigned ll_ = al * bl, lh = al * bh, hl = ah * bl, hh = ah * bh;
    unsigned mid = (ll_ >> 16) + (lh & 0xFFFFu) + (hl & 0xFFFFu);
    *lo = (ll_ & 0xFFFFu) | (mid << 16);
    *hi = hh + (lh >> 16) + (hl >> 16) + (mid >> 16);
}

ll __v32ll_mul(ll a, ll b)
{
    unsigned lo, hi;
    mul32(LO(&a), LO(&b), &lo, &hi);
    hi += LO(&a) * HI(&b) + HI(&a) * LO(&b);
    return make(lo, hi);
}

/* ---------------------------------------------------------------- division */

/* n / d and n % d, unsigned, two words each (the low first) */
static void udivmod(unsigned nl, unsigned nh, unsigned dl, unsigned dh, unsigned *q, unsigned *r)
{
    unsigned ql = 0u, qh = 0u, rl = 0u, rh = 0u;
    int i;
    if (dl == 0u && dh == 0u) {
        volatile unsigned zero = 0u;
        q[0] = q[1] = r[0] = r[1] = nl / zero;      /* stops the program, as an int division by zero does */
        return;
    }
    if (nh == 0u && dh == 0u) {
        q[0] = nl / dl;
        q[1] = 0u;
        r[0] = nl % dl;
        r[1] = 0u;
        return;
    }
    if (dh == 0u && nh < dl) {
        /* the quotient fits a word: 32 steps from the high word's remainder */
        rl = nh;
        for (i = 31; i >= 0; i--) {
            unsigned top = rl >> 31;
            rl = (rl << 1) | ((nl >> i) & 1u);
            if (top || rl >= dl) {
                rl -= dl;
                ql |= 1u << i;
            }
        }
        q[0] = ql;
        q[1] = 0u;
        r[0] = rl;
        r[1] = 0u;
        return;
    }
    for (i = 63; i >= 0; i--) {
        unsigned bit = i >= 32 ? (nh >> (i - 32)) & 1u : (nl >> i) & 1u;
        unsigned top = rh >> 31;
        rh = (rh << 1) | (rl >> 31);
        rl = (rl << 1) | bit;
        if (top || rh > dh || (rh == dh && rl >= dl)) {
            unsigned b = rl < dl;
            rl -= dl;
            rh -= dh + b;
            if (i >= 32)
                qh |= 1u << (i - 32);
            else
                ql |= 1u << i;
        }
    }
    q[0] = ql;
    q[1] = qh;
    r[0] = rl;
    r[1] = rh;
}

ll __v32ll_udiv(ll a, ll b)
{
    unsigned q[2], r[2];
    udivmod(LO(&a), HI(&a), LO(&b), HI(&b), q, r);
    return make(q[0], q[1]);
}

ll __v32ll_umod(ll a, ll b)
{
    unsigned q[2], r[2];
    udivmod(LO(&a), HI(&a), LO(&b), HI(&b), q, r);
    return make(r[0], r[1]);
}

/* the magnitude of a signed value, in place */
static void absval(unsigned *w)
{
    if ((int)w[1] < 0) {
        w[0] = ~w[0] + 1u;
        w[1] = ~w[1] + (w[0] == 0u);
    }
}

static void negate(unsigned *w)
{
    w[0] = ~w[0] + 1u;
    w[1] = ~w[1] + (w[0] == 0u);
}

/* C99: the quotient is truncated toward zero, the remainder has the sign of the dividend */
ll __v32ll_div(ll a, ll b)
{
    unsigned n[2], d[2], q[2], r[2];
    int neg = ((int)HI(&a) < 0) != ((int)HI(&b) < 0);
    n[0] = LO(&a); n[1] = HI(&a);
    d[0] = LO(&b); d[1] = HI(&b);
    absval(n);
    absval(d);
    udivmod(n[0], n[1], d[0], d[1], q, r);
    if (neg)
        negate(q);
    return make(q[0], q[1]);
}

ll __v32ll_mod(ll a, ll b)
{
    unsigned n[2], d[2], q[2], r[2];
    int neg = (int)HI(&a) < 0;
    n[0] = LO(&a); n[1] = HI(&a);
    d[0] = LO(&b); d[1] = HI(&b);
    absval(n);
    absval(d);
    udivmod(n[0], n[1], d[0], d[1], q, r);
    if (neg)
        negate(r);
    return make(r[0], r[1]);
}

/* ---------------------------------------------------------------- float (float and double are both 32 bits here) */

typedef union { float f; unsigned u; } FBits;

/* 2^e as a float, 0 <= e <= 127 */
static float pow2(int e)
{
    FBits b;
    b.u = (unsigned)(127 + e) << 23;
    return b.f;
}

/* the unsigned value lo + hi * 2^32, rounded once to the nearest float */
static float u64_to_float(unsigned lo, unsigned hi)
{
    int s = 0;
    unsigned m, sticky;
    if (hi == 0u)
        return (float)lo;
    /* shift right until the value fits a word, keeping a sticky bit so the one rounding is right */
    while (s < 32 && (hi >> s) != 0u)
        s++;
    if (s == 32) {
        sticky = lo != 0u;
        m = hi;
    } else {
        sticky = (lo & ((1u << s) - 1u)) != 0u;
        m = (lo >> s) | (hi << (32 - s));
    }
    return (float)(m | sticky) * pow2(s);
}

float __v32ll_uto_f(ll a)
{
    return u64_to_float(LO(&a), HI(&a));
}

float __v32ll_to_f(ll a)
{
    unsigned w[2];
    float f;
    w[0] = LO(&a);
    w[1] = HI(&a);
    if ((int)w[1] >= 0)
        return u64_to_float(w[0], w[1]);
    negate(w);
    f = u64_to_float(w[0], w[1]);
    return -f;
}

/* the integer part of |f| as two words; out of range (2^64 or more, infinity, NaN) gives all ones */
static void float_to_u64(float f, unsigned *w)
{
    FBits b;
    int e;
    unsigned m;
    b.f = f;
    e = (int)((b.u >> 23) & 0xFFu) - 127;
    m = (b.u & 0x7FFFFFu) | 0x800000u;
    w[0] = w[1] = 0u;
    if (e < 0)
        return;
    if (e >= 64) {
        w[0] = w[1] = 0xFFFFFFFFu;
        return;
    }
    /* value = m * 2^(e - 23) */
    if (e <= 23) {
        w[0] = m >> (23 - e);
    } else {
        int sh = e - 23;                /* 1..40 */
        if (sh >= 32) {
            w[1] = m << (sh - 32);
        } else {
            w[0] = m << sh;
            w[1] = m >> (32 - sh);
        }
    }
}

ll __v32ll_ufrom_f(float f)
{
    unsigned w[2];
    if (f <= 0.0f)
        return make(0u, 0u);
    float_to_u64(f, w);
    return make(w[0], w[1]);
}

ll __v32ll_from_f(float f)
{
    unsigned w[2];
    int neg = f < 0.0f;
    float_to_u64(neg ? -f : f, w);
    if (w[1] >= 0x80000000u)            /* out of range: the C behaviour is undefined; the nearest limit */
        return neg ? make(0u, 0x80000000u) : make(0xFFFFFFFFu, 0x7FFFFFFFu);
    if (neg)
        negate(w);
    return make(w[0], w[1]);
}
