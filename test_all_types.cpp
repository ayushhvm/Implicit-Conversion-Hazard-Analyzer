/**
 * test_all_types.cpp
 *
 * Comprehensive test file for the Implicit Conversion Analyzer.
 * Covers EVERY meaningful implicit conversion between C/C++ scalar types:
 *
 *   ┌─────────────────────────────────────────────────────────────────┐
 *   │  SECTION A  │  Float → Float (narrowing)                        │
 *   │  SECTION B  │  Float → Signed Integer (all widths)              │
 *   │  SECTION C  │  Float → Unsigned Integer (all widths)            │
 *   │  SECTION D  │  Float → Bool                                     │
 *   │  SECTION E  │  Signed Integer → Signed Integer (narrowing)      │
 *   │  SECTION F  │  Unsigned Integer → Unsigned Integer (narrowing)  │
 *   │  SECTION G  │  Signed → Unsigned (sign confusion)               │
 *   │  SECTION H  │  Unsigned → Signed (potential overflow)           │
 *   │  SECTION I  │  Integer → Bool                                   │
 *   │  SECTION J  │  Context variety (loop/if/return/funcarg/ternary) │
 *   │  SECTION K  │  Compound assignment & array subscript            │
 *   │  SECTION L  │  Safe widenings – should be SUPPRESSED            │
 *   └─────────────────────────────────────────────────────────────────┘
 *
 * Run:
 *   ./build/analyzer test_all_types.cpp -- -std=c++17 \
 *       -isysroot $(xcrun --show-sdk-path)   # macOS only
 */

#include <stdio.h>
#include <stdint.h>

// ─── Helper sinks (prevent unused-variable warnings) ────────────────────────
static void sink_int  (int x)               { (void)x; }
static void sink_uint (unsigned int x)      { (void)x; }
static void sink_short(short x)             { (void)x; }
static void sink_ushort(unsigned short x)   { (void)x; }
static void sink_char (char x)              { (void)x; }
static void sink_ll   (long long x)         { (void)x; }
static void sink_ull  (unsigned long long x){ (void)x; }
static void sink_float(float x)             { (void)x; }
static void sink_double(double x)           { (void)x; }
static void sink_schar(signed char x)       { (void)x; }
static void sink_uchar(unsigned char x)     { (void)x; }

// ═══════════════════════════════════════════════════════════════════════════
//  SECTION A – Float → Float (narrowing precision loss)
// ═══════════════════════════════════════════════════════════════════════════

// A1: long double → double  (MEDIUM – base 2 + var_init 2 = 4)
void A1_ld_to_double() {
    long double ld = 3.141592653589793238L;
    double d = ld;                      // MEDIUM: long double → double
    (void)d;
}

// A2: long double → float  (MEDIUM – base 3 + var_init 2 = 5)
void A2_ld_to_float() {
    long double ld = 2.718281828459045L;
    float f = ld;                       // MEDIUM: long double → float
    (void)f;
}

// A3: double → float  (MEDIUM – base 2 + var_init 2 = 4)
void A3_double_to_float() {
    double d = 1.23456789012345;
    float f = d;                        // MEDIUM: double → float
    (void)f;
}

// A4: double → float as function argument  (MEDIUM – base 2 + funcarg 2 = 4)
void A4_double_to_float_funcarg() {
    double precise = 3.14159265358979;
    sink_float(precise);                // MEDIUM: double → float, func arg
}

// A5: long double → float in loop condition  (HIGH – base 3 + loop 6 = 9)
void A5_ld_to_float_loop() {
    long double thresh = 5.5L;
    float counter = 0.0f;
    while (counter < thresh) {          // HIGH: long double → float in loop
        counter += 1.0f;
    }
}

// ═══════════════════════════════════════════════════════════════════════════
//  SECTION B – Float → Signed Integer (truncation / loss)
// ═══════════════════════════════════════════════════════════════════════════

// B1: float → signed char  (MEDIUM – base 4 + var_init 2 = 6)
void B1_float_to_schar() {
    float f = 65.7f;
    signed char sc = f;                 // MEDIUM: float → signed char
    (void)sc;
}

// B2: float → short  (MEDIUM – base 4 + var_init 2 = 6)
void B2_float_to_short() {
    float f = 1000.9f;
    short s = f;                        // MEDIUM: float → short
    (void)s;
}

