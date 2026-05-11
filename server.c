#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/select.h>

#include "protocol.h"
#include "server.h"
#include "config.h"
#include "client.h"
#include "room.h"
#include "db.h"

static int server_fd;
static struct sockaddr_in server_addr;

/* Initialize Server Socket */
static void server_init(void) {
    printf("Server INIT...\n");

    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) {
        perror("Socket Error");
        exit(EXIT_FAILURE);
    }

    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(PORT);

    if (bind(server_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("Bind Error");
        exit(EXIT_FAILURE);
    }

    if (listen(server_fd, 10) < 0) {
        perror("Listen Error");
        exit(EXIT_FAILURE);
    }

    printf("Server Listening ON Port: %d\n", PORT);
}

/* Accept new client */
static void handle_new_connection(void) {
    struct sockaddr_in client_addr;
    socklen_t addr_len = sizeof(client_addr);

    int client_fd = accept(server_fd, (struct sockaddr *)&client_addr, &addr_len);
    if (client_fd < 0) {
        perror("Accept Error");
        return;
    }

    if (client_add(client_fd) < 0) {
        printf("Maximum Clients Reached. Connection Rejected.\n");
        close(client_fd);
        return;
    }

    printf("New Client Connected (Socket: %d)\n", client_fd);
}

/* Send message to room members except sender */
static void send_to_room_members(Message *msg) {
    Room *r = room_get_by_id(msg->room_id);
    if (!r) {
        printf("Room %d not found\n", msg->room_id);
        return;
    }

    for (int i = 0; i < r->member_count; i++) {
        int member_id = r->members[i];

        if (member_id == msg->from_id) {
            continue;
        }

        Client *dest = client_get_by_id(member_id);
        if (dest && dest->active) {
            send(dest->socket_fd, msg, sizeof(Message), 0);
        }
    }
}

static void send_private_history(Client *c, int user1_id, int user2_id) {
    Message history[50];
    int count = db_get_private_history(user1_id, user2_id, history, 50);

    if (count < 0) {
        Message response;
        memset(&response, 0, sizeof(response));
        response.type = MSG_SERVER_RESPONSE;
        strcpy(response.payload, "Failed to load private history");
        send(c->socket_fd, &response, sizeof(response), 0);
        return;
    }

    for (int i = 0; i < count; i++) {
        history[i].type = MSG_HISTORY_PRIVATE_RESPONSE;
        send(c->socket_fd, &history[i], sizeof(Message), 0);
    }

    Message end_msg;
    memset(&end_msg, 0, sizeof(end_msg));
    end_msg.type = MSG_SERVER_RESPONSE;
    strcpy(end_msg.payload, "End of private history");
    send(c->socket_fd, &end_msg, sizeof(end_msg), 0);
}

static void send_room_history(Client *c, int room_id) {
    Message history[50];
    int count = db_get_room_history(room_id, history, 50);

    if (count < 0) {
        Message response;
        memset(&response, 0, sizeof(response));
        response.type = MSG_SERVER_RESPONSE;
        strcpy(response.payload, "Failed to load room history");
        send(c->socket_fd, &response, sizeof(response), 0);
        return;
    }

    for (int i = 0; i < count; i++) {
        history[i].type = MSG_HISTORY_ROOM_RESPONSE;
        send(c->socket_fd, &history[i], sizeof(Message), 0);
    }

    Message end_msg;
    memset(&end_msg, 0, sizeof(end_msg));
    end_msg.type = MSG_SERVER_RESPONSE;
    strcpy(end_msg.payload, "End of room history");
    send(c->socket_fd, &end_msg, sizeof(end_msg), 0);
}

static void send_online_users(Client *c) {
    Client *all = clients_get_all();

    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (all[i].active && all[i].authenticated) {
            Message response;
            memset(&response, 0, sizeof(response));

            response.type = MSG_LIST_USERS_RESPONSE;
            response.to_id = all[i].user_id;
            strncpy(response.username, all[i].username, USERNAME_LEN - 1);
            response.username[USERNAME_LEN - 1] = '\0';

            send(c->socket_fd, &response, sizeof(response), 0);
        }
    }

    Message end_msg;
    memset(&end_msg, 0, sizeof(end_msg));
    end_msg.type = MSG_SERVER_RESPONSE;
    strcpy(end_msg.payload, "End of user list");
    send(c->socket_fd, &end_msg, sizeof(end_msg), 0);
}

