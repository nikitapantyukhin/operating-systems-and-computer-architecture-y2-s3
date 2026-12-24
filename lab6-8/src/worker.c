#define _GNU_SOURCE

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <zmq.h>

#include "shared.h"

typedef struct {
    char *name;
    int value;
} Item;

char *execute(char *arguments, Item **items, size_t *count) {
    char *name = strtok(arguments, " \t");
    char *value = strtok(NULL, " \t");
    if (name == NULL || strtok(NULL, " \t") != NULL) {
        return strdup("Error: Invalid command");
    }

    if (strspn(name, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789") != strlen(name)) {
        return strdup("Error: Invalid name");
    }

    size_t i = 0;
    while (i < *count && strcmp((*items)[i].name, name) != 0) {
        i++;
    }

    if (value == NULL) {
        char *reply;
        int result;
        if (i == *count) {
            result = asprintf(&reply, "Ok: '%s' not found", name);
        } else {
            result = asprintf(&reply, "Ok: %d", (*items)[i].value);
        }
        if (result == -1) {
            return NULL;
        }
        return reply;
    }

    int number;
    if (!parse_int(value, &number)) {
        return strdup("Error: Invalid value");
    }

    if (i == *count) {
        char *copy = strdup(name);
        if (copy == NULL) {
            return NULL;
        }
        Item *temp = realloc(*items, (*count + 1) * sizeof(Item));
        if (temp == NULL) {
            free(copy);
            return NULL;
        }
        *items = temp;
        (*items)[i].name = copy;
        (*count)++;
    }

    (*items)[i].value = number;
    return strdup("Ok");
}

int main(int argc, char *argv[]) {
    int id;
    if (argc != 2 || !parse_int(argv[1], &id) || id == -1) {
        fprintf(stderr, "Usage: worker ID\n");
        return 1;
    }

    void *context = zmq_ctx_new();
    if (context == NULL) {
        perror("zmq_ctx_new");
        return 1;
    }

    void *parent = open_socket(context, getpid(), 1);
    if (parent == NULL) {
        perror("open_socket");
        zmq_ctx_term(context);
        return 1;
    }

    void *child = NULL;
    Item *items = NULL;
    size_t count = 0;
    int running = 1;
    int failed = 0;

    while (running) {
        zmq_pollitem_t sockets[2] = {0};
        sockets[0].socket = parent;
        sockets[0].events = ZMQ_POLLIN;
        sockets[1].fd = -1;
        if (child != NULL) {
            sockets[1].socket = child;
            sockets[1].events = ZMQ_POLLIN;
        }

        if (zmq_poll(sockets, 2, -1) == -1) {
            if (errno == EINTR) {
                continue;
            }
            perror("zmq_poll");
            failed = 1;
            break;
        }

        if (sockets[1].revents & ZMQ_POLLIN) {
            char *reply = receive_text(child);
            if (reply == NULL) {
                failed = 1;
                break;
            }
            if (!send_text(parent, reply)) {
                perror("send reply to parent");
            }
            free(reply);
        }

        if (!(sockets[0].revents & ZMQ_POLLIN)) {
            continue;
        }

        char *message = receive_text(parent);
        if (message == NULL) {
            failed = 1;
            break;
        }

        size_t number;
        long long deadline;
        char command[16];
        int target;
        int offset = 0;
        if (sscanf(message, "%zu %lld %15s %d %n", &number, &deadline, command, &target, &offset) != 4) {
            free(message);
            continue;
        }

        if (milliseconds() >= deadline) {
            free(message);
            continue;
        }

        if (target != id) {
            if (child == NULL || !send_text(child, message)) {
                if (!send_reply(parent, number, "Error: Node is unavailable")) {
                    perror("send error to parent");
                }
            }
            free(message);
            continue;
        }

        const char *reply = "Error: Invalid command";
        char *result = NULL;

        if (strcmp(command, "ping") == 0) {
            reply = "Ok";
        } else if (strcmp(command, "stop") == 0) {
            reply = "Ok";
        } else if (strcmp(command, "link") == 0) {
            int pid;
            if (parse_int(message + offset, &pid) && pid >= 0) {
                void *next = NULL;
                if (pid > 0) {
                    next = open_socket(context, (pid_t)pid, 0);
                }
                if (pid == 0 || next != NULL) {
                    if (child != NULL) {
                        zmq_close(child);
                    }
                    child = next;
                    reply = "Ok";
                } else {
                    reply = "Error: Cannot connect child";
                }
            }
        } else if (strcmp(command, "exec") == 0) {
            result = execute(message + offset, &items, &count);
            if (result != NULL) {
                reply = result;
            } else {
                reply = "Error: Out of memory";
            }
        }

        if (!send_reply(parent, number, reply)) {
            perror("send reply to parent");
        } else if (strcmp(command, "stop") == 0) {
            running = 0;
        }
        free(result);
        free(message);
    }

    for (size_t i = 0; i < count; i++) {
        free(items[i].name);
    }
    free(items);
    if (child != NULL) {
        zmq_close(child);
    }
    zmq_close(parent);
    zmq_ctx_term(context);
    return failed;
}
