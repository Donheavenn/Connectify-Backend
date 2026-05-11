#ifndef ROOM_H
#define ROOM_H

#include "config.h"

#define MAX_ROOMS 50
#define ROOM_NAME_LEN 32

typedef struct {
    int room_id;
    char name[ROOM_NAME_LEN];
    int members[MAX_CLIENTS];
    int member_count;
    int active;
} Room;

void room_init(void);

int room_create_with_id(int room_id, const char *name, int creator_id);

Room* room_get_by_id(int room_id);

int room_add_member(int room_id, int user_id);
int room_remove_member(int room_id, int user_id);
int room_is_member(int room_id, int user_id);
int room_is_empty(int room_id);
int room_delete(int room_id);

Room* room_get_all(void);

#endif
