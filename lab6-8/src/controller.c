#define _GNU_SOURCE

#include <errno.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include <zmq.h>

#include "shared.h"

typedef struct {
    int id;
    pid_t pid;
    int parent;
    void *socket;
} Node;

typedef struct {
    size_t number;
    int id;
    long long deadline;
} Pending;

typedef struct {
    void *context;
    Node *nodes;
    size_t count;
    Pending *pending;
    size_t pending_count;
    size_t next_number;
} Controller;

size_t find_node(Controller *controller, int id) {
    for (size_t i = 0; i < controller->count; i++) {
        if (controller->nodes[i].id == id) {
            return i;
        }
    }
    return controller->count;
}

void reap_workers(Controller *controller) {
    for (size_t i = 0; i < controller->count; i++) {
        Node *node = &controller->nodes[i];
        if (node->pid > 0 && waitpid(node->pid, NULL, WNOHANG) == node->pid) {
            node->pid = 0;
        }
    }
}

void wait_worker(pid_t pid) {
    while (waitpid(pid, NULL, 0) == -1 && errno == EINTR) {
    }
}

size_t find_root(Controller *controller, size_t index) {
    while (index < controller->count && controller->nodes[index].pid > 0) {
        if (controller->nodes[index].parent == -1) {
            return index;
        }
        index = find_node(controller, controller->nodes[index].parent);
    }
    return controller->count;
}

void print_reply(int id, const char *reply) {
    if (reply == NULL) {
        printf("Error:%d: Node is unavailable\n", id);
    } else if (strncmp(reply, "Ok", 2) == 0) {
        printf("Ok:%d%s\n", id, reply + 2);
    } else if (strncmp(reply, "Error: ", 7) == 0) {
        printf("Error:%d: %s\n", id, reply + 7);
    } else {
        printf("Error:%d: Invalid response\n", id);
    }
    fflush(stdout);
}

void erase_pending(Controller *controller, size_t index) {
    for (size_t i = index; i + 1 < controller->pending_count; i++) {
        controller->pending[i] = controller->pending[i + 1];
    }
    controller->pending_count--;
}

int process_events(Controller *controller, int read_input) {
    zmq_pollitem_t *sockets = calloc(controller->count + 1, sizeof(zmq_pollitem_t));
    if (sockets == NULL) {
        perror("calloc");
        return -1;
    }

    sockets[0].fd = -1;
    if (read_input) {
        sockets[0].fd = STDIN_FILENO;
        sockets[0].events = ZMQ_POLLIN | ZMQ_POLLERR;
    }
    for (size_t i = 0; i < controller->count; i++) {
        sockets[i + 1].socket = controller->nodes[i].socket;
        sockets[i + 1].fd = -1;
        if (controller->nodes[i].socket != NULL) {
            sockets[i + 1].events = ZMQ_POLLIN;
        }
    }

    if (zmq_poll(sockets, (int)controller->count + 1, 100) == -1) {
        free(sockets);
        if (errno == EINTR) {
            return 0;
        }
        perror("zmq_poll");
        return -1;
    }

    for (size_t i = 0; i < controller->count; i++) {
        if (!(sockets[i + 1].revents & ZMQ_POLLIN)) {
            continue;
        }
        char *reply = receive_text(controller->nodes[i].socket);
        if (reply == NULL) {
            free(sockets);
            return -1;
        }

        size_t number;
        int offset = 0;
        if (sscanf(reply, "%zu %n", &number, &offset) == 1) {
            for (size_t j = 0; j < controller->pending_count; j++) {
                if (controller->pending[j].number == number) {
                    print_reply(controller->pending[j].id, reply + offset);
                    erase_pending(controller, j);
                    break;
                }
            }
        }
        free(reply);
    }

    long long now = milliseconds();
    for (size_t i = 0; i < controller->pending_count;) {
        if (now >= controller->pending[i].deadline) {
            print_reply(controller->pending[i].id, NULL);
            erase_pending(controller, i);
        } else {
            i++;
        }
    }

    int ready = sockets[0].revents != 0;
    free(sockets);
    return ready;
}

int wait_pending(Controller *controller) {
    while (controller->pending_count > 0) {
        if (process_events(controller, 0) == -1) {
            return 0;
        }
    }
    return 1;
}