// B3: float → int  (MEDIUM – base 4 + var_init 2 = 6)
void B3_float_to_int() {
    float f = 9.99f;
    int i = f;                          // MEDIUM: float → int
    (void)i;
}

// B4: float → long  (MEDIUM – base 4 + var_init 2 = 6)
void B4_float_to_long() {
    float f = 1234567.5f;
    long l = f;                         // MEDIUM: float → long
    (void)l;
}

// B5: float → long long  (MEDIUM – base 4 + var_init 2 = 6)
void B5_float_to_ll() {
    float f = 9876543210.0f;
    long long ll = f;                   // MEDIUM: float → long long
    (void)ll;
}

// B6: double → signed char  (MEDIUM – base 4 + var_init 2 = 6)
void B6_double_to_schar() {
    double d = 42.8;
    signed char sc = d;                 // MEDIUM: double → signed char
    (void)sc;
}

// B7: double → short  (MEDIUM – base 4 + var_init 2 = 6)
void B7_double_to_short() {
    double d = 30000.5;
    short s = d;                        // MEDIUM: double → short
    (void)s;
}

// B8: double → int  (MEDIUM – base 4 + var_init 2 = 6)
void B8_double_to_int() {
    double d = 3.7;
    int i = d;                          // MEDIUM: double → int
    (void)i;
}

// B9: double → long  (MEDIUM – base 4 + var_init 2 = 6)
void B9_double_to_long() {
    double d = 1234567890.9;
    long l = d;                         // MEDIUM: double → long
    (void)l;
}

// B10: double → long long  (MEDIUM – base 4 + var_init 2 = 6)
void B10_double_to_ll() {
    double d = 9.9e18;
    long long ll = d;                   // MEDIUM: double → long long
    (void)ll;
}

// B11: long double → int  (MEDIUM – base 5 + var_init 2 = 7)
void B11_ld_to_int() {
    long double ld = 99.999L;
    int i = ld;                         // MEDIUM: long double → int
    (void)i;
}

// B12: long double → long long  (MEDIUM – base 5 + var_init 2 = 7)
void B12_ld_to_ll() {
    long double ld = 1e18L;
    long long ll = ld;                  // MEDIUM: long double → long long
    (void)ll;
}

// B13: double → int in loop  (HIGH – base 4 + loop 6 = 10)
void B13_double_to_int_loop() {
    double limit = 4.8;
    for (int i = 0; i < limit; i++) {  // HIGH: double → int in loop condition
        printf("%d\n", i);
    }
}

// B14: double → int return  (MEDIUM – base 4 + return 3 = 7)
int B14_double_to_int_return() {
    double pi = 3.14159;
    return pi;                          // MEDIUM: double → int, return value
}

// B15: float → int as function argument  (MEDIUM – base 4 + funcarg 2 = 6)
void B15_float_to_int_funcarg() {
    float f = 7.7f;
    sink_int(f);                        // MEDIUM: float → int, func arg
}

// ═══════════════════════════════════════════════════════════════════════════
//  SECTION C – Float → Unsigned Integer
// ═══════════════════════════════════════════════════════════════════════════

// C1: float → unsigned char  (MEDIUM – base 4 + var_init 2 = 6)
void C1_float_to_uchar() {
    float f = 200.6f;
    unsigned char uc = f;               // MEDIUM: float → unsigned char
    (void)uc;
}

// C2: float → unsigned short  (MEDIUM – base 4 + var_init 2 = 6)
void C2_float_to_ushort() {
    float f = 60000.9f;
    unsigned short us = f;              // MEDIUM: float → unsigned short
    (void)us;
}

// C3: float → unsigned int  (MEDIUM – base 4 + var_init 2 = 6)
void C3_float_to_uint() {
    float f = 3000000.5f;
    unsigned int ui = f;                // MEDIUM: float → unsigned int
    (void)ui;
}

// C4: float → unsigned long  (MEDIUM – base 4 + var_init 2 = 6)
void C4_float_to_ulong() {
    float f = 1.5e9f;
    unsigned long ul = f;               // MEDIUM: float → unsigned long
    (void)ul;
}

