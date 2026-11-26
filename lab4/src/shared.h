#pragma once

#include <semaphore.h>
#include <stddef.h>

typedef struct {
    sem_t empty;
    sem_t ready;
    size_t length;
    int finished;
    int error;
    char data[4096];
} Shared;