static void send_room_list(Client *c) {
    Room *rooms = room_get_all();

    for (int i = 0; i < MAX_ROOMS; i++) {
        if (rooms[i].active) {
            Message response;
            memset(&response, 0, sizeof(response));

            response.type = MSG_LIST_ROOMS_RESPONSE;
            response.room_id = rooms[i].room_id;
            strncpy(response.payload, rooms[i].name, MESSAGE_LEN - 1);
            response.payload[MESSAGE_LEN - 1] = '\0';

            send(c->socket_fd, &response, sizeof(response), 0);
        }
    }

    Message end_msg;
    memset(&end_msg, 0, sizeof(end_msg));
    end_msg.type = MSG_SERVER_RESPONSE;
    strcpy(end_msg.payload, "End of room list");
    send(c->socket_fd, &end_msg, sizeof(end_msg), 0);
}

static void send_room_members(Client *c, int room_id) {
    Room *r = room_get_by_id(room_id);

    if (!r) {
        Message response;
        memset(&response, 0, sizeof(response));
        response.type = MSG_SERVER_RESPONSE;
        strcpy(response.payload, "Room not found");
        send(c->socket_fd, &response, sizeof(response), 0);
        return;
    }

    for (int i = 0; i < r->member_count; i++) {
        Message response;
        memset(&response, 0, sizeof(response));

        response.type = MSG_LIST_MEMBERS_RESPONSE;
        response.room_id = room_id;
        response.to_id = r->members[i];

        send(c->socket_fd, &response, sizeof(response), 0);
    }

    Message end_msg;
    memset(&end_msg, 0, sizeof(end_msg));
    end_msg.type = MSG_SERVER_RESPONSE;
    strcpy(end_msg.payload, "End of room members list");
    send(c->socket_fd, &end_msg, sizeof(end_msg), 0);
}

