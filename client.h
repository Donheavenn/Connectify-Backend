#ifndef CLIENT_H
#define CLIENT_H

#include "config.h"
#include "protocol.h"

typedef struct {
    int socket_fd;
    int user_id;
    char username[USERNAME_LEN];
    int authenticated;
    int room_id;
    int active;
} Client;

void client_init(void);
int client_add(int socket_fd);
void client_remove(int socket_fd);

void client_set_identity(int socket_fd, int user_id, const char *username);

Client* client_get_by_socket(int socket_fd);
Client* client_get_by_id(int user_id);
Client* clients_get_all(void);

#endif
