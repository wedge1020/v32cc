/* HOSTED -- %a (expectations generated with Python from the float's exact value, in glibc's style) */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "check.h"

static char buf[100];
#define T(want, fmt, v) do { snprintf(buf, sizeof buf, fmt, (double)(v)); CHECK(strcmp(buf, want) == 0); } while (0)

int main(void)
{
    float f;
    unsigned u;
    T("0x1p+0", "%a", 1.0f);
    T("0x1.8p+0", "%a", 1.5f);
    T("-0x1.4p+1", "%a", -2.5f);
    T("0x1.99999ap-4", "%a", 0.1f);
    T("0x1.921fap+1", "%a", 3.14159f);
    T("0x1.2a05f2p+33", "%a", 10000000000.0f);
    T("0x1.b7cdfep-34", "%a", 1e-10f);
    T("0x0p+0", "%a", 0.0f);
    T("-0x0p+0", "%a", -0.0f);
    T("0x1.fep+7", "%a", 255.0f);
    T("0x1p-1", "%a", 0.5f);
    T("0x1.555556p-2", "%a", 0.3333333333333333f);
    T("0x1p+24", "%a", 16777216.0f);
    T("0x1p-126", "%a", 1.17549435e-38f);
    T("0x1.16c2p-133", "%a", 1e-40f);
    T("0x1.fffffep+127", "%a", 3.4028235e+38f);
    T("0x1p+0", "%.0a", 1.0f);
    T("0x1.0p+0", "%.1a", 1.0f);
    T("0x1.000p+0", "%.3a", 1.0f);
    T("0x1.000000p+0", "%.6a", 1.0f);
    T("0x1.00000000p+0", "%.8a", 1.0f);
    T("0x2p-4", "%.0a", 0.1f);
    T("0x1.ap-4", "%.1a", 0.1f);
    T("0x1.99ap-4", "%.3a", 0.1f);
    T("0x1.99999ap-4", "%.6a", 0.1f);
    T("0x1.99999a00p-4", "%.8a", 0.1f);
    T("0x2p+1", "%.0a", 3.14159f);
    T("0x1.9p+1", "%.1a", 3.14159f);
    T("0x1.922p+1", "%.3a", 3.14159f);
    T("0x1.921fa0p+1", "%.6a", 3.14159f);
    T("0x1.921fa000p+1", "%.8a", 3.14159f);
    T("0x2p+0", "%.0a", 1.999999f);
    T("0x2.0p+0", "%.1a", 1.999999f);
    T("0x2.000p+0", "%.3a", 1.999999f);
    T("0x1.fffff0p+0", "%.6a", 1.999999f);
    T("0x1.fffff000p+0", "%.8a", 1.999999f);
    T("0x2p+7", "%.0a", 255.5f);
    T("0x2.0p+7", "%.1a", 255.5f);
    T("0x1.ff0p+7", "%.3a", 255.5f);
    T("0x1.ff0000p+7", "%.6a", 255.5f);
    T("0x1.ff000000p+7", "%.8a", 255.5f);
    T("0X1.8P+0", "%A", 1.5f);
    T("+0x1.8p+0", "%+a", 1.5f);
    /* special values and fields */
    snprintf(buf, sizeof buf, "[%12a]", 1.5); CHECK(strcmp(buf, "[    0x1.8p+0]") == 0);
    snprintf(buf, sizeof buf, "[%-12a]", 1.5); CHECK(strcmp(buf, "[0x1.8p+0    ]") == 0);
    snprintf(buf, sizeof buf, "[%012a]", 1.5); CHECK(strcmp(buf, "[0x00001.8p+0]") == 0);
    snprintf(buf, sizeof buf, "%a", (double)__v32_inf()); CHECK(strcmp(buf, "inf") == 0);
    /* scanf reads what printf writes */
    CHECK(sscanf("0x1.8p+1", "%a", &f) == 1 && f == 3.0f);
    CHECK(sscanf("-0x1p-2", "%f", &f) == 1 && f == -0.25f);
    CHECK(sscanf("0X1.4P+3", "%a", &f) == 1 && f == 10.0f);
    CHECK(sscanf("0x10", "%a", &f) == 1 && f == 16.0f);
    CHECK(sscanf("inf", "%f", &f) == 1 && f > 3.4e38f);
    CHECK(sscanf("-inf", "%f", &f) == 1 && f < -3.4e38f);
    CHECK(sscanf("nan", "%f", &f) == 1 && f != f);
    CHECK(sscanf("0.5 ", "%f", &f) == 1 && f == 0.5f);
    CHECK(sscanf("007.25e1", "%f", &f) == 1 && f == 72.5f);
    snprintf(buf, sizeof buf, "%a", 0.1); CHECK(sscanf(buf, "%a", &f) == 1 && f == (float)0.1);
    return 0;
}
