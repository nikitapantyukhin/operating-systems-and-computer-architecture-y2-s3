#include "contracts.h"
#include <math.h>

float Derivative(float A, float deltaX) {
    return (cosf(A + deltaX) - cosf(A - deltaX)) / (2 * deltaX);
}

float Pi(int K) {
    double result = 2.0;

    for (int i = 1; i <= K; i++) {
        result *= (4.0 * i * i) / (4.0 * i * i - 1);
    }

    return result;
}