/* Handle client message */
static void handle_client_message(Client *c) {
    Message msg;
    int bytes = recv(c->socket_fd, &msg, sizeof(Message), 0);

    if (bytes <= 0) {
        printf("Client Disconnected (socket: %d)\n", c->socket_fd);
        client_remove(c->socket_fd);
        return;
    }

    switch (msg.type) {
        case MSG_REGISTER: {
            if (c->authenticated) {
                printf("Client already authenticated\n");
                break;
            }

            if (strlen(msg.username) == 0 || strlen(msg.phone) == 0 || strlen(msg.payload) == 0) {
                Message response;
                memset(&response, 0, sizeof(response));
                response.type = MSG_SERVER_RESPONSE;
                strcpy(response.payload, "Registration failed: username, phone, and password are required");
                send(c->socket_fd, &response, sizeof(response), 0);
                break;
            }

            int user_id = db_register_user(msg.username, msg.phone, msg.payload);
            if (user_id < 0) {
                Message response;
                memset(&response, 0, sizeof(response));
                response.type = MSG_SERVER_RESPONSE;
                strcpy(response.payload, "Registration failed: username or phone may already exist");
                send(c->socket_fd, &response, sizeof(response), 0);
                break;
            }

            client_set_identity(c->socket_fd, user_id, msg.username);
            c->authenticated = 1;

            printf("User '%s' registered with ID %d\n", msg.username, user_id);

            Message response;
            memset(&response, 0, sizeof(response));
            response.type = MSG_SERVER_RESPONSE;
            response.from_id = 0;
            response.to_id = user_id;
            response.room_id = -1;
            strcpy(response.payload, "Registration successful");

            send(c->socket_fd, &response, sizeof(response), 0);
            break;
        }

        case MSG_LOGIN: {
            if (c->authenticated) {
                printf("Client already authenticated\n");
                break;
            }

            if (strlen(msg.username) == 0 || strlen(msg.payload) == 0) {
                Message response;
                memset(&response, 0, sizeof(response));
                response.type = MSG_SERVER_RESPONSE;
                strcpy(response.payload, "Login failed: username and password are required");
                send(c->socket_fd, &response, sizeof(response), 0);
                break;
            }

            int user_id = db_authenticate_user(msg.username, msg.payload);
            if (user_id < 0) {
                Message response;
                memset(&response, 0, sizeof(response));
                response.type = MSG_SERVER_RESPONSE;
                strcpy(response.payload, "Login failed: invalid username or password");
                send(c->socket_fd, &response, sizeof(response), 0);
                break;
            }

            client_set_identity(c->socket_fd, user_id, msg.username);
            c->authenticated = 1;

            printf("User '%s' logged in with ID %d\n", msg.username, user_id);

            Message response;
            memset(&response, 0, sizeof(response));
            response.type = MSG_SERVER_RESPONSE;
            response.from_id = 0;
            response.to_id = user_id;
            response.room_id = -1;
            strcpy(response.payload, "Login successful");

            send(c->socket_fd, &response, sizeof(response), 0);
            break;
        }

        case MSG_PRIVATE: {
            printf("Private Message from %d to %d\n", msg.from_id, msg.to_id);

            if (db_save_private_message(msg.from_id, msg.to_id, msg.payload) < 0) {
                printf("Failed to save private message\n");
            }

            Client *dest = client_get_by_id(msg.to_id);
            if (!dest) {
                printf("User %d not found or not online\n", msg.to_id);
                break;
            }

            send(dest->socket_fd, &msg, sizeof(msg), 0);
            break;
        }

        case MSG_ROOM_CREATE: {
            int room_id = db_create_room(msg.payload, msg.from_id);
            if (room_id < 0) {
                printf("Failed to create room in database\n");
                break;
            }

            if (room_create_with_id(room_id, msg.payload, msg.from_id) < 0) {
                printf("Failed to create room in memory\n");
                break;
            }

            db_add_room_member(room_id, msg.from_id);
            c->room_id = room_id;

            printf("Room '%s' created with ID %d by user %d\n",
                   msg.payload, room_id, msg.from_id);

            Message response;
            memset(&response, 0, sizeof(response));

            response.type = MSG_SERVER_RESPONSE;
            response.from_id = 0;
            response.to_id = msg.from_id;
            response.room_id = room_id;
            strcpy(response.payload, "Room created successfully");

            send(c->socket_fd, &response, sizeof(response), 0);
            break;
        }

        case MSG_ROOM_JOIN: {
            Client *target = client_get_by_id(msg.to_id);
            if (!target) {
                printf("User %d not found or not online\n", msg.to_id);
                break;
            }

            if (room_add_member(msg.room_id, msg.to_id) < 0) {
                printf("Failed to add user %d to room %d\n", msg.to_id, msg.room_id);
                break;
            }

            if (db_add_room_member(msg.room_id, msg.to_id) < 0) {
                printf("Failed to persist room membership\n");
                break;
            }

            target->room_id = msg.room_id;

            printf("User %d added to room %d\n", msg.to_id, msg.room_id);

            Message response;
            memset(&response, 0, sizeof(response));

            response.type = MSG_SERVER_RESPONSE;
            response.from_id = 0;
            response.to_id = msg.to_id;
            response.room_id = msg.room_id;
            strcpy(response.payload, "You joined the room");

            send(target->socket_fd, &response, sizeof(response), 0);
            break;
        }

        case MSG_ROOM_MESSAGE: {
            printf("Room Message in room %d from user %d\n",
                   msg.room_id, msg.from_id);

            if (!room_is_member(msg.room_id, msg.from_id)) {
                printf("User %d is not a member of room %d\n",
                       msg.from_id, msg.room_id);
                break;
            }

            if (db_save_room_message(msg.from_id, msg.room_id, msg.payload) < 0) {
                printf("Failed to save room message\n");
            }

            send_to_room_members(&msg);
            break;
        }

        case MSG_HISTORY_PRIVATE_REQUEST: {
            printf("Private history request: user %d with user %d\n",
                   msg.from_id, msg.to_id);

            send_private_history(c, msg.from_id, msg.to_id);
            break;
        }

        case MSG_HISTORY_ROOM_REQUEST: {
            printf("Room history request: room %d by user %d\n",
                   msg.room_id, msg.from_id);

            if (!room_is_member(msg.room_id, msg.from_id)) {
                printf("User %d is not a member of room %d\n",
                       msg.from_id, msg.room_id);
                break;
            }

            send_room_history(c, msg.room_id);
            break;
        }

        case MSG_LIST_USERS_REQUEST:
            printf("User list request by user %d\n", msg.from_id);
            send_online_users(c);
            break;

        case MSG_LIST_ROOMS_REQUEST:
            printf("Room list request by user %d\n", msg.from_id);
            send_room_list(c);
            break;

        case MSG_LIST_MEMBERS_REQUEST:
            printf("Room members request for room %d by user %d\n",
                   msg.room_id, msg.from_id);
            send_room_members(c, msg.room_id);
            break;

        case MSG_ROOM_LEAVE: {
            printf("User %d wants to leave room %d\n", msg.from_id, msg.room_id);

            if (!room_is_member(msg.room_id, msg.from_id)) {
                printf("User %d is not a member of room %d\n", msg.from_id, msg.room_id);
                break;
            }

            if (room_remove_member(msg.room_id, msg.from_id) < 0) {
                printf("Failed to remove user %d from room %d in memory\n",
                       msg.from_id, msg.room_id);
                break;
            }

            if (db_remove_room_member(msg.room_id, msg.from_id) < 0) {
                printf("Failed to remove user %d from room %d in database\n",
                       msg.from_id, msg.room_id);
                break;
            }

            if (c->room_id == msg.room_id) {
                c->room_id = -1;
            }

            Message response;
            memset(&response, 0, sizeof(response));
            response.type = MSG_SERVER_RESPONSE;
            response.to_id = msg.from_id;
            response.room_id = msg.room_id;
            strcpy(response.payload, "You left the room");
            send(c->socket_fd, &response, sizeof(response), 0);

            int deleted = db_delete_room_if_empty(msg.room_id);
            if (deleted < 0) {
                printf("Failed checking whether room %d should be deleted\n", msg.room_id);
                break;
            }

            if (deleted == 1) {
                room_delete(msg.room_id);
                printf("Room %d deleted because it became empty\n", msg.room_id);
            }

            break;
        }

        case MSG_LOGOUT:
            printf("Logout request from %d\n", msg.from_id);
            break;

        default:
            printf("Unknown message type\n");
            break;
    }
}

