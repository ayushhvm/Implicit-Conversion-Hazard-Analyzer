/**
 * TC5: Implicit Boolean Conversions
 *
 * Expected findings: ≥5 MEDIUM, 1 HIGH
 *
 * Category: Float→Bool, SignedInt→Bool, UnsignedInt→Bool
 *
 * Using a floating-point or integer value where a bool is expected is
 * surprisingly dangerous:
 *   - `if (f)` where f == 1e-45 (denormal float) → TRUE but logically "zero"
 *   - `while (count)` where count is long long but printed as int → wrong
 *   - `val ? 1 : 0` where val is a float ratio → precision near-zero issue
 *
 * The fix: always use explicit comparisons (value != 0.0 or value != 0)
 */
#include <stdio.h>

/* TC5-A: float → _Bool in if-condition (base 3 + if 3 = 6, MEDIUM) */
void tc5a_float_if() {
    float epsilon = 0.0001f;
    if (epsilon) {                  // MEDIUM: float→_Bool, if_condition
        printf("epsilon set\n");   // 0.0001f is truthy — but 5e-45f is too!
    }
}

/* TC5-B: double → _Bool in if-condition (base 3 + if 3 = 6, MEDIUM) */
void tc5b_double_if() {
    double tiny = 1e-300;           // Very small but non-zero
    if (tiny) {                     // MEDIUM: double→_Bool
        printf("non-zero\n");
    }
}

/* TC5-C: long long → _Bool in if-condition (base 2 + if 3 = 5, MEDIUM) */
void tc5c_ll_if() {
    long long flags = 256LL;        // Only bit 8 set
    if (flags) {                    // MEDIUM: long long→_Bool
        printf("flags set\n");      // Use: if (flags & EXPECTED_MASK) instead
    }
}

/* TC5-D: HIGH — double → _Bool in while-loop (base 3 + loop 6 = 9) */
void tc5d_double_while_HIGH() {
    double countdown = 1.5;
    while (countdown) {             // HIGH: double→_Bool, loop_condition
        countdown -= 0.5;
        // If countdown becomes a denormal, this loops forever!
    }
}

/* TC5-E: float → _Bool in ternary condition (base 3 + ternary 4 = 7, MEDIUM) */
void tc5e_float_ternary() {
    float ratio = 0.5f;
    int r = ratio ? 1 : 0;          // MEDIUM: float→_Bool, ternary_condition
    (void)r;
}

/* TC5-F: unsigned int → _Bool in if-condition (base 2 + if 3 = 5, MEDIUM) */
void tc5f_uint_if() {
    unsigned int mask = 0xFF00U;
    if (mask) {                     // MEDIUM: uint→_Bool
        printf("mask active\n");
    }
}

int main() {
    tc5a_float_if();      tc5b_double_if();
    tc5c_ll_if();         tc5d_double_while_HIGH();
    tc5e_float_ternary(); tc5f_uint_if();
    return 0;
}
