#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/select.h>

#include "protocol.h"
#include "config.h"

static void print_help(void) {
    printf("\nAvailable commands:\n");
    printf("/pm <user_id> <message>\n");
    printf("/create <room_name>\n");
    printf("/join <room_id> <user_id>\n");
    printf("/room <room_id> <message>\n");
    printf("/leave <room_id>\n");
    printf("/historypm <user_id>\n");
    printf("/historyroom <room_id>\n");
    printf("/listusers\n");
    printf("/listrooms\n");
    printf("/listmembers <room_id>\n");
    printf("/help\n");
    printf("/quit\n\n");
}

int main(void) {
    int sock;
    struct sockaddr_in server_addr;

    Message msg;
    Message incoming;

    char username[USERNAME_LEN];
    char phone[PHONE_LEN];
    char password[MESSAGE_LEN];
    char choice[16];
    char input[512];

    int my_id = -1;

    sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) {
        perror("Socket error");
        return 1;
    }

    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(PORT);
    server_addr.sin_addr.s_addr = inet_addr("127.0.0.1");

    if (connect(sock, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("Connection failed");
        close(sock);
        return 1;
    }

    printf("Connected to server.\n");

    printf("Type 'register' or 'login': ");
    fflush(stdout);
    if (fgets(choice, sizeof(choice), stdin) == NULL) {
        close(sock);
        return 1;
    }
    choice[strcspn(choice, "\n")] = '\0';

    printf("Enter username: ");
    fflush(stdout);
    if (fgets(username, sizeof(username), stdin) == NULL) {
        close(sock);
        return 1;
    }
    username[strcspn(username, "\n")] = '\0';

    memset(phone, 0, sizeof(phone));

    if (strcmp(choice, "register") == 0) {
        printf("Enter phone number: ");
        fflush(stdout);
        if (fgets(phone, sizeof(phone), stdin) == NULL) {
            close(sock);
            return 1;
        }
        phone[strcspn(phone, "\n")] = '\0';
    }

    printf("Enter password: ");
    fflush(stdout);
    if (fgets(password, sizeof(password), stdin) == NULL) {
        close(sock);
        return 1;
    }
    password[strcspn(password, "\n")] = '\0';

    memset(&msg, 0, sizeof(msg));

    if (strcmp(choice, "register") == 0) {
        msg.type = MSG_REGISTER;
        strncpy(msg.phone, phone, PHONE_LEN - 1);
        msg.phone[PHONE_LEN - 1] = '\0';
    } else {
        msg.type = MSG_LOGIN;
    }

    strncpy(msg.username, username, USERNAME_LEN - 1);
    msg.username[USERNAME_LEN - 1] = '\0';

    strncpy(msg.payload, password, MESSAGE_LEN - 1);
    msg.payload[MESSAGE_LEN - 1] = '\0';

    if (send(sock, &msg, sizeof(msg), 0) < 0) {
        perror("Send failed");
        close(sock);
        return 1;
    }

    if (recv(sock, &incoming, sizeof(incoming), 0) <= 0) {
        printf("Server disconnected during authentication.\n");
        close(sock);
        return 1;
    }

    if (incoming.type == MSG_SERVER_RESPONSE && incoming.to_id > 0) {
        my_id = incoming.to_id;
        printf("Server: %s\n", incoming.payload);
        printf("Your user ID is: %d\n", my_id);
    } else {
        printf("Server: %s\n", incoming.payload);
        close(sock);
        return 1;
    }

    print_help();

    while (1) {
        fd_set read_fds;
        FD_ZERO(&read_fds);
        FD_SET(0, &read_fds);
        FD_SET(sock, &read_fds);

        int max_fd = sock;

        if (select(max_fd + 1, &read_fds, NULL, NULL, NULL) < 0) {
            perror("select");
            break;
        }

        if (FD_ISSET(sock, &read_fds)) {
            int bytes = recv(sock, &incoming, sizeof(incoming), 0);
            if (bytes <= 0) {
                printf("\nDisconnected from server.\n");
                break;
            }

            switch (incoming.type) {
                case MSG_PRIVATE:
                    printf("\n[Private] From %d: %s\n", incoming.from_id, incoming.payload);
                    break;

                case MSG_ROOM_MESSAGE:
                    printf("\n[Room %d] From %d: %s\n",
                           incoming.room_id,
                           incoming.from_id,
                           incoming.payload);
                    break;

                case MSG_HISTORY_PRIVATE_RESPONSE:
                    printf("\n[Private History] %d -> %d: %s\n",
                           incoming.from_id,
                           incoming.to_id,
                           incoming.payload);
                    break;

                case MSG_HISTORY_ROOM_RESPONSE:
                    printf("\n[Room History %d] From %d: %s\n",
                           incoming.room_id,
                           incoming.from_id,
                           incoming.payload);
                    break;

                case MSG_LIST_USERS_RESPONSE:
                    printf("\n[User] ID=%d Username=%s\n",
                           incoming.to_id,
                           incoming.username);
                    break;

                case MSG_LIST_ROOMS_RESPONSE:
                    printf("\n[Room] ID=%d Name=%s\n",
                           incoming.room_id,
                           incoming.payload);
                    break;

                case MSG_LIST_MEMBERS_RESPONSE:
                    printf("\n[Room Member] Room=%d UserID=%d\n",
                           incoming.room_id,
                           incoming.to_id);
                    break;

                case MSG_SERVER_RESPONSE:
                    printf("\n[Server] %s", incoming.payload);
                    if (incoming.room_id != -1) {
                        printf(" (room_id=%d)", incoming.room_id);
                    }
                    printf("\n");
                    break;

                default:
                    printf("\n[Info] Received message type %d\n", incoming.type);
                    break;
            }

            printf("> ");
            fflush(stdout);
        }

        if (FD_ISSET(0, &read_fds)) {
            printf("> ");
            fflush(stdout);

            if (fgets(input, sizeof(input), stdin) == NULL) {
                break;
            }

            input[strcspn(input, "\n")] = '\0';

            if (strlen(input) == 0) {
                continue;
            }

            if (strcmp(input, "/help") == 0) {
                print_help();
                continue;
            }

            if (strcmp(input, "/quit") == 0) {
                memset(&msg, 0, sizeof(msg));
                msg.type = MSG_LOGOUT;
                msg.from_id = my_id;
                send(sock, &msg, sizeof(msg), 0);
                break;
            }

            if (strcmp(input, "/listusers") == 0) {
                memset(&msg, 0, sizeof(msg));
                msg.type = MSG_LIST_USERS_REQUEST;
                msg.from_id = my_id;

                if (send(sock, &msg, sizeof(msg), 0) < 0) {
                    perror("Send failed");
                }
                continue;
            }

            if (strcmp(input, "/listrooms") == 0) {
                memset(&msg, 0, sizeof(msg));
                msg.type = MSG_LIST_ROOMS_REQUEST;
                msg.from_id = my_id;

                if (send(sock, &msg, sizeof(msg), 0) < 0) {
                    perror("Send failed");
                }
                continue;
            }

            if (strncmp(input, "/listmembers ", 13) == 0) {
                int room_id;

                if (sscanf(input + 13, "%d", &room_id) != 1) {
                    printf("Usage: /listmembers <room_id>\n");
                    continue;
                }

                memset(&msg, 0, sizeof(msg));
                msg.type = MSG_LIST_MEMBERS_REQUEST;
                msg.from_id = my_id;
                msg.room_id = room_id;

                if (send(sock, &msg, sizeof(msg), 0) < 0) {
                    perror("Send failed");
                }
                continue;
            }

            if (strncmp(input, "/pm ", 4) == 0) {
                int target_id;
                char text[MESSAGE_LEN];

                if (sscanf(input + 4, "%d %[^\n]", &target_id, text) < 2) {
                    printf("Usage: /pm <user_id> <message>\n");
                    continue;
                }

                memset(&msg, 0, sizeof(msg));
                msg.type = MSG_PRIVATE;
                msg.from_id = my_id;
                msg.to_id = target_id;
                strncpy(msg.payload, text, MESSAGE_LEN - 1);
                msg.payload[MESSAGE_LEN - 1] = '\0';

                if (send(sock, &msg, sizeof(msg), 0) < 0) {
                    perror("Send failed");
                }

                continue;
            }

            if (strncmp(input, "/create ", 8) == 0) {
                char room_name[ROOM_NAME_LEN];

                if (sscanf(input + 8, "%31s", room_name) != 1) {
                    printf("Usage: /create <room_name>\n");
                    continue;
                }

                memset(&msg, 0, sizeof(msg));
                msg.type = MSG_ROOM_CREATE;
                msg.from_id = my_id;
                strncpy(msg.payload, room_name, MESSAGE_LEN - 1);
                msg.payload[MESSAGE_LEN - 1] = '\0';

                if (send(sock, &msg, sizeof(msg), 0) < 0) {
                    perror("Send failed");
                }

                continue;
            }

            if (strncmp(input, "/join ", 6) == 0) {
                int room_id;
                int user_id;

                if (sscanf(input + 6, "%d %d", &room_id, &user_id) != 2) {
                    printf("Usage: /join <room_id> <user_id>\n");
                    continue;
                }

                memset(&msg, 0, sizeof(msg));
                msg.type = MSG_ROOM_JOIN;
                msg.from_id = my_id;
                msg.room_id = room_id;
                msg.to_id = user_id;

                if (send(sock, &msg, sizeof(msg), 0) < 0) {
                    perror("Send failed");
                }

                continue;
            }

            if (strncmp(input, "/room ", 6) == 0) {
                int room_id;
                char text[MESSAGE_LEN];

                if (sscanf(input + 6, "%d %[^\n]", &room_id, text) < 2) {
                    printf("Usage: /room <room_id> <message>\n");
                    continue;
                }

                memset(&msg, 0, sizeof(msg));
                msg.type = MSG_ROOM_MESSAGE;
                msg.from_id = my_id;
                msg.room_id = room_id;
                strncpy(msg.payload, text, MESSAGE_LEN - 1);
                msg.payload[MESSAGE_LEN - 1] = '\0';

                if (send(sock, &msg, sizeof(msg), 0) < 0) {
                    perror("Send failed");
                }

                continue;
            }

            if (strncmp(input, "/leave ", 7) == 0) {
                int room_id;

                if (sscanf(input + 7, "%d", &room_id) != 1) {
                    printf("Usage: /leave <room_id>\n");
                    continue;
                }

                memset(&msg, 0, sizeof(msg));
                msg.type = MSG_ROOM_LEAVE;
                msg.from_id = my_id;
                msg.room_id = room_id;

                if (send(sock, &msg, sizeof(msg), 0) < 0) {
                    perror("Send failed");
                }

                continue;
            }

            if (strncmp(input, "/historypm ", 11) == 0) {
                int target_id;

                if (sscanf(input + 11, "%d", &target_id) != 1) {
                    printf("Usage: /historypm <user_id>\n");
                    continue;
                }

                memset(&msg, 0, sizeof(msg));
                msg.type = MSG_HISTORY_PRIVATE_REQUEST;
                msg.from_id = my_id;
                msg.to_id = target_id;

                if (send(sock, &msg, sizeof(msg), 0) < 0) {
                    perror("Send failed");
                }

                continue;
            }

            if (strncmp(input, "/historyroom ", 13) == 0) {
                int room_id;

                if (sscanf(input + 13, "%d", &room_id) != 1) {
                    printf("Usage: /historyroom <room_id>\n");
                    continue;
                }

                memset(&msg, 0, sizeof(msg));
                msg.type = MSG_HISTORY_ROOM_REQUEST;
                msg.from_id = my_id;
                msg.room_id = room_id;

                if (send(sock, &msg, sizeof(msg), 0) < 0) {
                    perror("Send failed");
                }

                continue;
            }

            printf("Unknown command. Type /help\n");
        }
    }

    close(sock);
    return 0;
}
