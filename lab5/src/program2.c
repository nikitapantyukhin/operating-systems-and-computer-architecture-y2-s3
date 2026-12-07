#include <stdio.h>
#include <dlfcn.h>

int main() {
    int library = 1;

    void *handle = dlopen("./build/lib1.so", RTLD_NOW);

    if (handle == NULL) {
        printf("Не удалось загрузить библиотеку\n");
        return 1;
    }

    float (*derivative)(float, float) = (float (*)(float, float)) dlsym(handle, "Derivative");
    float (*pi)(int) = (float (*)(int)) dlsym(handle, "Pi");

    if (derivative == NULL || pi == NULL) {
        printf("Не удалось получить адреса функций\n");
        dlclose(handle);
        return 1;
    }

    printf("Подключена библиотека №%d\n", library);

    int command;

    while (scanf("%d", &command) == 1) {
        if (command == 0) {
            dlclose(handle);

            if (library == 1) {
                library = 2;
                handle = dlopen("./build/lib2.so", RTLD_NOW);
            } else {
                library = 1;
                handle = dlopen("./build/lib1.so", RTLD_NOW);
            }

            if (handle == NULL) {
                printf("Не удалось загрузить библиотеку\n");
                return 1;
            }

            derivative = (float (*)(float, float)) dlsym(handle, "Derivative");
            pi = (float (*)(int)) dlsym(handle, "Pi");

            if (derivative == NULL || pi == NULL) {
                printf("Не удалось получить адреса функций\n");
                dlclose(handle);
                return 1;
            }

            printf("Подключена библиотека №%d\n", library);

        } else if (command == 1) {
            float A, deltaX;

            if (scanf("%f %f", &A, &deltaX) != 2) {
                break;
            }

            if (deltaX == 0) {
                printf("Приращение не может быть равно нулю\n");
                continue;
            }

            printf("%f\n", derivative(A, deltaX));

        } else if (command == 2) {
            int K;

            if (scanf("%d", &K) != 1) {
                break;
            }

            if (K <= 0) {
                printf("Количество итераций должно быть положительным\n");
                continue;
            }

            printf("%f\n", pi(K));

        } else {
            printf("Неизвестная команда\n");
        }
    }

    dlclose(handle);

    return 0;
}