int main(void) {
    fd_set read_fds;
    int max_fd;

    printf("Client Initialization...\n");
    client_init();
    printf("Client Initialized\n");

    printf("Room Initialization...\n");
    room_init();
    printf("Room Initialized\n");

    printf("Database Initialization...\n");
    if (db_init("chat.db") < 0) {
        printf("Database initialization failed\n");
        return 1;
    }
    printf("Database Initialized\n");

    if (db_load_rooms_into_memory() < 0) {
        printf("Warning: failed to load rooms from database\n");
    }

    printf("Server Initialization...\n");
    server_init();
    printf("Server Initialized\n");

    while (1) {
        FD_ZERO(&read_fds);

        FD_SET(server_fd, &read_fds);
        max_fd = server_fd;

        Client *all = clients_get_all();

        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (all[i].active) {
                FD_SET(all[i].socket_fd, &read_fds);

                if (all[i].socket_fd > max_fd) {
                    max_fd = all[i].socket_fd;
                }
            }
        }

        if (select(max_fd + 1, &read_fds, NULL, NULL, NULL) < 0) {
            perror("select error");
            continue;
        }

        if (FD_ISSET(server_fd, &read_fds)) {
            handle_new_connection();
        }

        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (all[i].active && FD_ISSET(all[i].socket_fd, &read_fds)) {
                handle_client_message(&all[i]);
            }
        }
    }

    db_close();
    return 0;
}