// C5: float → unsigned long long  (MEDIUM – base 4 + var_init 2 = 6)
void C5_float_to_ull() {
    float f = 1.0e18f;
    unsigned long long ull = f;         // MEDIUM: float → unsigned long long
    (void)ull;
}

// C6: double → unsigned int  (MEDIUM – base 4 + var_init 2 = 6)
void C6_double_to_uint() {
    double d = 4294967000.9;
    unsigned int ui = d;                // MEDIUM: double → unsigned int
    (void)ui;
}

// C7: double → unsigned long long  (MEDIUM – base 4 + var_init 2 = 6)
void C7_double_to_ull() {
    double d = 1.8e19;
    unsigned long long ull = d;         // MEDIUM: double → unsigned long long
    (void)ull;
}

// C8: long double → unsigned int  (MEDIUM – base 5 + var_init 2 = 7)
void C8_ld_to_uint() {
    long double ld = 1234567.89L;
    unsigned int ui = ld;               // MEDIUM: long double → unsigned int
    (void)ui;
}

// C9: double → unsigned int in while-loop  (HIGH – base 4 + loop 6 = 10)
void C9_double_to_uint_loop() {
    double count = 5.5;
    unsigned int i = 0;
    while (i < count) {                 // HIGH: double → int in loop condition
        i++;
    }
}

// ═══════════════════════════════════════════════════════════════════════════
//  SECTION D – Float → Bool (truthiness check)
// ═══════════════════════════════════════════════════════════════════════════

// D1: float → _Bool in if  (MEDIUM – base 3 + if 3 = 6)
void D1_float_to_bool_if() {
    float f = 0.5f;
    if (f) { printf("float non-zero\n"); } // MEDIUM: float → _Bool
}

// D2: double → _Bool in if  (MEDIUM – base 3 + if 3 = 6)
void D2_double_to_bool_if() {
    double d = 3.14;
    if (d) { printf("double non-zero\n"); } // MEDIUM: double → _Bool
}

// D3: long double → _Bool in if  (MEDIUM – base 3 + if 3 = 6)
void D3_ld_to_bool_if() {
    long double ld = 2.71L;
    if (ld) { printf("ld non-zero\n"); }    // MEDIUM: long double → _Bool
}

// D4: double → _Bool in for-loop  (HIGH – base 3 + loop 6 = 9)
void D4_double_to_bool_loop() {
    double running = 1.5;
    for (; running;) {                  // HIGH: double → _Bool in loop
        running -= 0.5;
    }
}

// D5: float → _Bool ternary condition  (MEDIUM – base 3 + ternary 4 = 7)
void D5_float_to_bool_ternary() {
    float ratio = 0.75f;
    int x = ratio ? 1 : 0;             // MEDIUM: float → _Bool ternary
    (void)x;
}

// ═══════════════════════════════════════════════════════════════════════════
//  SECTION E – Signed Integer → Signed Integer (narrowing)
// ═══════════════════════════════════════════════════════════════════════════

// E1: long long → long  (MEDIUM – base 2 + var_init 2 = 4)
void E1_ll_to_long() {
    long long ll = 9223372036854775807LL;
    long l = ll;                        // MEDIUM: long long → long
    (void)l;
}

// E2: long long → int  (MEDIUM – base 3 + var_init 2 = 5, diff=2 → base 3)
void E2_ll_to_int() {
    long long ll = 3000000000LL;
    int i = ll;                         // MEDIUM: long long → int
    (void)i;
}

// E3: long long → short  (MEDIUM – base 3 + var_init 2 = 5)
void E3_ll_to_short() {
    long long ll = 100000LL;
    short s = ll;                       // MEDIUM: long long → short
    (void)s;
}

// E4: long long → signed char  (MEDIUM – base 3 + var_init 2 = 5)
void E4_ll_to_schar() {
    long long ll = 500LL;
    signed char sc = ll;                // MEDIUM: long long → signed char
    (void)sc;
}

// E5: long → int  (MEDIUM – base 2 + var_init 2 = 4)
void E5_long_to_int() {
    long l = 3000000000L;
    int i = l;                          // MEDIUM: long → int
    (void)i;
}

// E6: long → short  (MEDIUM – base 3 + var_init 2 = 5)
void E6_long_to_short() {
    long l = 100000L;
    short s = l;                        // MEDIUM: long → short
    (void)s;
}

