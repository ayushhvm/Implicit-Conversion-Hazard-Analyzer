/**
 * TC4: Integer Narrowing Conversions
 *
 * Expected findings: ≥6 MEDIUM findings
 *
 * Category: Signed→Signed (narrow), Unsigned→Unsigned (narrow)
 *
 * Integer narrowing: assigning a wider integer to a narrower one silently
 * discards the high-order bits. For literal constants, the tool shows the
 * exact wrapped value.
 */
#include <stdio.h>
static void sink_short(short x)         { (void)x; }
static void sink_schar(signed char x)   { (void)x; }

/* TC4-A: long long → int (MEDIUM: value may be truncated) */
void tc4a_ll_to_int() {
    long long big = 3000000000LL;
    int i = big;                    // MEDIUM: long long→int (3B > INT_MAX)
    (void)i;
}

/* TC4-B: int literal 40000 → short:  Value Loss: 40000 → -25536 (overflow!) */
void tc4b_literal_short_overflow() {
    short s = 40000;                // MEDIUM: int→short, 40000 exceeds 32767
    (void)s;
}

/* TC4-C: int literal 200 → char:  Value Loss: 200 → -56 (overflow/wrap!) */
void tc4c_literal_char_overflow() {
    char c = 200;                   // MEDIUM: int→char, 200 > SCHAR_MAX(127)
    (void)c;
}

/* TC4-D: unsigned long long → unsigned int (high bits lost) */
void tc4d_ull_to_uint() {
    unsigned long long ull = 5000000000ULL;
    unsigned int ui = ull;          // MEDIUM: ull→uint (5B > UINT_MAX)
    (void)ui;
}

/* TC4-E: long → short as function argument */
void tc4e_long_funcarg() {
    long l = 5000000000L;
    sink_short(l);                  // MEDIUM: long→short, function_argument
}

/* TC4-F: int → short in compound assignment (+=) */
void tc4f_compound_assign() {
    short acc = 100;
    int delta = 40000;
    acc += delta;                   // MEDIUM: int→short, compound_assignment
    (void)acc;
}

/* TC4-G: long long → signed char (multi-step narrowing, rank diff = 4) */
void tc4g_ll_to_schar() {
    long long ll = 500LL;
    signed char sc = ll;            // MEDIUM: long long→signed char
    (void)sc;
}

int main() {
    tc4a_ll_to_int();           tc4b_literal_short_overflow();
    tc4c_literal_char_overflow(); tc4d_ull_to_uint();
    tc4e_long_funcarg();        tc4f_compound_assign();
    tc4g_ll_to_schar();
    return 0;
}
