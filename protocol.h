#ifndef PROTOCOL_H
#define PROTOCOL_H

#define USERNAME_LEN 32
#define PHONE_LEN 20
#define MESSAGE_LEN 256
#define ROOM_NAME_LEN 32

typedef enum {
    MSG_REGISTER = 1,
    MSG_LOGIN,
    MSG_PRIVATE,
    MSG_ROOM_CREATE,
    MSG_ROOM_JOIN,
    MSG_ROOM_MESSAGE,
    MSG_LOGOUT,
    MSG_SERVER_RESPONSE,
    MSG_HISTORY_PRIVATE_REQUEST,
    MSG_HISTORY_ROOM_REQUEST,
    MSG_HISTORY_PRIVATE_RESPONSE,
    MSG_HISTORY_ROOM_RESPONSE,
    MSG_LIST_USERS_REQUEST,
    MSG_LIST_USERS_RESPONSE,
    MSG_LIST_ROOMS_REQUEST,
    MSG_LIST_ROOMS_RESPONSE,
    MSG_LIST_MEMBERS_REQUEST,
    MSG_LIST_MEMBERS_RESPONSE,
    MSG_ROOM_LEAVE
} MessageType;

typedef enum {
    RES_OK = 0,
    RES_USER_NOT_FOUND,
    RES_ROOM_NOT_FOUND,
    RES_AUTH_FAILED
} ResponseCode;

typedef struct {
    MessageType type;

    int from_id;
    int to_id;
    int room_id;

    char username[USERNAME_LEN];
    char phone[PHONE_LEN];
    char payload[MESSAGE_LEN];   /* used for message text OR password */
} Message;

#endif