// E7: long → signed char  (MEDIUM – base 3 + var_init 2 = 5)
void E7_long_to_schar() {
    long l = 300L;
    signed char sc = l;                 // MEDIUM: long → signed char
    (void)sc;
}

// E8: int → short  (MEDIUM – base 2 + var_init 2 = 4)
void E8_int_to_short() {
    int i = 40000;
    short s = i;                        // MEDIUM: int → short
    (void)s;
}

// E9: int → signed char  (MEDIUM – base 3 + var_init 2 = 5)
void E9_int_to_schar() {
    int i = 300;
    signed char sc = i;                 // MEDIUM: int → signed char
    (void)sc;
}

// E10: int → char  (MEDIUM – base 3 + var_init 2 = 5)
void E10_int_to_char() {
    int i = 300;
    char c = i;                         // MEDIUM: int → char
    (void)c;
}

// E11: short → signed char  (MEDIUM – base 2 + var_init 2 = 4)
void E11_short_to_schar() {
    short s = 200;
    signed char sc = s;                 // MEDIUM: short → signed char
    (void)sc;
}

// E12: int → short as function argument  (MEDIUM – base 2 + funcarg 2 = 4)
void E12_int_to_short_funcarg() {
    int i = 40000;
    sink_short(i);                      // MEDIUM: int → short, func arg
}

// E13: long long → int in loop  (HIGH – base 3 + loop 6 = 9)
void E13_ll_to_int_loop() {
    long long limit = 10LL;
    for (long long i = 0; i < limit; i++) {
        sink_int(i);                    // HIGH: long long → int in func call
    }
}

// E14: long → int as return value  (MEDIUM – base 2 + return 3 = 5)
int E14_long_to_int_return() {
    long l = 5000000000L;
    return l;                           // MEDIUM: long → int return
}

// ═══════════════════════════════════════════════════════════════════════════
//  SECTION F – Unsigned Integer → Unsigned Integer (narrowing)
// ═══════════════════════════════════════════════════════════════════════════

// F1: unsigned long long → unsigned long  (MEDIUM – base 2 + var_init 2 = 4)
void F1_ull_to_ulong() {
    unsigned long long ull = 18446744073709551615ULL;
    unsigned long ul = ull;             // MEDIUM: ull → unsigned long
    (void)ul;
}

// F2: unsigned long long → unsigned int  (MEDIUM – base 3 + var_init 2 = 5)
void F2_ull_to_uint() {
    unsigned long long ull = 5000000000ULL;
    unsigned int ui = ull;              // MEDIUM: ull → unsigned int
    (void)ui;
}

// F3: unsigned long long → unsigned short  (MEDIUM – base 3 + var_init 2 = 5)
void F3_ull_to_ushort() {
    unsigned long long ull = 100000ULL;
    unsigned short us = ull;            // MEDIUM: ull → unsigned short
    (void)us;
}

// F4: unsigned long long → unsigned char  (MEDIUM – base 3 + var_init 2 = 5)
void F4_ull_to_uchar() {
    unsigned long long ull = 300ULL;
    unsigned char uc = ull;             // MEDIUM: ull → unsigned char
    (void)uc;
}

// F5: unsigned long → unsigned int  (MEDIUM – base 2 + var_init 2 = 4)
void F5_ulong_to_uint() {
    unsigned long ul = 5000000000UL;
    unsigned int ui = ul;               // MEDIUM: unsigned long → unsigned int
    (void)ui;
}

// F6: unsigned long → unsigned short  (MEDIUM – base 3 + var_init 2 = 5)
void F6_ulong_to_ushort() {
    unsigned long ul = 100000UL;
    unsigned short us = ul;             // MEDIUM: unsigned long → unsigned short
    (void)us;
}

// F7: unsigned int → unsigned short  (MEDIUM – base 2 + var_init 2 = 4)
void F7_uint_to_ushort() {
    unsigned int ui = 70000U;
    unsigned short us = ui;             // MEDIUM: unsigned int → unsigned short
    (void)us;
}

// F8: unsigned int → unsigned char  (MEDIUM – base 3 + var_init 2 = 5)
void F8_uint_to_uchar() {
    unsigned int ui = 300U;
    unsigned char uc = ui;              // MEDIUM: unsigned int → unsigned char
    (void)uc;
}

