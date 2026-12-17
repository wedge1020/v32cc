#!/usr/bin/env python3
"""coverage.py -- which C89/C99/C11/C23 (+GNU) constructs does this v32cc accept?

usage: tests/coverage.py V32CC [--markdown] [--json FILE] [--check EXPECT.json] [--write-expect EXPECT.json]

Every probe is a one-file translation unit compiled with `V32CC -c --hosted -Werror=implicit-function -Werror=long-long`.
PASS means "compiles without error" -- it says nothing about the generated code (see tests/c for run-time checks) -- except
that a call to an undeclared function (a library function the headers do not declare) and any use of `long long` (32 bits
here, C99 needs 64) count as FAIL. This is a coverage MAP, not a conformance proof: docs/CONFORMANCE.md explains the rest.
--check compares with a stored result and exits 1 on any difference, so a feature added or lost shows up in `make check`.
"""
import subprocess, os, sys, tempfile, json, shutil

P = []  # (standard, name, source)
def p(std, name, code): P.append((std, name, code))

def p(std,name,code): P.append((std,name,code))
# ---------- C89 ----------
p("C89","basic types/ops","int main(void){int a=1;long b=2;unsigned c=3;short d=4;char e='x';float f=1.5f;double g=2.5;return (int)(a+b+c+d+e+f+g);}")
p("C89","struct/union/enum","struct S{int a;char b;};union U{int i;float f;};enum E{A,B=5,C};int main(void){struct S s;union U u;s.a=1;u.i=2;return s.a+u.i+C;}")
p("C89","bitfields","struct B{unsigned a:3;int b:5;unsigned c:1;};int main(void){struct B b;b.a=5;b.b=-3;b.c=1;return b.a+b.b+b.c;}")
p("C89","function pointers","int f(int x){return x;}int (*fp)(int)=f;int main(void){return fp(3)+(*fp)(4);}")
p("C89","K&R function defn","int add(a,b) int a; int b; {return a+b;} int main(){return add(1,2);}")
p("C89","switch/goto/labels","int main(void){int i=0;L:i++;switch(i){case 1:goto L;case 2:break;default:return 1;}return 0;}")
p("C89","string literal concat","char *s=\"ab\" \"cd\";int main(void){return s[3];}")
p("C89","multi-dim arrays/init","int m[2][3]={{1,2,3},{4,5,6}};int main(void){return m[1][2];}")
p("C89","sizeof/casts/comma/ternary","int main(void){int a=(1,2);return sizeof(int)+(a?3:4)+(int)sizeof a;}")
p("C89","typedef, static, extern, register","typedef unsigned int u;static u x;extern int y;int y;int main(void){register int r=1;return r+x+y;}")
p("C89","const/volatile","const int c=3;volatile int v;int main(void){v=c;return v;}")
p("C89","varargs (stdarg)","#include <stdarg.h>\nint s(int n,...){va_list ap;int t=0;va_start(ap,n);while(n--)t+=va_arg(ap,int);va_end(ap);return t;}int main(void){return s(2,3,4);}")
p("C89","trigraphs","int main(void){char *s=\"??=\";return s[0];}")
p("C89","octal/hex/suffix literals","int main(void){return 010+0x10+10u+10L+10UL;}")
p("C89","wide char/string (L'')","int main(void){return L'a'+(int)sizeof(L\"ab\");}")
p("C89","function-like macros, # ## ","#define S(x) #x\n#define C(a,b) a##b\nint main(void){int ab=1;return C(a,b)+S(x)[0];}")
p("C89","#if/#elif/defined","#if defined(A)||1\nint x;\n#elif 0\n#else\n#endif\nint main(void){return 0;}")
p("C89","implicit int (function without a return type)","f(){return 1;} int main(){return f();}")
p("C89","float ops / double arithmetic","double d(double a,double b){return a*b/(a+b);}int main(void){return (int)d(2.0,3.0);}")
p("C89","pointer arith / arrays of ptrs","int a[4];int *p=a+2;int *q[2]={a,a+1};int main(void){return (int)(p-a)+(int)(q[1]-q[0]);}")
p("C89","struct by value, assign, return","struct S{int a,b;};struct S f(struct S s){s.a++;return s;}int main(void){struct S x={1,2},y;y=f(x);return y.a;}")
p("C89","long double","int main(void){long double x=1.5L;return (int)x;}")
p("C89","long (32-bit expected?) vs int semantic","int main(void){long l=0x7fffffffL;return l>0;}")
p("C89","signed char/short wrap","int main(void){signed char c=127;c++;short s=32767;s++;return c<0&&s<0;}")
# ---------- C99 ----------
p("C99","// comments","int main(void){// x\nreturn 0;}")
p("C99","mixed decl/code, for-decl","int main(void){int a=1;a++;for(int i=0;i<3;i++)a+=i;return a;}")
p("C99","long long","int main(void){long long x=1LL<<40;return (int)(x>>38);}")
p("C99","long long printing/64-bit width","int main(void){return sizeof(long long)==8;}")
p("C99","_Bool / stdbool","#include <stdbool.h>\nint main(void){bool b=5;return b;}")
p("C99","stdint.h exact widths incl. int64_t","#include <stdint.h>\nint main(void){int64_t a=1;uint64_t b=2;int32_t c=3;return (int)(a+b+c);}")
p("C99","inttypes.h / PRI macros","#include <inttypes.h>\nint main(void){return sizeof(PRId32);}")
p("C99","designated init (array/struct)","struct S{int a,b,c;};struct S s={.b=2,.c=3};int a[5]={[2]=7,[4]=9};int main(void){return s.b+a[2];}")
p("C99","compound literals","struct S{int a,b;};int main(void){struct S *p=&(struct S){1,2};int *q=(int[]){1,2,3};return p->b+q[2];}")
p("C99","VLA","int main(void){int n=3;int a[n];a[2]=5;return a[2]+(int)sizeof a;}")
p("C99","VLA parameter / [static N]","int f(int n,int a[static n]){return a[0];}int main(void){int a[2]={1,2};return f(2,a);}")
p("C99","flexible array member","struct S{int n;int d[];};int main(void){return sizeof(struct S);}")
p("C99","restrict","int f(int *restrict p,int *restrict q){return *p+*q;}int main(void){int a=1,b=2;return f(&a,&b);}")
p("C99","inline","static inline int f(int x){return x+1;}inline int g(int x){return x;}int main(void){return f(1)+g(2);}")
p("C99","variadic macros","#define F(...) g(__VA_ARGS__)\nint g(int a,int b){return a+b;}int main(void){return F(1,2);}")
p("C99","__func__","int main(void){return __func__[0];}")
p("C99","_Pragma","_Pragma(\"once\")\nint main(void){return 0;}")
p("C99","hex float literals","int main(void){double d=0x1.8p1;return (int)d;}")
p("C99","UCN \\u escapes","int main(void){char *s=\"\\u00e9\";return s[0];}")
p("C99","complex (_Complex)","int main(void){double _Complex z=1.0;return (int)z;}")
p("C99","<complex.h>","#include <complex.h>\nint main(void){return 0;}")
p("C99","<tgmath.h>","#include <tgmath.h>\nint main(void){return 0;}")
p("C99","<fenv.h>","#include <fenv.h>\nint main(void){return 0;}")
p("C99","<wchar.h>","#include <wchar.h>\nint main(void){return 0;}")
p("C99","<wctype.h>","#include <wctype.h>\nint main(void){return 0;}")
p("C99","<iso646.h>","#include <iso646.h>\nint main(void){return 1 and 1;}")
p("C99","<locale.h>","#include <locale.h>\nint main(void){return 0;}")
p("C99","<signal.h>","#include <signal.h>\nint main(void){return SIGINT;}")
p("C99","snprintf/vsnprintf declared","#include <stdio.h>\nint main(void){char b[8];snprintf(b,8,\"%d\",1);return 0;}")
p("C99","math C99 (fabsf, lround, isnan, ...)","#include <math.h>\nint main(void){return (int)fabsf(-1.f)+(int)lround(1.5)+isnan(1.0);}")
p("C99","struct init: nested designators, mixed","struct I{int x,y;};struct O{struct I i[2];int z;};struct O o={.i[1].y=4,.z=1};int main(void){return o.i[1].y;}")
p("C99","pointer to VLA / typeof-free sizeof VLA expr","int main(void){int n=2;int a[n][n];return (int)sizeof(a[0]);}")
p("C99","empty macro args","#define F(a,b) a b\nint main(void){F(,) return 0;}")
p("C99","for with multiple decl","int main(void){int s=0;for(int i=0,j=5;i<j;i++,j--)s++;return s;}")
p("C99","label before declaration is error in C99 but ok in C23; mixed decl in switch","int main(void){switch(1){case 1:{int x=2;return x;}}return 0;}")
p("C99","bool in struct bitfield","#include <stdbool.h>\nstruct S{bool a:1;};int main(void){struct S s;s.a=1;return s.a;}")
p("C99","long long in switch/case","int main(void){long long x=3;switch(x){case 3LL:return 1;}return 0;}")
p("C99","double precision (64-bit double?)","int main(void){return sizeof(double)==8;}")
p("C99","unsigned long long division","int main(void){unsigned long long a=100,b=7;return (int)(a/b);}")
# ---------- C11 ----------
p("C11","_Static_assert","_Static_assert(sizeof(int)==1,\"x\");int main(void){return 0;}")
p("C11","_Alignas/_Alignof/stdalign.h","#include <stdalign.h>\nalignas(4) int x;int main(void){return alignof(int)+_Alignof(char);}")
p("C11","_Noreturn / stdnoreturn.h","#include <stdnoreturn.h>\nnoreturn void f(void){for(;;);}_Noreturn void g(void){for(;;);}int main(void){return 0;}")
p("C11","_Generic","int main(void){int x=1;return _Generic(x,int:1,float:2,default:3);}")
p("C11","anonymous struct/union","struct S{int a;union{int b;float c;};};int main(void){struct S s;s.b=2;return s.b;}")
p("C11","_Atomic qualifier/specifier","_Atomic int x;_Atomic(int) y;int main(void){x=1;return x+y;}")
p("C11","<stdatomic.h>","#include <stdatomic.h>\natomic_int a;int main(void){atomic_store(&a,2);return atomic_fetch_add(&a,1);}")
p("C11","_Thread_local","_Thread_local int t;int main(void){return t;}")
p("C11","<threads.h>","#include <threads.h>\nint main(void){return 0;}")
p("C11","<uchar.h> char16_t/char32_t","#include <uchar.h>\nint main(void){char16_t a=u'a';char32_t b=U'b';return a+b;}")
p("C11","u8/u/U string literals","int main(void){const char*a=u8\"x\";return a[0];}")
p("C11","u'' U'' literals","int main(void){return u'a'+U'b';}")
p("C11","aligned_alloc/quick_exit/at_quick_exit","#include <stdlib.h>\nint main(void){void*p=aligned_alloc(4,16);return p!=0;}")
p("C11","__STDC_VERSION__ >= 201112L","#if __STDC_VERSION__ >= 201112L\nint main(void){return 0;}\n#else\n#error old\n#endif")
p("C11","__STDC_NO_* / __STDC_HOSTED__","#ifndef __STDC_HOSTED__\n#error nohosted\n#endif\nint main(void){return 0;}")
p("C11","__STDC__ defined","#ifndef __STDC__\n#error nostdc\n#endif\nint main(void){return 0;}")
p("C11","_Generic with struct/pointer assoc","int main(void){int*p=0;return _Generic(p,int*:1,char*:2);}")
p("C11","_Static_assert in struct","struct S{_Static_assert(1,\"x\");int a;};int main(void){return 0;}")
p("C11","_Alignas in struct member","struct S{char c;_Alignas(8) int i;};int main(void){return sizeof(struct S);}")
# ---------- C23 ----------
p("C23","true/false/bool keywords (no header)","int main(void){bool b=true;return b&&!false;}")
p("C23","nullptr / nullptr_t","int main(void){int*p=nullptr;return p==nullptr;}")
p("C23","constexpr","constexpr int N=4;int a[N];int main(void){return sizeof a;}")
p("C23","auto type inference","int main(void){auto x=3;return x;}")
p("C23","typeof","int main(void){int x=3;typeof(x) y=4;return y;}")
p("C23","typeof_unqual","int main(void){const int x=3;typeof_unqual(x) y=4;y++;return y;}")
p("C23","[[attributes]] standard","[[nodiscard]] int f(void){return 1;}[[maybe_unused]] static int g;int main(void){[[maybe_unused]] int x=0;return f();}")
p("C23","[[deprecated]] / [[fallthrough]] / [[noreturn]]","[[noreturn]] void f(void){for(;;);}int main(void){switch(1){case 1:[[fallthrough]];default:break;}return 0;}")
p("C23","[[gnu::...]] / __has_c_attribute","#ifdef __has_c_attribute\nint x;\n#endif\nint main(void){return 0;}")
p("C23","binary literals 0b","int main(void){return 0b101;}")
p("C23","digit separators '","int main(void){return 1'000;}")
p("C23","#embed","char d[]={\n#embed \"" + os.path.join(os.path.dirname(os.path.abspath(__file__)), "c", "embed_data.bin") + "\"\n};int main(void){return sizeof d;}")  # the path of this checkout, not of one machine
p("C23","#elifdef/#elifndef","#define A\n#ifdef B\n#elifdef A\nint x;\n#endif\nint main(void){return 0;}")
p("C23","#warning","#warning hi\nint main(void){return 0;}")
p("C23","__has_include","#if __has_include(<stdio.h>)\nint x;\n#endif\nint main(void){return 0;}")
p("C23","__VA_OPT__","#define F(a,...) g(a __VA_OPT__(,) __VA_ARGS__)\nint g(int a,...){return a;}int main(void){return F(1)+F(1,2);}")
p("C23","empty initializer {}","struct S{int a;};struct S s={};int a[3]={};int main(void){return s.a+a[0];}")
p("C23","unnamed function params","int f(int){return 1;}int main(void){return f(0);}")
p("C23","(void) omitted: f() means f(void)","int f(){return 1;}int main(void){return f();}")
p("C23","labels at end of block / before decl","int main(void){goto L;L:;int x=1;return x;}")
p("C23","_BitInt","int main(void){_BitInt(12) x=5;return x;}")
p("C23","enum with fixed underlying type","enum E:unsigned char{A,B};int main(void){return B;}")
p("C23","typed enum constants > int","enum E{A=0x7fffffff,B};int main(void){return A;}")
p("C23","decl after label / attributes on labels","int main(void){x:[[maybe_unused]] int y=0;return y;}")
p("C23","stdckdint.h ckd_add","#include <stdckdint.h>\nint main(void){int r;return ckd_add(&r,1,2);}")
p("C23","<stdbit.h>","#include <stdbit.h>\nint main(void){return 0;}")
p("C23","memset_explicit / memccpy / strdup / strndup","#include <string.h>\nint main(void){char*p=strdup(\"a\");return p!=0;}")
p("C23","u8 char literal u8'a'","int main(void){return u8'a';}")
p("C23","static_assert keyword (no msg)","static_assert(1);int main(void){return 0;}")
p("C23","thread_local keyword","thread_local int t;int main(void){return t;}")
p("C23","alignas/alignof keywords (no header)","alignas(4) int x;int main(void){return alignof(int);}")
p("C23","unreachable() macro","#include <stddef.h>\nint main(void){unreachable();}")
p("C23","one-arg va_start","#include <stdarg.h>\nint f(...){va_list ap;va_start(ap);return 0;}int main(void){return f(1);}")
p("C23","__STDC_VERSION__ >= 202311L","#if __STDC_VERSION__ >= 202311L\nint main(void){return 0;}\n#else\n#error old\n#endif")
p("C23","bool predefined macros __bool_true_false_are_defined","#include <stdbool.h>\n#ifndef __bool_true_false_are_defined\n#error x\n#endif\nint main(void){return 0;}")
p("C23","char8_t","#include <uchar.h>\nint main(void){char8_t c=0;return c;}")
p("C23","_Decimal32","int main(void){_Decimal32 d=1;return 0;}")
p("C23","strtol-family 0b parsing (libc)","#include <stdlib.h>\nint main(void){return (int)strtol(\"0b11\",0,0);}")
# ---------- GNU / extras commonly relied on ----------
p("GNU","statement expressions","int main(void){return ({int x=2;x*3;});}")
p("GNU","case ranges","int main(void){switch(3){case 1 ... 5:return 1;}return 0;}")
p("GNU","?: elvis","int main(void){int a=0;return a?:5;}")
p("GNU","__builtin_expect/unreachable/clz/popcount","int main(void){return __builtin_expect(1,1)+__builtin_clz(8)+__builtin_popcount(7);}")
p("GNU","computed goto","int main(void){void*p=&&L;goto*p;L:return 0;}")
p("GNU","__attribute__((packed/aligned))","struct S{char c;int i;}__attribute__((packed));int x __attribute__((aligned(4)));int main(void){return sizeof(struct S);}")
p("GNU","zero-length arrays","struct S{int n;int d[0];};int main(void){return sizeof(struct S);}")
p("GNU","asm volatile (GNU)","int main(void){__asm__ volatile(\"\");return 0;}")
p("GNU","nested functions","int main(void){int f(int x){return x;}return f(1);}")
p("GNU","__typeof__","int main(void){int x=1;__typeof__(x) y=2;return y;}")
p("GNU","__int128","int main(void){__int128 x=1;return (int)x;}")
p("GNU","__builtin_offsetof / offsetof","#include <stddef.h>\nstruct S{int a,b;};int main(void){return offsetof(struct S,b);}")
p("GNU","alloca","#include <stdlib.h>\nint main(void){char*p=__builtin_alloca(8);return p!=0;}")
p("GNU","__builtin_va_list etc","int main(void){__builtin_va_list ap;(void)ap;return 0;}")
p("GNU","#include_next / #pragma pack","#pragma pack(push,1)\nstruct S{char c;int i;};\n#pragma pack(pop)\nint main(void){return sizeof(struct S);}")
p("GNU","#pragma once, #pragma GCC diagnostic","#pragma GCC diagnostic ignored \"-Wall\"\nint main(void){return 0;}")
p("GNU","__builtin_choose_expr / types_compatible_p","int main(void){return __builtin_types_compatible_p(int,int);}")
p("GNU","# line / __FILE__ / __LINE__ / __DATE__ / __TIME__","#line 10 \"foo.c\"\nchar*f=__FILE__;int l=__LINE__;char*d=__DATE__;char*t=__TIME__;int main(void){return 0;}")
p("GNU","__COUNTER__ / __INCLUDE_LEVEL__ / __BASE_FILE__","int a=__COUNTER__;int main(void){return 0;}")


