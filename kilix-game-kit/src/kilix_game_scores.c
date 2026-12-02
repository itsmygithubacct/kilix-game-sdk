#include "kilix_game_scores.h"

#include "kilix_state_codec.h"

#include <string.h>

static const uint8_t score_magic[4] = {'K', 'X', 'H', 'S'};

static unsigned clamp_capacity(unsigned capacity)
{
    if (capacity < 1u) return 1u;
    if (capacity > KILIX_SCORE_TABLE_MAX) return KILIX_SCORE_TABLE_MAX;
    return capacity;
}

void kilix_score_table_init(kilix_score_table *table, unsigned capacity)
{
    if (table == NULL) return;
    memset(table, 0, sizeof(*table));
    table->capacity = (uint8_t)clamp_capacity(capacity);
}

static bool table_shape_valid(const kilix_score_table *table)
{
    return table != NULL && table->capacity >= 1u &&
           table->capacity <= KILIX_SCORE_TABLE_MAX &&
           table->count <= table->capacity;
}

int kilix_score_table_rank(const kilix_score_table *table, uint64_t score)
{
    unsigned i;
    if (!table_shape_valid(table) || score == 0u) return -1;
    for (i = 0; i < table->count; ++i)
        if (score > table->entries[i].score) return (int)i;
    return table->count < table->capacity ? (int)table->count : -1;
}

static void sanitize_name(char out[KILIX_SCORE_NAME_MAX + 1u], const char *name)
{
    size_t i = 0;
    memset(out, 0, KILIX_SCORE_NAME_MAX + 1u);
    if (name != NULL) {
        for (; i < KILIX_SCORE_NAME_MAX && name[i] != '\0'; ++i) {
            unsigned char c = (unsigned char)name[i];
            out[i] = (char)(c >= 32u && c <= 126u ? c : '?');
        }
    }
    /* Trailing spaces are padding, not part of the name. */
    while (i > 0u && out[i - 1u] == ' ') out[--i] = '\0';
    if (i == 0u) memcpy(out, "???", 4u);
}

int kilix_score_table_insert(kilix_score_table *table, const char *name,
                             uint64_t score, uint32_t detail, uint32_t stamp)
{
    int rank = kilix_score_table_rank(table, score);
    unsigned last, i;
    kilix_score_entry *entry;
    if (rank < 0) return -1;
    last = table->count < table->capacity ? table->count
                                          : (unsigned)table->capacity - 1u;
    for (i = last; i > (unsigned)rank; --i)
        table->entries[i] = table->entries[i - 1u];
    entry = &table->entries[rank];
    memset(entry, 0, sizeof(*entry));
    sanitize_name(entry->name, name);
    entry->score = score;
    entry->detail = detail;
    entry->stamp = stamp;
    if (table->count < table->capacity) ++table->count;
    return rank;
}

void kilix_score_table_seed(kilix_score_table *table, const char *const *names,
                            size_t name_count, uint64_t top_score,
                            uint64_t step)
{
    unsigned i, capacity;
    if (table == NULL) return;
    capacity = table->capacity ? table->capacity : KILIX_SCORE_TABLE_MAX;
    kilix_score_table_init(table, capacity);
    for (i = 0; i < table->capacity; ++i) {
        const char *name = "???";
        uint64_t reduce = step * (uint64_t)i;
        if (names != NULL && name_count > 0u)
            name = names[i < name_count ? i : name_count - 1u];
        if (reduce >= top_score) break;
        (void)kilix_score_table_insert(table, name, top_score - reduce, 0u, 0u);
    }
}

bool kilix_score_table_encode(const kilix_score_table *table, uint8_t *bytes,
                              size_t capacity, size_t *size)
{
    kilixstate_writer writer;
    unsigned i;
    if (!table_shape_valid(table) || bytes == NULL || size == NULL) return false;
    kilixstate_writer_init(&writer, bytes, capacity);
    if (!kilixstate_write_bytes(&writer, score_magic, sizeof(score_magic)) ||
        !kilixstate_write_u16(&writer, KILIX_SCORE_FORMAT_VERSION) ||
        !kilixstate_write_u8(&writer, table->capacity) ||
        !kilixstate_write_u8(&writer, table->count))
        return false;
    for (i = 0; i < table->count; ++i) {
        const kilix_score_entry *e = &table->entries[i];
        if (!kilixstate_write_bytes(&writer, e->name, KILIX_SCORE_NAME_MAX) ||
            !kilixstate_write_u64(&writer, e->score) ||
            !kilixstate_write_u32(&writer, e->detail) ||
            !kilixstate_write_u32(&writer, e->stamp))
            return false;
    }
    *size = kilixstate_writer_size(&writer);
    return kilixstate_writer_result(&writer) == KILIXSTATE_CODEC_OK;
}