// F9: unsigned short → unsigned char  (MEDIUM – base 2 + var_init 2 = 4)
void F9_ushort_to_uchar() {
    unsigned short us = 300;
    unsigned char uc = us;              // MEDIUM: unsigned short → unsigned char
    (void)uc;
}

// F10: unsigned int → unsigned char as func arg  (MEDIUM – base 3 + funcarg 2 = 5)
void F10_uint_to_uchar_funcarg() {
    unsigned int ui = 256U;
    sink_uchar(ui);                     // MEDIUM: uint → unsigned char, funcarg
}

// ═══════════════════════════════════════════════════════════════════════════
//  SECTION G – Signed → Unsigned (sign confusion / wrap-around)
// ═══════════════════════════════════════════════════════════════════════════

// G1: int → unsigned int  (MEDIUM – base 2 + var_init 2 = 4)
void G1_int_to_uint() {
    int neg = -5;
    unsigned int u = neg;               // MEDIUM: int → unsigned int (wraps!)
    (void)u;
}

// G2: signed char → unsigned char  (MEDIUM – base 2 + var_init 2 = 4)
void G2_schar_to_uchar() {
    signed char sc = -10;
    unsigned char uc = sc;              // MEDIUM: signed char → unsigned char
    (void)uc;
}

// G3: short → unsigned short  (MEDIUM – base 2 + var_init 2 = 4)
void G3_short_to_ushort() {
    short s = -1;
    unsigned short us = s;              // MEDIUM: short → unsigned short
    (void)us;
}

// G4: long → unsigned long  (MEDIUM – base 2 + var_init 2 = 4)
void G4_long_to_ulong() {
    long l = -1L;
    unsigned long ul = l;               // MEDIUM: long → unsigned long
    (void)ul;
}

// G5: long long → unsigned long long  (MEDIUM – base 2 + var_init 2 = 4)
void G5_ll_to_ull() {
    long long ll = -1LL;
    unsigned long long ull = ll;        // MEDIUM: long long → ull
    (void)ull;
}

// G6: int → unsigned char  (MEDIUM – base 3 + var_init 2 = 5, sign+narrow)
void G6_int_to_uchar() {
    int neg = -200;
    unsigned char uc = neg;             // MEDIUM: int → unsigned char (sign+narrow)
    (void)uc;
}

// G7: int → unsigned short  (MEDIUM – base 3 + var_init 2 = 5)
void G7_int_to_ushort() {
    int neg = -10;
    unsigned short us = neg;            // MEDIUM: int → unsigned short
    (void)us;
}

// G8: long long → unsigned int  (MEDIUM – base 3 + var_init 2 = 5)
void G8_ll_to_uint() {
    long long ll = -1LL;
    unsigned int ui = ll;               // MEDIUM: long long → unsigned int
    (void)ui;
}

// G9: int → unsigned int in function arg  (MEDIUM – base 2 + funcarg 2 = 4)
void G9_int_to_uint_funcarg() {
    int neg = -5;
    sink_uint(neg);                     // MEDIUM: int → unsigned int, funcarg
}

// G10: int → unsigned long long  (MEDIUM – base 2 + var_init 2 = 4, larger dest)
void G10_int_to_ull() {
    int neg = -1;
    unsigned long long ull = neg;       // MEDIUM: int → unsigned long long
    (void)ull;
}

// ═══════════════════════════════════════════════════════════════════════════
//  SECTION H – Unsigned → Signed (potential overflow)
// ═══════════════════════════════════════════════════════════════════════════

// H1: unsigned int → int  (MEDIUM – base 2 + var_init 2 = 4)
void H1_uint_to_int() {
    unsigned int ui = 3000000000U;
    int i = ui;                         // MEDIUM: unsigned int → int (overflow!)
    (void)i;
}

// H2: unsigned char → signed char  (MEDIUM – base 2 + var_init 2 = 4)
void H2_uchar_to_schar() {
    unsigned char uc = 200;
    signed char sc = uc;                // MEDIUM: unsigned char → signed char
    (void)sc;
}

// H3: unsigned short → short  (MEDIUM – base 2 + var_init 2 = 4)
void H3_ushort_to_short() {
    unsigned short us = 40000;
    short s = us;                       // MEDIUM: unsigned short → short
    (void)s;
}

