#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sqlite3.h>
#include <openssl/evp.h>
#include <openssl/rand.h>

#include "db.h"
#include "room.h"

#define SALT_BYTES 16
#define HASH_BYTES 32
#define PBKDF2_ITERATIONS 100000

static sqlite3 *db = NULL;

static int db_exec_simple(const char *sql) {
    char *err = NULL;

    if (sqlite3_exec(db, sql, NULL, NULL, &err) != SQLITE_OK) {
        fprintf(stderr, "SQLite error: %s\n", err);
        sqlite3_free(err);
        return -1;
    }

    return 0;
}

static void bytes_to_hex(const unsigned char *bytes, int len, char *hex_out) {
    for (int i = 0; i < len; i++) {
        sprintf(hex_out + (i * 2), "%02x", bytes[i]);
    }
    hex_out[len * 2] = '\0';
}

static int hex_to_bytes(const char *hex, unsigned char *bytes_out, int max_bytes) {
    int hex_len = (int)strlen(hex);
    if (hex_len % 2 != 0) {
        return -1;
    }

    int byte_len = hex_len / 2;
    if (byte_len > max_bytes) {
        return -1;
    }

    for (int i = 0; i < byte_len; i++) {
        unsigned int value;
        if (sscanf(hex + (i * 2), "%2x", &value) != 1) {
            return -1;
        }
        bytes_out[i] = (unsigned char)value;
    }

    return byte_len;
}

static int generate_salt_hex(char *salt_hex_out, int salt_hex_out_size) {
    unsigned char salt[SALT_BYTES];

    if (salt_hex_out_size < (SALT_BYTES * 2 + 1)) {
        return -1;
    }

    if (RAND_bytes(salt, sizeof(salt)) != 1) {
        return -1;
    }

    bytes_to_hex(salt, SALT_BYTES, salt_hex_out);
    return 0;
}

static int hash_password_with_salt(const char *password,
                                   const char *salt_hex,
                                   char *hash_hex_out,
                                   int hash_hex_out_size) {
    unsigned char salt[SALT_BYTES];
    unsigned char hash[HASH_BYTES];

    if (hash_hex_out_size < (HASH_BYTES * 2 + 1)) {
        return -1;
    }

    int salt_len = hex_to_bytes(salt_hex, salt, sizeof(salt));
    if (salt_len <= 0) {
        return -1;
    }

    if (PKCS5_PBKDF2_HMAC(password,
                          (int)strlen(password),
                          salt,
                          salt_len,
                          PBKDF2_ITERATIONS,
                          EVP_sha256(),
                          HASH_BYTES,
                          hash) != 1) {
        return -1;
    }

    bytes_to_hex(hash, HASH_BYTES, hash_hex_out);
    return 0;
}

int db_init(const char *filename) {
    if (sqlite3_open(filename, &db) != SQLITE_OK) {
        fprintf(stderr, "Cannot open database: %s\n", sqlite3_errmsg(db));
        return -1;
    }

    const char *users_sql =
        "CREATE TABLE IF NOT EXISTS users ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "username TEXT NOT NULL UNIQUE,"
        "phone TEXT NOT NULL UNIQUE,"
        "password_hash TEXT NOT NULL,"
        "salt TEXT NOT NULL"
        ");";

    const char *rooms_sql =
        "CREATE TABLE IF NOT EXISTS rooms ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "name TEXT NOT NULL,"
        "creator_id INTEGER NOT NULL"
        ");";

    const char *room_members_sql =
        "CREATE TABLE IF NOT EXISTS room_members ("
        "room_id INTEGER NOT NULL,"
        "user_id INTEGER NOT NULL,"
        "PRIMARY KEY (room_id, user_id)"
        ");";

    const char *messages_sql =
        "CREATE TABLE IF NOT EXISTS messages ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "sender_id INTEGER NOT NULL,"
        "receiver_id INTEGER,"
        "room_id INTEGER,"
        "content TEXT NOT NULL,"
        "type INTEGER NOT NULL,"
        "created_at DATETIME DEFAULT CURRENT_TIMESTAMP"
        ");";

    if (db_exec_simple(users_sql) < 0) return -1;
    if (db_exec_simple(rooms_sql) < 0) return -1;
    if (db_exec_simple(room_members_sql) < 0) return -1;
    if (db_exec_simple(messages_sql) < 0) return -1;

    return 0;
}

void db_close(void) {
    if (db) {
        sqlite3_close(db);
        db = NULL;
    }
}

