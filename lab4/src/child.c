#include <stdio.h>
#include <limits.h>
#include <ctype.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include "shared.h"

int main(int argc, char *argv[]) {
    if (argc != 2) {
        fprintf(stderr, "Отсутствует имя выходного файла\n");
        return 1;
    }

    int fd = open("shared.dat", O_RDWR);
    if (fd == -1) {
        perror("open");
        return 1;
    }
    Shared *ptr = mmap(NULL, sizeof(Shared), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (ptr == MAP_FAILED) {
        perror("mmap");
        close(fd);
        return 1;
    }
    close(fd);

    FILE *out = fopen(argv[1], "w");
    if (out == NULL) {
        perror("fopen");
        ptr->error = 1;
        sem_post(&ptr->empty);
        munmap(ptr, sizeof(Shared));
        return 1;
    }

    long long sum = 0;
    long long number = 0;
    int sign = 1;
    int started = 0;
    int digits = 0;
    int has_number = 0;
    int failed = 0;

    while (1) {
        if (sem_wait(&ptr->ready) == -1) {
            perror("sem_wait ready");
            ptr->error = 1;
            sem_post(&ptr->empty);
            failed = 1;
            break;
        }

        size_t length = ptr->length;
        int finished = ptr->finished;

        for (size_t i = 0; i <= length; i++) {
            int ch;
            if (i == length) {
                if (!finished || (!started && !has_number)) {
                    break;
                }
                ch = '\n';
            } else {
                ch = (unsigned char)ptr->data[i];
            }

            if (ch == '+' || ch == '-') {
                if (started) {
                    failed = 1;
                    break;
                }
                started = 1;
                if (ch == '-') {
                    sign = -1;
                } else {
                    sign = 1;
                }
            } else if (ch >= '0' && ch <= '9') {
                if (!started) {
                    started = 1;
                    sign = 1;
                }
                digits = 1;
                int digit = ch - '0';
                long long limit = (sign == -1) ? -(long long)INT_MIN : INT_MAX;
                if (number > (limit - digit) / 10) {
                    failed = 1;
                    break;
                }
                number = number * 10 + digit;
            } else if (isspace((unsigned char)ch)) {
                if (started) {
                    if (!digits) {
                        failed = 1;
                        break;
                    }
                    long long value = sign * number;
                    if ((value > 0 && sum > LLONG_MAX - value) || (value < 0 && sum < LLONG_MIN - value)) {
                        failed = 1;
                        break;
                    }
                    sum += value;
                    number = 0;
                    sign = 1;
                    started = 0;
                    digits = 0;
                    has_number = 1;
                }
                if (ch == '\n') {
                    if (!has_number || fprintf(out, "%lld\n", sum) < 0) {
                        failed = 1;
                        break;
                    }
                    sum = 0;
                    has_number = 0;
                }
            } else {
                failed = 1;
                break;
            }
        }

        if (failed) {
            fprintf(stderr, "Неверный номер, пустая строка или ошибка вывода\n");
            ptr->error = 1;
        }

        if (sem_post(&ptr->empty) == -1) {
            perror("sem_post empty");
            failed = 1;
        }
        if (finished || failed) {
            break;
        }
    }

    if (fclose(out) == EOF) {
        perror("fclose");
        failed = 1;
    }
    if (munmap(ptr, sizeof(Shared)) == -1) {
        perror("munmap");
        failed = 1;
    }
    return failed ? 1 : 0;
}
