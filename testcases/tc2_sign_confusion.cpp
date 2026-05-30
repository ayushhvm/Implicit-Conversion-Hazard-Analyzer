/**
 * TC2: Signed ↔ Unsigned Sign Confusion
 *
 * Expected findings: ≥6 MEDIUM findings
 *
 * Category: Signed → Unsigned (sign confusion), Unsigned → Signed (overflow)
 *
 * These are some of the most common real-world C/C++ bugs:
 *   - A negative int stored in unsigned wraps to a huge positive number
 *   - A large unsigned stored in signed overflows
 *
 * The literal value-loss feature shows the exact wrapped values.
 */
#include <stdio.h>
static void sink_uint(unsigned int x)  { (void)x; }
static void sink_int(int x)            { (void)x; }

/* TC2-A: negative int literal → unsigned int  (wrap shown: -5 → 4294967291) */
void tc2a_neg_int_to_uint() {
    unsigned int u = -5;            // MEDIUM: int→uint, -5→4294967291
    (void)u;
}

/* TC2-B: negative literal -1 → unsigned long  (max value!) */
void tc2b_neg_to_ulong() {
    unsigned long ul = -1;          // MEDIUM: int→ulong, -1→18446744073709551615
    (void)ul;
}

/* TC2-C: large unsigned int → signed int  (overflow: 3000000000 > INT_MAX) */
void tc2c_uint_to_int() {
    unsigned int big = 3000000000U;
    int i = big;                    // MEDIUM: uint→int, overflow!
    (void)i;
}

/* TC2-D: signed char → unsigned char  (negative → large positive) */
void tc2d_schar_to_uchar() {
    signed char sc = -10;
    unsigned char uc = sc;          // MEDIUM: signed char→unsigned char, -10→246
    (void)uc;
}

/* TC2-E: negative int → unsigned as function argument */
void tc2e_funcarg() {
    int neg = -1;
    sink_uint(neg);                 // MEDIUM: int→uint, function_argument
}

/* TC2-F: unsigned long long → signed long long  (ULL_MAX → -1) */
void tc2f_ull_to_ll() {
    unsigned long long top = 18446744073709551615ULL;
    long long ll = top;             // MEDIUM: ull→ll, overflow
    (void)ll;
}

/* TC2-G: unsigned int → int in binary expression */
void tc2g_binary_expr() {
    unsigned int u = 3000000000U;
    int base = 10;
    int result = base + u;          // MEDIUM: int→uint in binary_expression
    (void)result;
}

int main() {
    tc2a_neg_int_to_uint();  tc2b_neg_to_ulong();
    tc2c_uint_to_int();      tc2d_schar_to_uchar();
    tc2e_funcarg();          tc2f_ull_to_ll();
    tc2g_binary_expr();
    return 0;
}