// H4: unsigned long → long  (MEDIUM – base 2 + var_init 2 = 4)
void H4_ulong_to_long() {
    unsigned long ul = 10000000000UL;
    long l = ul;                        // MEDIUM: unsigned long → long
    (void)l;
}

// H5: unsigned long long → long long  (MEDIUM – base 2 + var_init 2 = 4)
void H5_ull_to_ll() {
    unsigned long long ull = 18446744073709551615ULL;
    long long ll = ull;                 // MEDIUM: ull → long long
    (void)ll;
}

// H6: unsigned long long → int  (MEDIUM – base 3 + var_init 2 = 5)
void H6_ull_to_int() {
    unsigned long long ull = 5000000000ULL;
    int i = ull;                        // MEDIUM: ull → int (narrow + sign)
    (void)i;
}

// H7: unsigned int → short  (MEDIUM – base 3 + var_init 2 = 5)
void H7_uint_to_short() {
    unsigned int ui = 40000U;
    short s = ui;                       // MEDIUM: uint → short (narrow + sign)
    (void)s;
}

// H8: unsigned long → int  (MEDIUM – base 3 + var_init 2 = 5)
void H8_ulong_to_int() {
    unsigned long ul = 4294967295UL;
    int i = ul;                         // MEDIUM: unsigned long → int
    (void)i;
}

// H9: unsigned int → int as function arg  (MEDIUM – base 2 + funcarg 2 = 4)
void H9_uint_to_int_funcarg() {
    unsigned int ui = 3000000000U;
    sink_int(ui);                       // MEDIUM: uint → int, funcarg
}

// H10: unsigned long long → long long as function arg  (MEDIUM)
void H10_ull_to_ll_funcarg() {
    unsigned long long ull = 18000000000000000000ULL;
    sink_ll(ull);                       // MEDIUM: ull → long long, funcarg
}

// ═══════════════════════════════════════════════════════════════════════════
//  SECTION I – Integer → Bool (implicit truthiness)
// ═══════════════════════════════════════════════════════════════════════════

// I1: int → _Bool in if  (MEDIUM – base 2 + if 3 = 5)
void I1_int_to_bool_if() {
    int flags = 256;
    if (flags) { printf("flags set\n"); }   // MEDIUM: int → _Bool
}

// I2: long → _Bool in if  (MEDIUM – base 2 + if 3 = 5)
void I2_long_to_bool_if() {
    long l = 0L;
    if (l) { printf("long nonzero\n"); }    // MEDIUM: long → _Bool
}

// I3: long long → _Bool in while  (MEDIUM – base 2 + loop 6 = 8 = HIGH)
void I3_ll_to_bool_loop() {
    long long countdown = 5LL;
    while (countdown) {                 // HIGH: long long → _Bool in loop
        countdown--;
    }
}

// I4: unsigned int → _Bool in if  (MEDIUM – base 2 + if 3 = 5)
void I4_uint_to_bool_if() {
    unsigned int mask = 0xFF00U;
    if (mask) { printf("mask set\n"); }     // MEDIUM: unsigned int → _Bool
}

// I5: unsigned long long → _Bool in if  (MEDIUM – base 2 + if 3 = 5)
void I5_ull_to_bool_if() {
    unsigned long long bits = 0x8000000000000000ULL;
    if (bits) { printf("bit set\n"); }      // MEDIUM: ull → _Bool
}

// I6: short → _Bool in ternary  (MEDIUM – base 2 + ternary 4 = 6)
void I6_short_to_bool_ternary() {
    short s = -3;
    int r = s ? 100 : 0;               // MEDIUM: short → _Bool ternary
    (void)r;
}

// I7: char → _Bool in if  (MEDIUM – base 2 + if 3 = 5)
void I7_char_to_bool_if() {
    char ch = '\0';
    if (ch) { printf("char truthy\n"); }    // MEDIUM: char → _Bool
}

// ═══════════════════════════════════════════════════════════════════════════
//  SECTION J – Context variety showcase
// ═══════════════════════════════════════════════════════════════════════════

// J1: double → int in do-while condition  (HIGH – base 4 + loop 6 = 10)
void J1_double_to_int_dowhile() {
    double d = 3.0;
    int i = 0;
    do {
        i++;
    } while (i < d);                   // HIGH: double → int in do-while
}

