/**
 * test.cpp – Comprehensive test cases for the Implicit Conversion Analyzer
 *
 * Each conversion is annotated with its expected risk level.
 * Run the analyzer against this file to validate detection.
 *
 * Expected summary:
 *   HIGH   : 3  (loop conditions, unsigned←→signed in loop)
 *   MEDIUM : 7+ (if-conditions, assignments, return, function args)
 */

#include <stdio.h>

// ──────────────────────────────────────────────────────────────────────────────
// Test helpers
// ──────────────────────────────────────────────────────────────────────────────
static void takeInt(int x)   { (void)x; }
static void takeFloat(float x) { (void)x; }

// ──────────────────────────────────────────────────────────────────────────────
// 1. HIGH – double → int in for-loop condition
//    Score: base=4 (float→int) + context=6 (loop) = 10 ➜ HIGH
// ──────────────────────────────────────────────────────────────────────────────
void test_high_loop_double_to_int() {
    double limit = 4.8;

    for (int i = 0; i < limit; i++) {   // HIGH: double→int in loop condition
        printf("%d\n", i);
    }
}

// ──────────────────────────────────────────────────────────────────────────────
// 2. HIGH – double → int in while-loop condition
//    Score: base=4 + context=6 = 10 ➜ HIGH
// ──────────────────────────────────────────────────────────────────────────────
void test_high_while_double_to_int() {
    double countdown = 3.9;
    int i = 0;

    while (i < countdown) {            // HIGH: double→int (implicit in comparison)
        i++;
    }
}

// ──────────────────────────────────────────────────────────────────────────────
// 3. HIGH – double → _Bool in for-loop condition
//    Score: base=3 (_Bool) + context=6 (loop) = 9 ➜ HIGH
// ──────────────────────────────────────────────────────────────────────────────
void test_high_loop_double_to_bool() {
    double running = 1.5;
    for (; running;) {                 // HIGH: double→_Bool in loop condition
        running -= 0.5;
    }
}

// ──────────────────────────────────────────────────────────────────────────────
// 4. MEDIUM – double → _Bool in if-condition
//    Score: base=3 + context=3 = 6 ➜ MEDIUM
// ──────────────────────────────────────────────────────────────────────────────
void test_medium_if_double_to_bool() {
    double val = 3.2;
    if (val) {                         // MEDIUM: double→_Bool in if-condition
        printf("non-zero\n");
    }
}

// ──────────────────────────────────────────────────────────────────────────────
// 5. MEDIUM – double → int in variable assignment
//    Score: base=4 + context=2 = 6 ➜ MEDIUM
// ──────────────────────────────────────────────────────────────────────────────
void test_medium_assign_double_to_int() {
    int x = 3.7;                       // MEDIUM: double→int, loses fractional part
    (void)x;
}

// ──────────────────────────────────────────────────────────────────────────────
// 6. MEDIUM – float → int in variable initialization
//    Score: base=4 + context=2 = 6 ➜ MEDIUM
// ──────────────────────────────────────────────────────────────────────────────
void test_medium_assign_float_to_int() {
    float f = 9.99f;
    int y = f;                         // MEDIUM: float→int truncation
    (void)y;
}

// ──────────────────────────────────────────────────────────────────────────────
// 7. MEDIUM – double → int passed as function argument
//    Score: base=4 + context=2 = 6 ➜ MEDIUM
// ──────────────────────────────────────────────────────────────────────────────
void test_medium_funcarg_double_to_int() {
    double d = 7.7;
    takeInt(d);                        // MEDIUM: double→int as function argument
}

// ──────────────────────────────────────────────────────────────────────────────
// 8. MEDIUM – double → float as function argument (precision loss)
//    Score: base=2 + context=2 = 4 ➜ MEDIUM
// ──────────────────────────────────────────────────────────────────────────────
void test_medium_funcarg_double_to_float() {
    double precise = 3.14159265358979;
    takeFloat(precise);                // MEDIUM: double→float precision loss
}

// ──────────────────────────────────────────────────────────────────────────────
// 9. MEDIUM – int → char narrowing in assignment
//    Score: base=3 + context=2 = 5 ➜ MEDIUM
// ──────────────────────────────────────────────────────────────────────────────
void test_medium_assign_int_to_char() {
    int big = 300;
    char c = big;                      // MEDIUM: int→char, may overflow
    (void)c;
}

// ──────────────────────────────────────────────────────────────────────────────
// 10. MEDIUM – long → int narrowing in assignment
//     Score: base=3 + context=2 = 5 ➜ MEDIUM
// ──────────────────────────────────────────────────────────────────────────────
void test_medium_assign_long_to_int() {
    long bignum = 1000000000L;
    int small = bignum;                // MEDIUM: long→int may overflow
    (void)small;
}

// ──────────────────────────────────────────────────────────────────────────────
// 11. MEDIUM – double → int in return statement
//     Score: base=4 + context=3 = 7 ➜ MEDIUM
// ──────────────────────────────────────────────────────────────────────────────
int test_medium_return_double_to_int() {
    double pi = 3.14159;
    return pi;                         // MEDIUM: double→int truncation on return
}

// ──────────────────────────────────────────────────────────────────────────────
// 12. MEDIUM – int → unsigned int (sign confusion in assignment)
//     Score: base=2 + context=2 = 4 ➜ MEDIUM
// ──────────────────────────────────────────────────────────────────────────────
void test_medium_signed_to_unsigned() {
    int neg = -5;
    unsigned int u = neg;             // MEDIUM: signed→unsigned, wraps around
    (void)u;
}

// ──────────────────────────────────────────────────────────────────────────────
// 13. LOW (suppressed) – int → double widening
//     Score: filtered out entirely (pure widening)
// ──────────────────────────────────────────────────────────────────────────────
void test_low_int_to_double_suppressed() {
    int i = 42;
    double d = i;                      // LOW/filtered: safe widening, not reported
    (void)d;
}

// ──────────────────────────────────────────────────────────────────────────────
// 14. LOW (suppressed) – char → int widening
//     Score: filtered out (safe widening)
// ──────────────────────────────────────────────────────────────────────────────
void test_low_char_to_int_suppressed() {
    char ch = 'A';
    int n = ch;                        // LOW/filtered: char→int is safe
    (void)n;
}

// ──────────────────────────────────────────────────────────────────────────────
// 15. MEDIUM – double→_Bool in ternary condition
//     Score: base=3 + context=4 = 7 ➜ MEDIUM
// ──────────────────────────────────────────────────────────────────────────────
void test_medium_ternary_double_to_bool() {
    double ratio = 0.5;
    int result = ratio ? 1 : 0;       // MEDIUM: double→_Bool as ternary condition
    (void)result;
}

// ──────────────────────────────────────────────────────────────────────────────
// Entry point
// ──────────────────────────────────────────────────────────────────────────────
int main() {
    test_high_loop_double_to_int();
    test_high_while_double_to_int();
    test_high_loop_double_to_bool();
    test_medium_if_double_to_bool();
    test_medium_assign_double_to_int();
    test_medium_assign_float_to_int();
    test_medium_funcarg_double_to_int();
    test_medium_funcarg_double_to_float();
    test_medium_assign_int_to_char();
    test_medium_assign_long_to_int();
    test_medium_return_double_to_int();
    test_medium_signed_to_unsigned();
    test_low_int_to_double_suppressed();
    test_low_char_to_int_suppressed();
    test_medium_ternary_double_to_bool();

    return 0;
}
