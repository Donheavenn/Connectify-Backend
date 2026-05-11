#include "room.h"
#include <string.h>

static Room rooms[MAX_ROOMS];

void room_init(void) {
    for (int i = 0; i < MAX_ROOMS; i++) {
        rooms[i].active = 0;
        rooms[i].room_id = -1;
        rooms[i].member_count = 0;
        rooms[i].name[0] = '\0';

        for (int j = 0; j < MAX_CLIENTS; j++) {
            rooms[i].members[j] = -1;
        }
    }
}

int room_create_with_id(int room_id, const char *name, int creator_id) {
    for (int i = 0; i < MAX_ROOMS; i++) {
        if (!rooms[i].active) {
            rooms[i].active = 1;
            rooms[i].room_id = room_id;
            rooms[i].member_count = 0;

            strncpy(rooms[i].name, name, ROOM_NAME_LEN - 1);
            rooms[i].name[ROOM_NAME_LEN - 1] = '\0';

            for (int j = 0; j < MAX_CLIENTS; j++) {
                rooms[i].members[j] = -1;
            }

            room_add_member(room_id, creator_id);
            return room_id;
        }
    }

    return -1;
}

Room* room_get_by_id(int room_id) {
    for (int i = 0; i < MAX_ROOMS; i++) {
        if (rooms[i].active && rooms[i].room_id == room_id) {
            return &rooms[i];
        }
    }
    return NULL;
}

int room_is_member(int room_id, int user_id) {
    Room *r = room_get_by_id(room_id);
    if (!r) {
        return 0;
    }

    for (int i = 0; i < r->member_count; i++) {
        if (r->members[i] == user_id) {
            return 1;
        }
    }

    return 0;
}

int room_add_member(int room_id, int user_id) {
    Room *r = room_get_by_id(room_id);
    if (!r) {
        return -1;
    }

    if (room_is_member(room_id, user_id)) {
        return 0;
    }

    if (r->member_count >= MAX_CLIENTS) {
        return -1;
    }

    r->members[r->member_count] = user_id;
    r->member_count++;

    return 0;
}

int room_remove_member(int room_id, int user_id) {
    Room *r = room_get_by_id(room_id);
    if (!r) {
        return -1;
    }

    int found_index = -1;

    for (int i = 0; i < r->member_count; i++) {
        if (r->members[i] == user_id) {
            found_index = i;
            break;
        }
    }

    if (found_index == -1) {
        return -1;
    }

    for (int i = found_index; i < r->member_count - 1; i++) {
        r->members[i] = r->members[i + 1];
    }

    r->members[r->member_count - 1] = -1;
    r->member_count--;

    return 0;
}

int room_is_empty(int room_id) {
    Room *r = room_get_by_id(room_id);
    if (!r) {
        return 1;
    }

    return (r->member_count == 0);
}

int room_delete(int room_id) {
    Room *r = room_get_by_id(room_id);
    if (!r) {
        return -1;
    }

    r->active = 0;
    r->room_id = -1;
    r->member_count = 0;
    r->name[0] = '\0';

    for (int i = 0; i < MAX_CLIENTS; i++) {
        r->members[i] = -1;
    }

    return 0;
}

Room* room_get_all(void) {
    return rooms;
}