int db_register_user(const char *username, const char *phone, const char *password) {
    sqlite3_stmt *stmt = NULL;
    char salt_hex[SALT_BYTES * 2 + 1];
    char hash_hex[HASH_BYTES * 2 + 1];

    if (generate_salt_hex(salt_hex, sizeof(salt_hex)) < 0) {
        fprintf(stderr, "Failed to generate salt\n");
        return -1;
    }

    if (hash_password_with_salt(password, salt_hex, hash_hex, sizeof(hash_hex)) < 0) {
        fprintf(stderr, "Failed to hash password\n");
        return -1;
    }

    const char *insert_sql =
        "INSERT INTO users (username, phone, password_hash, salt) VALUES (?, ?, ?, ?);";

    if (sqlite3_prepare_v2(db, insert_sql, -1, &stmt, NULL) != SQLITE_OK) {
        fprintf(stderr, "Prepare failed (register user): %s\n", sqlite3_errmsg(db));
        return -1;
    }

    sqlite3_bind_text(stmt, 1, username, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, phone, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, hash_hex, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, salt_hex, -1, SQLITE_TRANSIENT);

    if (sqlite3_step(stmt) != SQLITE_DONE) {
        fprintf(stderr, "Insert failed (register user): %s\n", sqlite3_errmsg(db));
        sqlite3_finalize(stmt);
        return -1;
    }

    sqlite3_finalize(stmt);
    return (int)sqlite3_last_insert_rowid(db);
}

int db_authenticate_user(const char *username, const char *password) {
    sqlite3_stmt *stmt = NULL;
    int user_id = -1;
    char stored_hash[HASH_BYTES * 2 + 1];
    char stored_salt[SALT_BYTES * 2 + 1];
    char computed_hash[HASH_BYTES * 2 + 1];

    const char *select_sql =
        "SELECT id, password_hash, salt FROM users WHERE username = ?;";

    if (sqlite3_prepare_v2(db, select_sql, -1, &stmt, NULL) != SQLITE_OK) {
        fprintf(stderr, "Prepare failed (authenticate user): %s\n", sqlite3_errmsg(db));
        return -1;
    }

    sqlite3_bind_text(stmt, 1, username, -1, SQLITE_TRANSIENT);

    if (sqlite3_step(stmt) != SQLITE_ROW) {
        sqlite3_finalize(stmt);
        return -1;
    }

    user_id = sqlite3_column_int(stmt, 0);

    const unsigned char *hash_text = sqlite3_column_text(stmt, 1);
    const unsigned char *salt_text = sqlite3_column_text(stmt, 2);

    if (!hash_text || !salt_text) {
        sqlite3_finalize(stmt);
        return -1;
    }

    strncpy(stored_hash, (const char *)hash_text, sizeof(stored_hash) - 1);
    stored_hash[sizeof(stored_hash) - 1] = '\0';

    strncpy(stored_salt, (const char *)salt_text, sizeof(stored_salt) - 1);
    stored_salt[sizeof(stored_salt) - 1] = '\0';

    sqlite3_finalize(stmt);

    if (hash_password_with_salt(password, stored_salt, computed_hash, sizeof(computed_hash)) < 0) {
        return -1;
    }

    if (strcmp(stored_hash, computed_hash) != 0) {
        return -1;
    }

    return user_id;
}

int db_create_room(const char *name, int creator_id) {
    sqlite3_stmt *stmt = NULL;

    const char *insert_sql = "INSERT INTO rooms (name, creator_id) VALUES (?, ?);";
    if (sqlite3_prepare_v2(db, insert_sql, -1, &stmt, NULL) != SQLITE_OK) {
        fprintf(stderr, "Prepare failed (insert room): %s\n", sqlite3_errmsg(db));
        return -1;
    }

    sqlite3_bind_text(stmt, 1, name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 2, creator_id);

    if (sqlite3_step(stmt) != SQLITE_DONE) {
        fprintf(stderr, "Insert failed (room): %s\n", sqlite3_errmsg(db));
        sqlite3_finalize(stmt);
        return -1;
    }

    sqlite3_finalize(stmt);

    return (int)sqlite3_last_insert_rowid(db);
}

int db_add_room_member(int room_id, int user_id) {
    sqlite3_stmt *stmt = NULL;

    const char *insert_sql =
        "INSERT OR IGNORE INTO room_members (room_id, user_id) VALUES (?, ?);";

    if (sqlite3_prepare_v2(db, insert_sql, -1, &stmt, NULL) != SQLITE_OK) {
        fprintf(stderr, "Prepare failed (insert room member): %s\n", sqlite3_errmsg(db));
        return -1;
    }

    sqlite3_bind_int(stmt, 1, room_id);
    sqlite3_bind_int(stmt, 2, user_id);

    if (sqlite3_step(stmt) != SQLITE_DONE) {
        fprintf(stderr, "Insert failed (room member): %s\n", sqlite3_errmsg(db));
        sqlite3_finalize(stmt);
        return -1;
    }

    sqlite3_finalize(stmt);
    return 0;
}