bool kilix_score_table_decode(const uint8_t *bytes, size_t size,
                              kilix_score_table *out)
{
    kilixstate_reader reader;
    kilix_score_table table;
    uint8_t magic[4], capacity, count;
    uint16_t version;
    unsigned i, j;
    if (bytes == NULL || out == NULL) return false;
    kilixstate_reader_init(&reader, bytes, size);
    if (!kilixstate_read_bytes(&reader, magic, sizeof(magic)) ||
        memcmp(magic, score_magic, sizeof(magic)) != 0 ||
        !kilixstate_read_u16(&reader, &version) ||
        version != KILIX_SCORE_FORMAT_VERSION ||
        !kilixstate_read_u8(&reader, &capacity) ||
        !kilixstate_read_u8(&reader, &count) || capacity < 1u ||
        capacity > KILIX_SCORE_TABLE_MAX || count > capacity)
        return false;
    kilix_score_table_init(&table, capacity);
    for (i = 0; i < count; ++i) {
        kilix_score_entry *e = &table.entries[i];
        bool ended = false;
        if (!kilixstate_read_bytes(&reader, e->name, KILIX_SCORE_NAME_MAX) ||
            !kilixstate_read_u64(&reader, &e->score) ||
            !kilixstate_read_u32(&reader, &e->detail) ||
            !kilixstate_read_u32(&reader, &e->stamp))
            return false;
        e->name[KILIX_SCORE_NAME_MAX] = '\0';
        for (j = 0; j < KILIX_SCORE_NAME_MAX; ++j) {
            unsigned char c = (unsigned char)e->name[j];
            if (c == 0u) ended = true;
            else if (ended || c < 32u || c > 126u) return false;
        }
        if (e->name[0] == '\0' || e->score == 0u) return false;
        if (i > 0u && e->score > table.entries[i - 1u].score) return false;
    }
    if (!kilixstate_reader_require_finished(&reader)) return false;
    table.count = count;
    *out = table;
    return true;
}

kilixstate_result kilix_score_table_save(kilixstate_store *store,
                                         const kilix_score_table *table)
{
    uint8_t bytes[KILIX_SCORE_TABLE_ENCODED_MAX];
    size_t size = 0;
    if (store == NULL) return KILIXSTATE_INVALID;
    if (!kilix_score_table_encode(table, bytes, sizeof(bytes), &size))
        return KILIXSTATE_INVALID;
    return kilixstate_save(store, bytes, size);
}

kilixstate_result kilix_score_table_load(kilixstate_store *store,
                                         kilix_score_table *table)
{
    uint8_t bytes[KILIX_SCORE_TABLE_ENCODED_MAX];
    size_t size = 0;
    kilixstate_result result;
    if (store == NULL || table == NULL) return KILIXSTATE_INVALID;
    result = kilixstate_load(store, bytes, sizeof(bytes), &size);
    if (result == KILIXSTATE_BUFFER_TOO_SMALL) return KILIXSTATE_CORRUPT;
    if (result != KILIXSTATE_OK) return result;
    return kilix_score_table_decode(bytes, size, table) ? KILIXSTATE_OK
                                                       : KILIXSTATE_CORRUPT;
}

static const char initials_alphabet[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 ";

void kilix_initials_init(kilix_initials *initials, unsigned length)
{
    unsigned i;
    if (initials == NULL) return;
    memset(initials, 0, sizeof(*initials));
    if (length < 1u) length = 1u;
    if (length > KILIX_SCORE_NAME_MAX) length = KILIX_SCORE_NAME_MAX;
    initials->length = (uint8_t)length;
    for (i = 0; i < length; ++i) initials->text[i] = 'A';
}

void kilix_initials_cycle(kilix_initials *initials, int direction)
{
    const size_t count = sizeof(initials_alphabet) - 1u;
    const char *found;
    size_t index;
    char *slot;
    if (initials == NULL || initials->done || direction == 0) return;
    slot = &initials->text[initials->cursor];
    found = strchr(initials_alphabet, *slot);
    index = found && *slot ? (size_t)(found - initials_alphabet) : 0u;
    index = direction > 0 ? (index + 1u) % count : (index + count - 1u) % count;
    *slot = initials_alphabet[index];
}

void kilix_initials_next(kilix_initials *initials)
{
    if (initials == NULL || initials->done) return;
    if ((unsigned)initials->cursor + 1u >= initials->length) initials->done = true;
    else ++initials->cursor;
}

void kilix_initials_back(kilix_initials *initials)
{
    if (initials == NULL) return;
    initials->done = false;
    if (initials->cursor > 0u) --initials->cursor;
}

bool kilix_initials_type(kilix_initials *initials, uint32_t codepoint)
{
    char c;
    if (initials == NULL || initials->done) return false;
    if (codepoint >= 'a' && codepoint <= 'z') codepoint -= 'a' - 'A';
    if (!((codepoint >= 'A' && codepoint <= 'Z') ||
          (codepoint >= '0' && codepoint <= '9') || codepoint == ' '))
        return false;
    c = (char)codepoint;
    initials->text[initials->cursor] = c;
    kilix_initials_next(initials);
    return true;
}

const char *kilix_initials_name(kilix_initials *initials)
{
    if (initials == NULL) return "???";
    sanitize_name(initials->trimmed, initials->text);
    return initials->trimmed;
}
