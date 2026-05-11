#ifndef DB_H
#define DB_H

#include "protocol.h"

int db_init(const char *filename);
void db_close(void);

int db_register_user(const char *username, const char *phone, const char *password);
int db_authenticate_user(const char *username, const char *password);

int db_create_room(const char *name, int creator_id);
int db_add_room_member(int room_id, int user_id);
int db_remove_room_member(int room_id, int user_id);
int db_delete_room_if_empty(int room_id);

int db_load_rooms_into_memory(void);

int db_save_private_message(int sender_id, int receiver_id, const char *content);
int db_save_room_message(int sender_id, int room_id, const char *content);

int db_get_private_history(int user1_id, int user2_id, Message *messages, int max_messages);
int db_get_room_history(int room_id, Message *messages, int max_messages);

#endif