// J2: long → short as return  (MEDIUM – base 2 + return 3 = 5)
short J2_long_to_short_return() {
    long l = 100000L;
    return l;                           // MEDIUM: long → short return
}

// J3: double → int in ternary condition  (MEDIUM – base 4 + ternary 4 = 8 = HIGH)
void J3_double_to_int_ternary_cond() {
    double d = 2.5;
    int r = d ? 1 : 0;                 // HIGH: double → _Bool in ternary cond
    (void)r;
}

// J4: int → short in compound assignment  (MEDIUM – base 2 + compound 2 = 4)
void J4_int_to_short_compound() {
    short acc = 100;
    int delta = 40000;
    acc += delta;                       // MEDIUM: int → short compound assign
    (void)acc;
}

// J5: long long → int in array subscript  (MEDIUM/HIGH – base 3 + array 3 = 6)
void J5_ll_to_int_array_index() {
    int arr[10] = {0};
    long long idx = 3LL;
    (void)arr[idx];                     // MEDIUM: long long → int array index
}

// J6: double → int in switch condition  (MEDIUM – base 4 + switch 3 = 7)
void J6_double_to_int_switch() {
    double d = 2.9;
    switch ((int)d) {                   // explicit cast – won't trigger
        case 2: printf("two\n"); break;
    }
    // Note: implicit switch on double is a compile error; needs explicit cast
}

// J7: unsigned int → int in binary expression  (MEDIUM – base 2 + binary 2 = 4)
void J7_uint_to_int_binary() {
    unsigned int ui = 3000000000U;
    int i = 10;
    int result = i + ui;               // MEDIUM: int → unsigned in binary expr
    (void)result;
}

// J8: long long → int via compound assignment  (MEDIUM – base 3 + compound 2 = 5)
void J8_ll_to_int_compound() {
    int acc = 0;
    long long delta = 3000000000LL;
    acc += delta;                       // MEDIUM: long long → int compound
    (void)acc;
}

// ═══════════════════════════════════════════════════════════════════════════
//  SECTION K – Compound assignment & array subscript
// ═══════════════════════════════════════════════════════════════════════════

// K1: double → float compound assign  (MEDIUM – base 2 + compound 2 = 4)
void K1_double_to_float_compound() {
    float f = 1.0f;
    double delta = 0.123456789;
    f += delta;                         // MEDIUM: double → float +=
    (void)f;
}

// K2: long long → int via +=  (MEDIUM – base 3 + compound 2 = 5)
void K2_ll_to_int_pluseq() {
    int x = 0;
    long long big = 9999999999LL;
    x += big;                           // MEDIUM: long long → int via +=
    (void)x;
}

// K3: unsigned long long as array index (MEDIUM – base – actually fine, but…)
void K3_ull_as_index() {
    int arr[20] = {0};
    unsigned long long big_idx = 5ULL;
    // Direct use as index is normally widened; this is fine
    (void)arr[big_idx];
}

// K4: int → short via -=  (MEDIUM)
void K4_int_to_short_minuseq() {
    short s = 1000;
    int big = 30000;
    s -= big;                           // MEDIUM: int → short via -=
    (void)s;
}

// ═══════════════════════════════════════════════════════════════════════════
//  SECTION L – SAFE WIDENINGS – SHOULD ALL BE SUPPRESSED (not reported)
// ═══════════════════════════════════════════════════════════════════════════

void L_safe_widenings_suppressed() {
    // Integer widenings (all safe)
    signed char  sc  = 65;
    short        s   = sc;             // signed char → short        (widening)
    int          i   = s;             // short → int                 (widening)
    long         l   = i;             // int → long                  (widening)
    long long    ll  = l;             // long → long long            (widening)

    unsigned char  uc  = 200;
    unsigned short us  = uc;          // unsigned char → unsigned short
    unsigned int   ui  = us;          // unsigned short → unsigned int
    unsigned long  ul  = ui;          // unsigned int → unsigned long
    unsigned long long ull = ul;      // unsigned long → ull

    // Float widenings (all safe)
    float  f  = 3.14f;
    double d  = f;                    // float → double              (widening)
    long double ld = d;               // double → long double        (widening)

    // Integer → float widenings (safe)
    double d2  = i;                   // int → double                (widening)
    double d3  = ll;                  // long long → double          (widening)
    float  f2  = sc;                  // signed char → float         (widening)
    double d4  = uc;                  // unsigned char → double      (widening)

    (void)sc; (void)s; (void)i; (void)l; (void)ll;
    (void)uc; (void)us; (void)ui; (void)ul; (void)ull;
    (void)f; (void)d; (void)ld; (void)d2; (void)d3; (void)f2; (void)d4;
}

