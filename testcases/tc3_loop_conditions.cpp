/**
 * TC3: HIGH-Risk Loop Conditions
 *
 * Expected findings: ≥4 HIGH findings
 *
 * A loop-condition context adds +6 to the risk score, making even moderately
 * risky conversions HIGH risk. This is because a bug in a loop condition
 * fires on EVERY iteration — it's extremely hard to detect at runtime and
 * typically manifests as an infinite loop or wrong loop count.
 *
 * Examples of real bugs this catches:
 *   - for (int i = 0; i < count; i++) where count is double → infinite loop
 *   - while (f) where f is float → loop terminates based on FP precision
 */
#include <stdio.h>

/* TC3-A: HIGH — double used as for-loop upper bound (base 4 + loop 6 = 10) */
void tc3a_double_for_bound() {
    double limit = 4.8;
    // Every iteration: double 4.8 is implicitly converted to int 4
    // The loop runs 5 times (0..4) but limit "should" have ended at 4.8
    for (int i = 0; i < limit; i++) {  // HIGH: double→int, loop_condition
        printf("%d ", i);
    }
    printf("\n");
}

/* TC3-B: HIGH — float → _Bool in while loop (base 3 + loop 6 = 9) */
void tc3b_float_while() {
    float remaining = 3.5f;
    // Bug potential: if remaining becomes a denormal (~1e-45), still truthy!
    while (remaining) {                 // HIGH: float→_Bool, loop_condition
        remaining -= 1.0f;
    }
}

/* TC3-C: HIGH — long long → _Bool in do-while (base 2 + loop 6 = 8) */
void tc3c_ll_dowhile() {
    long long count = 5LL;
    do {
        count--;
    } while (count);                    // HIGH: long long→_Bool, loop_condition
}

/* TC3-D: HIGH — double → _Bool in while (base 3 + loop 6 = 9) */
void tc3d_double_while() {
    double val = 2.5;
    // Dangerous: 2.5 - 0.5 - 0.5 - 0.5 - 0.5 - 0.5 = exactly 0.0? Maybe not!
    // FP arithmetic may leave a tiny residual that is still "truthy"
    while (val) {                       // HIGH: double→_Bool, loop_condition
        val -= 0.5;
    }
}

int main() {
    tc3a_double_for_bound();
    tc3b_float_while();
    tc3c_ll_dowhile();
    tc3d_double_while();
    return 0;
}