# ---------- preprocessor details (differential against the C99 standard's own examples) ----------
p("C99","pp: # ## # pastes to ##","#define hash_hash # ## #\n#define mkstr(a) # a\n#define in_between(a) mkstr(a)\n#define join(c, d) in_between(c hash_hash d)\nchar p[] = join(x, y);\n_Static_assert(sizeof(p)==7,\"\");\nint main(void){return 0;}")
p("C89","pp: #if arithmetic is unsigned when an operand is","#if (-1) < 0u\n#error signed compare\n#endif\nint main(void){return 0;}")
p("C89","pp: #if defined, !, &&, ||, ?:","#if defined(A) || (1 ? 2 : 3) == 2 && !defined B\nint x;\n#endif\nint main(void){return 0;}")

def run_all(cc):
    out = []
    td = tempfile.mkdtemp(prefix="v32cov")
    try:
        for i, (std, name, code) in enumerate(P):
            f = f"{td}/p{i}.c"
            open(f, "w").write(code + "\n")
            args = [cc, "-c", "--hosted", "-Werror=implicit-function", "-Werror=long-long", f, "-o", f"{td}/p{i}.v32o"]
            try:
                r = subprocess.run(args, capture_output=True, text=True, timeout=30)
                ok = r.returncode == 0
                msg = [l for l in (r.stderr + r.stdout).splitlines() if "error" in l]
                msg = msg[0].split(f"p{i}.c:", 1)[-1][:90] if msg else ""
            except subprocess.TimeoutExpired:
                ok, msg = False, "TIMEOUT"
            out.append({"std": std, "name": name, "ok": ok, "msg": msg})
    finally:
        shutil.rmtree(td, ignore_errors=True)
    return out

