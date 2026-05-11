#include "client.h"
#include <string.h>

static Client clients[MAX_CLIENTS];

void client_init(void) {
    for (int i = 0; i < MAX_CLIENTS; i++) {
        clients[i].active = 0;
        clients[i].authenticated = 0;
        clients[i].room_id = -1;
        clients[i].user_id = -1;
        clients[i].username[0] = '\0';
    }
}

int client_add(int socket_fd) {
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (!clients[i].active) {
            clients[i].active = 1;
            clients[i].socket_fd = socket_fd;
            clients[i].user_id = -1;
            clients[i].authenticated = 0;
            clients[i].room_id = -1;
            clients[i].username[0] = '\0';
            return 0;
        }
    }
    return -1;
}

void client_remove(int socket_fd) {
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].active && clients[i].socket_fd == socket_fd) {
            clients[i].active = 0;
            clients[i].authenticated = 0;
            clients[i].room_id = -1;
            clients[i].username[0] = '\0';
            clients[i].user_id = -1;
            return;
        }
    }
}

void client_set_identity(int socket_fd, int user_id, const char *username) {
    Client *c = client_get_by_socket(socket_fd);
    if (!c) {
        return;
    }

    c->user_id = user_id;
    strncpy(c->username, username, USERNAME_LEN - 1);
    c->username[USERNAME_LEN - 1] = '\0';
}

Client* client_get_by_socket(int socket_fd) {
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].active && clients[i].socket_fd == socket_fd) {
            return &clients[i];
        }
    }
    return NULL;
}

Client* client_get_by_id(int user_id) {
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].active && clients[i].user_id == user_id) {
            return &clients[i];
        }
    }
    return NULL;
}

Client* clients_get_all(void) {
    return clients;
}
