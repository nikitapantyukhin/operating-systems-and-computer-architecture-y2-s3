#include "contracts.h"
#include <math.h>

float Derivative(float A, float deltaX) {
    return (cosf(A + deltaX) - cosf(A)) / deltaX;
}

float Pi(int K) {
    double result = 0.0;

    for (int i = 0; i < K; i++) {
        if (i % 2 == 0) {
            result += 1.0 / (2.0 * i + 1);
        } else {
            result -= 1.0 / (2.0 * i + 1);
        }
    }

    return 4.0 * result;
}