def main(argv):
    if not argv or argv[0].startswith("-"):
        print(__doc__); return 2
    cc = argv[0]; md = "--markdown" in argv
    res = run_all(cc)
    def opt(n): return argv[argv.index(n) + 1] if n in argv else None
    if opt("--json"): json.dump(res, open(opt("--json"), "w"), indent=1)
    if opt("--write-expect"): json.dump([[r["std"], r["name"], r["ok"]] for r in res], open(opt("--write-expect"), "w"), indent=1)
    cur = None
    for r in res:
        if r["std"] != cur:
            cur = r["std"]; print(f"\n### {cur}" if md else f"\n== {cur}")
            if md: print("\n| construct | result | first error |\n|---|---|---|")
        if md: print(f"| {r['name']} | {'yes' if r['ok'] else '**no**'} | {'' if r['ok'] else r['msg'].replace('|', '/')} |")
        else: print(("PASS " if r["ok"] else "FAIL ") + r["name"] + ("" if r["ok"] else "   <- " + r["msg"]))
    print("\nTotals: " + ", ".join(f"{s} {sum(1 for r in res if r['std']==s and r['ok'])}/{sum(1 for r in res if r['std']==s)}"
                                    for s in dict.fromkeys(r["std"] for r in res)))
    if opt("--check"):
        exp = {(a, b): c for a, b, c in json.load(open(opt("--check")))}
        bad = [(r["std"], r["name"], exp.get((r["std"], r["name"])), r["ok"]) for r in res if exp.get((r["std"], r["name"])) != r["ok"]]
        for s, n, e, g in bad: print(f"CHANGED  {s}: {n}: expected {e}, got {g}")
        print("coverage: " + ("matches the stored map" if not bad else f"{len(bad)} change(s) - update docs/CONFORMANCE.md and the map"))
        return 1 if bad else 0
    return 0

if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