// ═══════════════════════════════════════════════════════════════════════════
//  Entry point
// ═══════════════════════════════════════════════════════════════════════════
int main() {
    // Section A: Float → Float
    A1_ld_to_double();  A2_ld_to_float();   A3_double_to_float();
    A4_double_to_float_funcarg();           A5_ld_to_float_loop();

    // Section B: Float → Signed Int
    B1_float_to_schar();    B2_float_to_short();    B3_float_to_int();
    B4_float_to_long();     B5_float_to_ll();       B6_double_to_schar();
    B7_double_to_short();   B8_double_to_int();     B9_double_to_long();
    B10_double_to_ll();     B11_ld_to_int();        B12_ld_to_ll();
    B13_double_to_int_loop(); B14_double_to_int_return();
    B15_float_to_int_funcarg();

    // Section C: Float → Unsigned Int
    C1_float_to_uchar();    C2_float_to_ushort();   C3_float_to_uint();
    C4_float_to_ulong();    C5_float_to_ull();      C6_double_to_uint();
    C7_double_to_ull();     C8_ld_to_uint();        C9_double_to_uint_loop();

    // Section D: Float → Bool
    D1_float_to_bool_if();   D2_double_to_bool_if();  D3_ld_to_bool_if();
    D4_double_to_bool_loop(); D5_float_to_bool_ternary();

    // Section E: Signed → Signed
    E1_ll_to_long();        E2_ll_to_int();         E3_ll_to_short();
    E4_ll_to_schar();       E5_long_to_int();       E6_long_to_short();
    E7_long_to_schar();     E8_int_to_short();      E9_int_to_schar();
    E10_int_to_char();      E11_short_to_schar();   E12_int_to_short_funcarg();
    E13_ll_to_int_loop();   E14_long_to_int_return();

    // Section F: Unsigned → Unsigned
    F1_ull_to_ulong();      F2_ull_to_uint();       F3_ull_to_ushort();
    F4_ull_to_uchar();      F5_ulong_to_uint();     F6_ulong_to_ushort();
    F7_uint_to_ushort();    F8_uint_to_uchar();     F9_ushort_to_uchar();
    F10_uint_to_uchar_funcarg();

    // Section G: Signed → Unsigned
    G1_int_to_uint();       G2_schar_to_uchar();    G3_short_to_ushort();
    G4_long_to_ulong();     G5_ll_to_ull();         G6_int_to_uchar();
    G7_int_to_ushort();     G8_ll_to_uint();        G9_int_to_uint_funcarg();
    G10_int_to_ull();

    // Section H: Unsigned → Signed
    H1_uint_to_int();       H2_uchar_to_schar();    H3_ushort_to_short();
    H4_ulong_to_long();     H5_ull_to_ll();         H6_ull_to_int();
    H7_uint_to_short();     H8_ulong_to_int();      H9_uint_to_int_funcarg();
    H10_ull_to_ll_funcarg();

    // Section I: Int → Bool
    I1_int_to_bool_if();    I2_long_to_bool_if();   I3_ll_to_bool_loop();
    I4_uint_to_bool_if();   I5_ull_to_bool_if();
    I6_short_to_bool_ternary();                      I7_char_to_bool_if();

    // Section J: Context variety
    J1_double_to_int_dowhile();    J2_long_to_short_return();
    J3_double_to_int_ternary_cond(); J4_int_to_short_compound();
    J5_ll_to_int_array_index();    J6_double_to_int_switch();
    J7_uint_to_int_binary();       J8_ll_to_int_compound();

    // Section K: Compound assignment
    K1_double_to_float_compound();  K2_ll_to_int_pluseq();
    K3_ull_as_index();              K4_int_to_short_minuseq();

    // Section L: Safe widenings (should produce ZERO findings)
    L_safe_widenings_suppressed();

    return 0;
}
