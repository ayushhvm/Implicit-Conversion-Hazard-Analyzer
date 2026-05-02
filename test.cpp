#include <stdio.h>

int main() {
    double limit = 4.8;

    for (int i = 0; i < limit; i++) {   // should be HIGH
        printf("%d\n", i);
    }

    double val = 3.2;
    if (val) {                          // MEDIUM
        printf("Hello\n");
    }

    int x = 3.7;                        // MEDIUM

    return 0;
}
