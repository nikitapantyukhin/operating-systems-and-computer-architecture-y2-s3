#include <stdio.h>
#include "contracts.h"

int main() {
    int command;

    while (scanf("%d", &command) == 1) {
        if (command == 1) {
            float A, deltaX;

            if (scanf("%f %f", &A, &deltaX) != 2) {
                break;
            }

            if (deltaX == 0) {
                printf("Приращение не может быть равно нулю\n");
                continue;
            }

            printf("%f\n", Derivative(A, deltaX));

        } else if (command == 2) {
            int K;

            if (scanf("%d", &K) != 1) {
                break;
            }

            if (K <= 0) {
                printf("Количество итераций должно быть положительным\n");
                continue;
            }

            printf("%f\n", Pi(K));

        } else {
            printf("Неизвестная команда\n");
        }
    }

    return 0;
}