int control_request(Controller *controller, size_t index, const char *command, pid_t child) {
    size_t root = find_root(controller, index);
    if (root == controller->count) {
        return 0;
    }

    char text[80];
    snprintf(text, sizeof(text), "%s %d %ld", command, controller->nodes[index].id, (long)child);
    size_t number = ++controller->next_number;
    void *socket = controller->nodes[root].socket;
    long long deadline = milliseconds() + TIMEOUT_MS;
    if (!send_request(socket, number, deadline, text)) {
        return 0;
    }

    while (milliseconds() < deadline) {
        zmq_pollitem_t item = {0};
        item.socket = socket;
        item.events = ZMQ_POLLIN;
        long remaining = (long)(deadline - milliseconds());
        if (remaining <= 0) {
            break;
        }
        if (zmq_poll(&item, 1, remaining) == -1) {
            if (errno == EINTR) {
                continue;
            }
            return 0;
        }
        if (!(item.revents & ZMQ_POLLIN)) {
            continue;
        }

        char *reply = receive_text(socket);
        if (reply == NULL) {
            return 0;
        }
        size_t reply_number;
        int offset = 0;
        int matched = sscanf(reply, "%zu %n", &reply_number, &offset) == 1 && reply_number == number;
        int ok = matched && strcmp(reply + offset, "Ok") == 0;
        free(reply);
        if (matched) {
            return ok;
        }
    }
    return 0;
}

void execute_command(Controller *controller, int id, const char *name, const char *value) {
    size_t target = find_node(controller, id);
    if (target == controller->count) {
        printf("Error:%d: Not found\n", id);
        return;
    }
    size_t root = find_root(controller, target);
    if (root == controller->count) {
        print_reply(id, NULL);
        return;
    }

    char *text;
    int result;
    if (value == NULL) {
        result = asprintf(&text, "exec %d %s", id, name);
    } else {
        result = asprintf(&text, "exec %d %s %s", id, name, value);
    }
    if (result == -1) {
        printf("Error:%d: Out of memory\n", id);
        return;
    }
    Pending *temp = realloc(controller->pending, (controller->pending_count + 1) * sizeof(Pending));
    if (temp == NULL) {
        free(text);
        printf("Error:%d: Out of memory\n", id);
        return;
    }
    controller->pending = temp;

    size_t number = ++controller->next_number;
    long long deadline = milliseconds() + TIMEOUT_MS;
    if (send_request(controller->nodes[root].socket, number, deadline, text)) {
        Pending pending = {number, id, deadline};
        controller->pending[controller->pending_count++] = pending;
    } else {
        print_reply(id, NULL);
    }
    free(text);
}

void create_node(Controller *controller, int id, int parent) {
    if (id == -1) {
        puts("Error: Invalid id");
        return;
    }
    if (find_node(controller, id) != controller->count) {
        puts("Error: Already exists");
        return;
    }

    size_t parent_index = find_node(controller, parent);
    if (parent != -1) {
        if (parent_index == controller->count) {
            puts("Error: Parent not found");
            return;
        }
        if (!control_request(controller, parent_index, "ping", 0)) {
            puts("Error: Parent is unavailable");
            return;
        }
        for (size_t i = 0; i < controller->count; i++) {
            if (controller->nodes[i].parent == parent) {
                puts("Error: Parent already has a child");
                return;
            }
        }
    }

    if (controller->count >= INT_MAX - 1) {
        puts("Error: Too many nodes");
        return;
    }
    Node *temp = realloc(controller->nodes, (controller->count + 1) * sizeof(Node));
    if (temp == NULL) {
        puts("Error: Out of memory");
        return;
    }
    controller->nodes = temp;

    char id_text[32];
    snprintf(id_text, sizeof(id_text), "%d", id);
    pid_t pid = fork();
    if (pid == -1) {
        perror("fork");
        return;
    }
    if (pid == 0) {
        execl("./worker", "worker", id_text, (char *)NULL);
        perror("execl worker");
        _exit(1);
    }

    Node node = {id, pid, parent, NULL};
    if (parent == -1) {
        node.socket = open_socket(controller->context, pid, 0);
    }
    controller->nodes[controller->count++] = node;

    int connected;
    if (parent == -1) {
        connected = node.socket != NULL;
    } else {
        connected = control_request(controller, parent_index, "link", pid);
    }
    if (!connected || !control_request(controller, controller->count - 1, "ping", 0)) {
        if (parent != -1 && connected) {
            control_request(controller, parent_index, "link", 0);
        }
        if (node.socket != NULL) {
            zmq_close(node.socket);
        }
        controller->count--;
        kill(pid, SIGTERM);
        wait_worker(pid);
        puts("Error: Worker failed");
        return;
    }
    printf("Ok: %ld\n", (long)pid);
}