int db_remove_room_member(int room_id, int user_id) {
    sqlite3_stmt *stmt = NULL;

    const char *delete_sql =
        "DELETE FROM room_members WHERE room_id = ? AND user_id = ?;";

    if (sqlite3_prepare_v2(db, delete_sql, -1, &stmt, NULL) != SQLITE_OK) {
        fprintf(stderr, "Prepare failed (delete room member): %s\n", sqlite3_errmsg(db));
        return -1;
    }

    sqlite3_bind_int(stmt, 1, room_id);
    sqlite3_bind_int(stmt, 2, user_id);

    if (sqlite3_step(stmt) != SQLITE_DONE) {
        fprintf(stderr, "Delete failed (room member): %s\n", sqlite3_errmsg(db));
        sqlite3_finalize(stmt);
        return -1;
    }

    sqlite3_finalize(stmt);
    return 0;
}

int db_delete_room_if_empty(int room_id) {
    sqlite3_stmt *stmt = NULL;
    int count = -1;

    const char *count_sql =
        "SELECT COUNT(*) FROM room_members WHERE room_id = ?;";

    if (sqlite3_prepare_v2(db, count_sql, -1, &stmt, NULL) != SQLITE_OK) {
        fprintf(stderr, "Prepare failed (count room members): %s\n", sqlite3_errmsg(db));
        return -1;
    }

    sqlite3_bind_int(stmt, 1, room_id);

    if (sqlite3_step(stmt) == SQLITE_ROW) {
        count = sqlite3_column_int(stmt, 0);
    }

    sqlite3_finalize(stmt);

    if (count < 0) {
        return -1;
    }

    if (count > 0) {
        return 0;
    }

    const char *delete_room_sql = "DELETE FROM rooms WHERE id = ?;";
    if (sqlite3_prepare_v2(db, delete_room_sql, -1, &stmt, NULL) != SQLITE_OK) {
        fprintf(stderr, "Prepare failed (delete room): %s\n", sqlite3_errmsg(db));
        return -1;
    }

    sqlite3_bind_int(stmt, 1, room_id);

    if (sqlite3_step(stmt) != SQLITE_DONE) {
        fprintf(stderr, "Delete failed (room): %s\n", sqlite3_errmsg(db));
        sqlite3_finalize(stmt);
        return -1;
    }

    sqlite3_finalize(stmt);
    return 1;
}

int db_load_rooms_into_memory(void) {
    sqlite3_stmt *stmt = NULL;

    const char *rooms_sql = "SELECT id, name, creator_id FROM rooms;";
    if (sqlite3_prepare_v2(db, rooms_sql, -1, &stmt, NULL) != SQLITE_OK) {
        fprintf(stderr, "Prepare failed (load rooms): %s\n", sqlite3_errmsg(db));
        return -1;
    }

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        int room_id = sqlite3_column_int(stmt, 0);
        const unsigned char *name = sqlite3_column_text(stmt, 1);
        int creator_id = sqlite3_column_int(stmt, 2);

        room_create_with_id(room_id, (const char *)name, creator_id);
    }

    sqlite3_finalize(stmt);

    const char *members_sql = "SELECT room_id, user_id FROM room_members;";
    if (sqlite3_prepare_v2(db, members_sql, -1, &stmt, NULL) != SQLITE_OK) {
        fprintf(stderr, "Prepare failed (load room members): %s\n", sqlite3_errmsg(db));
        return -1;
    }

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        int room_id = sqlite3_column_int(stmt, 0);
        int user_id = sqlite3_column_int(stmt, 1);

        room_add_member(room_id, user_id);
    }

    sqlite3_finalize(stmt);

    return 0;
}

int db_save_private_message(int sender_id, int receiver_id, const char *content) {
    sqlite3_stmt *stmt = NULL;

    const char *insert_sql =
        "INSERT INTO messages (sender_id, receiver_id, room_id, content, type) "
        "VALUES (?, ?, NULL, ?, ?);";

    if (sqlite3_prepare_v2(db, insert_sql, -1, &stmt, NULL) != SQLITE_OK) {
        fprintf(stderr, "Prepare failed (save private message): %s\n", sqlite3_errmsg(db));
        return -1;
    }

    sqlite3_bind_int(stmt, 1, sender_id);
    sqlite3_bind_int(stmt, 2, receiver_id);
    sqlite3_bind_text(stmt, 3, content, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 4, MSG_PRIVATE);

    if (sqlite3_step(stmt) != SQLITE_DONE) {
        fprintf(stderr, "Insert failed (private message): %s\n", sqlite3_errmsg(db));
        sqlite3_finalize(stmt);
        return -1;
    }

    sqlite3_finalize(stmt);
    return 0;
}

