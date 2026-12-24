#define _GNU_SOURCE

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <zmq.h>

#include "shared.h"

int parse_int(const char *text, int *value) {
    char *end;
    errno = 0;
    long number = strtol(text, &end, 10);

    if (text == end || *end != '\0' || errno == ERANGE || number < INT_MIN || number > INT_MAX) {
        return 0;
    }

    *value = (int)number;
    return 1;
}

long long milliseconds(void) {
    struct timespec time;
    clock_gettime(CLOCK_MONOTONIC, &time);
    return (long long)time.tv_sec * 1000 + time.tv_nsec / 1000000;
}

void *open_socket(void *context, pid_t pid, int bind_socket) {
    void *socket = zmq_socket(context, ZMQ_DEALER);
    if (socket == NULL) {
        return NULL;
    }

    char address[64];
    snprintf(address, sizeof(address), "ipc://@lab6-8-1-%ld", (long)pid);

    int linger = 1000;
    int result = zmq_setsockopt(socket, ZMQ_LINGER, &linger, sizeof(linger));
    if (result == 0) {
        if (bind_socket) {
            result = zmq_bind(socket, address);
        } else {
            result = zmq_connect(socket, address);
        }
    }

    if (result == -1) {
        zmq_close(socket);
        return NULL;
    }
    return socket;
}

int send_text(void *socket, const char *text) {
    int result;
    do {
        result = zmq_send(socket, text, strlen(text), ZMQ_DONTWAIT);
    } while (result == -1 && errno == EINTR);
    return result != -1;
}

int send_request(void *socket, size_t number, long long deadline, const char *text) {
    char *message;
    if (asprintf(&message, "%zu %lld %s", number, deadline, text) == -1) {
        return 0;
    }

    int sent = send_text(socket, message);
    free(message);
    return sent;
}

int send_reply(void *socket, size_t number, const char *text) {
    char *message;
    if (asprintf(&message, "%zu %s", number, text) == -1) {
        return 0;
    }

    int sent = send_text(socket, message);
    free(message);
    return sent;
}

char *receive_text(void *socket) {
    zmq_msg_t message;
    if (zmq_msg_init(&message) == -1) {
        return NULL;
    }

    int result;
    do {
        result = zmq_msg_recv(&message, socket, 0);
    } while (result == -1 && errno == EINTR);

    char *text = NULL;
    if (result != -1) {
        size_t size = zmq_msg_size(&message);
        text = malloc(size + 1);
        if (text != NULL) {
            memcpy(text, zmq_msg_data(&message), size);
            text[size] = '\0';
        }
    }

    zmq_msg_close(&message);
    return text;
}
