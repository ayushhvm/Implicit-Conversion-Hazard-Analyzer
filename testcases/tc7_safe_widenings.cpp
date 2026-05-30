/**
 * TC7: Safe Widening Conversions — Correctness Test (Failure Case)
 *
 * Expected: ZERO findings (0 HIGH, 0 MEDIUM)
 *
 * PURPOSE: This test verifies the tool does NOT produce false positives.
 * Every conversion here is a SAFE WIDENING — no data is ever lost.
 * The analyzer must correctly suppress ALL of them.
 *
 * This is the "failure case" demo: run this file and observe the tool
 * outputs 0 findings. This demonstrates high precision (no false positives).
 *
 * If any finding IS reported for this file, it is a false positive bug.
 *
 * Run:
 *   ./run.sh testcases/tc7_safe_widenings.cpp
 *   (should show: MEDIUM: 0, HIGH: 0, Total: 0)
 */
#include <stdio.h>
#include <stdint.h>

/* Safe signed integer widenings — never lose any data */
void tc7_signed_widenings() {
    signed char  sc = (signed char)65;  // explicit literal fits in range
    short        s  = sc;      // signed char  → short         ← SAFE (wider)
    int          i  = s;       // short        → int           ← SAFE (wider)
    long         l  = i;       // int          → long          ← SAFE (wider)
    long long    ll = l;       // long         → long long     ← SAFE (wider)
    (void)sc; (void)s; (void)i; (void)l; (void)ll;
}

/* Safe unsigned integer widenings — never lose any data */
void tc7_unsigned_widenings() {
    unsigned char  uc  = (unsigned char)200;  // explicit literal fits in range
    unsigned short us  = uc;   // uchar  → ushort              ← SAFE (wider)
    unsigned int   ui  = us;   // ushort → uint                ← SAFE (wider)
    unsigned long  ul  = ui;   // uint   → ulong               ← SAFE (wider)
    unsigned long long ull = ul; // ulong → ull                ← SAFE (wider)
    (void)uc; (void)us; (void)ui; (void)ul; (void)ull;
}

/* Safe floating-point widenings */
void tc7_float_widenings() {
    float       f  = 3.14f;
    double      d  = f;        // float  → double              ← SAFE (wider)
    long double ld = d;        // double → long double         ← SAFE (wider)
    (void)f; (void)d; (void)ld;
}

/* Safe integer → float widenings (all integer values representable) */
void tc7_int_to_float() {
    signed char sc = (signed char)65;
    int         i  = 100;
    long        l  = 1000000L;

    float  f  = sc;            // signed char → float          ← SAFE (wider)
    double d1 = i;             // int         → double         ← SAFE (wider)
    double d2 = l;             // long        → double         ← SAFE (wider)
    (void)f; (void)d1; (void)d2;
}

int main() {
    tc7_signed_widenings();
    tc7_unsigned_widenings();
    tc7_float_widenings();
    tc7_int_to_float();
    printf("TC7: All safe widenings — expect 0 findings above.\n");
    return 0;
}
