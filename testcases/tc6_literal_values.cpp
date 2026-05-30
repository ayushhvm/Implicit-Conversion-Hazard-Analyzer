/**
 * TC6: Literal Constant Value-Loss Detection
 *
 * Expected: ≥6 findings, ALL with a "Value Loss:" line shown
 *
 * This test case exercises the killer feature vs -Wconversion:
 * When the source expression is a compile-time constant, the tool uses
 * Clang's Expr::EvaluateAsFloat / EvaluateAsInt (APFloat / APSInt) to
 * compute the EXACT value that would be lost or corrupted.
 *
 * Compare with `clang -Wconversion` output:
 *   warning: implicit conversion changes value from 3.7 to 3
 * vs our tool:
 *   Value Loss: 3.7 → 3 (fractional loss: +0.7)
 *   Value Loss: 40000 → -25536 (overflow/wrap!)
 *   Value Loss: -5 → 4294967291 (negative→unsigned wrap!)
 *   Value Loss: 3.14159265358979 → 3.141593 (precision lost)
 */
#include <stdio.h>

/* TC6-A: double literal 3.7 → int  (fractional loss 0.7) */
void tc6a_float_frac_loss() {
    int pi_trunc = 3.7;             // Value Loss: 3.7 → 3 (fractional loss: +0.7)
    (void)pi_trunc;
}

/* TC6-B: long double 9.9L → int  (fractional loss 0.9) */
void tc6b_ld_to_int() {
    int x = 9.9L;                   // Value Loss: 9.9 → 9 (fractional loss: +0.9)
    (void)x;
}

/* TC6-C: double → float precision loss */
void tc6c_precision_loss() {
    float f = 3.141592653589793;    // Value Loss: 3.14159265358979 → 3.141593 (precision lost)
    (void)f;
}

/* TC6-D: int literal 40000 → short  (overflow/wrap) */
void tc6d_short_overflow() {
    short s = 40000;                // Value Loss: 40000 → -25536 (overflow/wrap!)
    (void)s;
}

/* TC6-E: int literal 200 → char  (overflow/wrap) */
void tc6e_char_overflow() {
    char c = 200;                   // Value Loss: 200 → -56 (overflow/wrap!)
    (void)c;
}

/* TC6-F: negative int literal → unsigned  (sign wrap) */
void tc6f_neg_to_uint() {
    unsigned int u = -5;            // Value Loss: -5 → 4294967291 (negative→unsigned wrap!)
    (void)u;
}

/* TC6-G: negative literal → unsigned long (max-range wrap) */
void tc6g_neg_to_ulong() {
    unsigned long ul = -1;          // Value Loss: -1 → 18446744073709551615
    (void)ul;
}

/* TC6-H: large float → int (bigger fractional part) */
void tc6h_large_float() {
    int y = 99.999f;                // Value Loss: 99.999 → 99 (fractional loss: ~0.999)
    (void)y;
}

int main() {
    tc6a_float_frac_loss();  tc6b_ld_to_int();
    tc6c_precision_loss();   tc6d_short_overflow();
    tc6e_char_overflow();    tc6f_neg_to_uint();
    tc6g_neg_to_ulong();     tc6h_large_float();
    return 0;
}
