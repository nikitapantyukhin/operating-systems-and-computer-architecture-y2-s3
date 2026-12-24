#pragma once

#include <stddef.h>
#include <sys/types.h>

#define TIMEOUT_MS 2000

int parse_int(const char *text, int *value);
long long milliseconds(void);
void *open_socket(void *context, pid_t pid, int bind_socket);
int send_text(void *socket, const char *text);
int send_request(void *socket, size_t number, long long deadline, const char *text);
int send_reply(void *socket, size_t number, const char *text);
char *receive_text(void *socket);
