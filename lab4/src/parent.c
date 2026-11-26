#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include "shared.h"

int main(void) {
    char *filename = NULL;
    size_t capacity = 0;

    printf("Выходной файл: ");
    fflush(stdout);
    ssize_t name_length = getline(&filename, &capacity, stdin);
    if (name_length == -1) {
        fprintf(stderr, "Нет имени выходного файла\n");
        free(filename);
        return 1;
    }
    if (filename[name_length - 1] == '\n') {
        filename[name_length - 1] = '\0';
    }
    if (filename[0] == '\0' || (strcmp(filename, "shared.dat") == 0 || strcmp(filename, "./shared.dat") == 0)) {
        fprintf(stderr, "Недопустимое имя выходного файла\n");
        free(filename);
        return 1;
    }

    int fd = open("shared.dat", O_RDWR | O_CREAT | O_TRUNC, 0600);
    if (fd == -1) {
        perror("open");
        free(filename);
        return 1;
    }
    if (ftruncate(fd, sizeof(Shared)) == -1) {
        perror("ftruncate");
        close(fd);
        free(filename);
        return 1;
    }

    Shared *ptr = mmap(NULL, sizeof(Shared), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (ptr == MAP_FAILED) {
        perror("mmap");
        close(fd);
        free(filename);
        return 1;
    }
    close(fd);

    if (sem_init(&ptr->empty, 1, 1) == -1) {
        perror("sem_init empty");
        munmap(ptr, sizeof(Shared));
        free(filename);
        return 1;
    }
    if (sem_init(&ptr->ready, 1, 0) == -1) {
        perror("sem_init ready");
        sem_destroy(&ptr->empty);
        munmap(ptr, sizeof(Shared));
        free(filename);
        return 1;
    }
    ptr->length = 0;
    ptr->finished = 0;
    ptr->error = 0;

    pid_t pid = fork();
    if (pid == -1) {
        perror("fork");
        sem_destroy(&ptr->ready);
        sem_destroy(&ptr->empty);
        munmap(ptr, sizeof(Shared));
        free(filename);
        return 1;
    }
    if (pid == 0) {
        execl("./child", "child", filename, (char *)NULL);
        perror("execl");
        ptr->error = 1;
        sem_post(&ptr->empty);
        _exit(1);
    }

    free(filename);
    printf("Вводите цифры построчно (Ctrl+D для завершения):\n");
    int failed = 0;

    while (1) {
        if (sem_wait(&ptr->empty) == -1) {
            perror("sem_wait empty");
            failed = 1;
            break;
        }
        if (ptr->error) {
            fprintf(stderr, "Ребенок сообщил об ошибке\n");
            failed = 1;
            break;
        }

        size_t length = 0;
        int ch = 0;
        while (length < sizeof(ptr->data) && (ch = getchar()) != EOF) {
            ptr->data[length++] = (char)ch;
            if (ch == '\n') {
                break;
            }
        }
        if (ferror(stdin)) {
            perror("stdin");
            failed = 1;
            break;
        }

        ptr->length = length;
        ptr->finished = (ch == EOF);

        if (sem_post(&ptr->ready) == -1) {
            perror("sem_post ready");
            failed = 1;
            break;
        }
        if (ch == EOF) {
            break;
        }
    }

    if (failed) {
        kill(pid, SIGTERM);
    }

    int status;
    if (waitpid(pid, &status, 0) == -1) {
        perror("waitpid");
        failed = 1;
    } else if (!failed && (!WIFEXITED(status) || WEXITSTATUS(status) != 0)) {
        fprintf(stderr, "Ребенок потерпел неудачу\n");
        failed = 1;
    }

    if (sem_destroy(&ptr->ready) == -1) {
        perror("sem_destroy ready");
        failed = 1;
    }
    if (sem_destroy(&ptr->empty) == -1) {
        perror("sem_destroy empty");
        failed = 1;
    }
    if (munmap(ptr, sizeof(Shared)) == -1) {
        perror("munmap");
        failed = 1;
    }
    if (unlink("shared.dat") == -1) {
        perror("unlink");
        failed = 1;
    }

    return failed ? 1 : 0;
}
