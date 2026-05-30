/**
 * TC1: Float-to-Integer Conversions
 *
 * Expected findings: ≥5 MEDIUM, 1 HIGH
 *
 * Category: Float → Signed Int / Float → Float (narrowing)
 *
 * Demonstrates:
 *   - Literal value-loss computation (3.7 → 3, 9.9L → 9)
 *   - Context variety: var_init, func_arg, return, loop_condition (HIGH)
 *   - All three float widths: float, double, long double
 */
#include <stdio.h>
static void sink_int(int x)   { (void)x; }
static void sink_short(short x) { (void)x; }

/* TC1-A: double literal → int: Value Loss shown ("3.7 → 3, loss 0.7") */
void tc1a_double_literal() {
    int pi = 3.14159;               // MEDIUM: double → int, value_init
    (void)pi;
}

/* TC1-B: float → int (runtime variable) */
void tc1b_float_to_int() {
    float f = 9.99f;
    int   i = f;                    // MEDIUM: float → int
    (void)i;
}

/* TC1-C: double → short (range + precision loss) */
void tc1c_double_to_short() {
    double d = 50000.9;
    short  s = d;                   // MEDIUM: double → short
    (void)s;
}

/* TC1-D: double → int as function argument */
void tc1d_funcarg() {
    double res = 7.8;
    sink_int(res);                  // MEDIUM: double → int, function_argument
}

/* TC1-E: long double literal → int: Value Loss shown ("9.9 → 9, loss 0.9") */
void tc1e_ld_literal() {
    int x = 9.9L;                   // MEDIUM: long double → int
    (void)x;
}

/* TC1-F: HIGH RISK — double → int in for-loop condition */
void tc1f_loop_HIGH() {
    double limit = 4.8;
    for (int i = 0; i < limit; i++) {  // HIGH: double→int, loop_condition
        printf("%d ", i);
    }
    printf("\n");
}

/* TC1-G: float → short as return value */
short tc1g_return_short() {
    float f = 35000.5f;
    return f;                       // MEDIUM: float → short, return_value
}

int main() {
    tc1a_double_literal();  tc1b_float_to_int();
    tc1c_double_to_short(); tc1d_funcarg();
    tc1e_ld_literal();      tc1f_loop_HIGH();
    (void)tc1g_return_short();
    return 0;
}