int db_save_room_message(int sender_id, int room_id, const char *content) {
    sqlite3_stmt *stmt = NULL;

    const char *insert_sql =
        "INSERT INTO messages (sender_id, receiver_id, room_id, content, type) "
        "VALUES (?, NULL, ?, ?, ?);";

    if (sqlite3_prepare_v2(db, insert_sql, -1, &stmt, NULL) != SQLITE_OK) {
        fprintf(stderr, "Prepare failed (save room message): %s\n", sqlite3_errmsg(db));
        return -1;
    }

    sqlite3_bind_int(stmt, 1, sender_id);
    sqlite3_bind_int(stmt, 2, room_id);
    sqlite3_bind_text(stmt, 3, content, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 4, MSG_ROOM_MESSAGE);

    if (sqlite3_step(stmt) != SQLITE_DONE) {
        fprintf(stderr, "Insert failed (room message): %s\n", sqlite3_errmsg(db));
        sqlite3_finalize(stmt);
        return -1;
    }

    sqlite3_finalize(stmt);
    return 0;
}

int db_get_private_history(int user1_id, int user2_id, Message *messages, int max_messages) {
    sqlite3_stmt *stmt = NULL;
    int count = 0;

    const char *select_sql =
        "SELECT sender_id, receiver_id, content "
        "FROM messages "
        "WHERE type = ? AND "
        "((sender_id = ? AND receiver_id = ?) OR (sender_id = ? AND receiver_id = ?)) "
        "ORDER BY id ASC LIMIT ?;";

    if (sqlite3_prepare_v2(db, select_sql, -1, &stmt, NULL) != SQLITE_OK) {
        fprintf(stderr, "Prepare failed (private history): %s\n", sqlite3_errmsg(db));
        return -1;
    }

    sqlite3_bind_int(stmt, 1, MSG_PRIVATE);
    sqlite3_bind_int(stmt, 2, user1_id);
    sqlite3_bind_int(stmt, 3, user2_id);
    sqlite3_bind_int(stmt, 4, user2_id);
    sqlite3_bind_int(stmt, 5, user1_id);
    sqlite3_bind_int(stmt, 6, max_messages);

    while (sqlite3_step(stmt) == SQLITE_ROW && count < max_messages) {
        messages[count].type = MSG_PRIVATE;
        messages[count].from_id = sqlite3_column_int(stmt, 0);
        messages[count].to_id = sqlite3_column_int(stmt, 1);
        messages[count].room_id = -1;
        messages[count].username[0] = '\0';
        messages[count].phone[0] = '\0';

        const unsigned char *content = sqlite3_column_text(stmt, 2);
        if (content) {
            strncpy(messages[count].payload, (const char *)content, MESSAGE_LEN - 1);
            messages[count].payload[MESSAGE_LEN - 1] = '\0';
        } else {
            messages[count].payload[0] = '\0';
        }

        count++;
    }

    sqlite3_finalize(stmt);
    return count;
}

int db_get_room_history(int room_id, Message *messages, int max_messages) {
    sqlite3_stmt *stmt = NULL;
    int count = 0;

    const char *select_sql =
        "SELECT sender_id, room_id, content "
        "FROM messages "
        "WHERE type = ? AND room_id = ? "
        "ORDER BY id ASC LIMIT ?;";

    if (sqlite3_prepare_v2(db, select_sql, -1, &stmt, NULL) != SQLITE_OK) {
        fprintf(stderr, "Prepare failed (room history): %s\n", sqlite3_errmsg(db));
        return -1;
    }

    sqlite3_bind_int(stmt, 1, MSG_ROOM_MESSAGE);
    sqlite3_bind_int(stmt, 2, room_id);
    sqlite3_bind_int(stmt, 3, max_messages);

    while (sqlite3_step(stmt) == SQLITE_ROW && count < max_messages) {
        messages[count].type = MSG_ROOM_MESSAGE;
        messages[count].from_id = sqlite3_column_int(stmt, 0);
        messages[count].to_id = -1;
        messages[count].room_id = sqlite3_column_int(stmt, 1);
        messages[count].username[0] = '\0';
        messages[count].phone[0] = '\0';

        const unsigned char *content = sqlite3_column_text(stmt, 2);
        if (content) {
            strncpy(messages[count].payload, (const char *)content, MESSAGE_LEN - 1);
            messages[count].payload[MESSAGE_LEN - 1] = '\0';
        } else {
            messages[count].payload[0] = '\0';
        }

        count++;
    }

    sqlite3_finalize(stmt);
    return count;
}