void remove_node(Controller *controller, int id) {
    size_t target = find_node(controller, id);
    if (target == controller->count) {
        puts("Error: Not found");
        return;
    }

    size_t child = controller->count;
    for (size_t i = 0; i < controller->count; i++) {
        if (controller->nodes[i].parent == id) {
            child = i;
            break;
        }
    }
    int parent = controller->nodes[target].parent;
    pid_t child_pid = 0;
    if (child != controller->count) {
        child_pid = controller->nodes[child].pid;
    }

    void *new_root = NULL;
    if (parent == -1 && child_pid > 0) {
        new_root = open_socket(controller->context, child_pid, 0);
        if (new_root == NULL) {
            puts("Error: Cannot connect child");
            return;
        }
    }

    if (!control_request(controller, target, "stop", 0)) {
        if (new_root != NULL) {
            zmq_close(new_root);
        }
        puts("Error: Node is unavailable");
        return;
    }
    wait_worker(controller->nodes[target].pid);

    int connected = 1;
    if (parent == -1) {
        zmq_close(controller->nodes[target].socket);
    } else {
        size_t parent_index = find_node(controller, parent);
        connected = control_request(controller, parent_index, "link", child_pid);
    }
    if (child != controller->count) {
        controller->nodes[child].parent = parent;
        controller->nodes[child].socket = new_root;
    }
    for (size_t i = target; i + 1 < controller->count; i++) {
        controller->nodes[i] = controller->nodes[i + 1];
    }
    controller->count--;
    if (connected) {
        puts("Ok");
    } else {
        puts("Error: Cannot reconnect child");
    }
}

void ping_all(Controller *controller) {
    int first = 1;
    printf("Ok: ");
    for (size_t i = 0; i < controller->count; i++) {
        if (!control_request(controller, i, "ping", 0)) {
            if (!first) {
                putchar(';');
            }
            printf("%d", controller->nodes[i].id);
            first = 0;
        }
    }
    if (first) {
        printf("-1");
    }
    putchar('\n');
}

void shutdown_workers(Controller *controller) {
    reap_workers(controller);
    for (size_t i = controller->count; i > 0; i--) {
        Node *node = &controller->nodes[i - 1];
        if (node->pid > 0) {
            if (!control_request(controller, i - 1, "stop", 0)) {
                kill(node->pid, SIGKILL);
            }
            wait_worker(node->pid);
            node->pid = 0;
        }
        if (node->socket != NULL) {
            zmq_close(node->socket);
        }
    }
}

int main(void) {
    Controller controller = {0};
    controller.context = zmq_ctx_new();
    if (controller.context == NULL) {
        perror("zmq_ctx_new");
        return 1;
    }

    setvbuf(stdin, NULL, _IONBF, 0);
    char *line = NULL;
    size_t capacity = 0;
    int failed = 0;
    printf("> ");
    fflush(stdout);

    while (1) {
        int ready = process_events(&controller, 1);
        if (ready == -1) {
            failed = 1;
            break;
        }
        if (!ready) {
            continue;
        }
        if (getline(&line, &capacity, stdin) == -1) {
            failed = ferror(stdin) != 0;
            break;
        }
        reap_workers(&controller);

        char *args[5];
        int count = 0;
        char *token = strtok(line, " \t\r\n");
        while (token != NULL && count < 5) {
            args[count++] = token;
            token = strtok(NULL, " \t\r\n");
        }

        int id;
        int parent;
        if (count == 1 && strcmp(args[0], "exit") == 0) {
            break;
        }
        if (count > 0 && strcmp(args[0], "exec") == 0) {
            if (count < 2 || !parse_int(args[1], &id)) {
                puts("Error: Invalid command");
            } else if (count != 3 && count != 4) {
                printf("Error:%d: Invalid command\n", id);
            } else {
                char *value = NULL;
                if (count == 4) {
                    value = args[3];
                }
                execute_command(&controller, id, args[2], value);
            }
        } else if (count > 0) {
            if (!wait_pending(&controller)) {
                failed = 1;
                break;
            }
            if (count == 1 && strcmp(args[0], "pingall") == 0) {
                ping_all(&controller);
            } else if (count == 3 && strcmp(args[0], "create") == 0 && parse_int(args[1], &id) && parse_int(args[2], &parent)) {
                create_node(&controller, id, parent);
            } else if (count == 2 && strcmp(args[0], "remove") == 0 && parse_int(args[1], &id)) {
                remove_node(&controller, id);
            } else {
                puts("Error: Invalid command");
            }
        }
        printf("> ");
        fflush(stdout);
    }

    if (!failed && !wait_pending(&controller)) {
        failed = 1;
    }
    shutdown_workers(&controller);
    free(controller.pending);
    free(controller.nodes);
    free(line);
    zmq_ctx_term(controller.context);
    return failed;
}
