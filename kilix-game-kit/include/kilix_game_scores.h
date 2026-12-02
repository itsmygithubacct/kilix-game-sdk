#ifndef KILIX_GAME_SCORES_H
#define KILIX_GAME_SCORES_H

/*
 * Arcade high-score tables and initials entry.
 *
 * A table keeps up to KILIX_SCORE_TABLE_MAX entries sorted by descending
 * score. Equal scores keep their arrival order: an earlier holder is never
 * displaced by a later equal score. Names are short printable-ASCII tags
 * (arcade initials by default). Tables encode into a versioned, bounded,
 * little-endian payload that kilix-state stores atomically; decoding rejects
 * unsorted, oversized, or malformed payloads instead of trusting them.
 *
 * kilix_initials is a small allocation-free state machine for the classic
 * "enter your initials" screen: cycle a letter up and down, move between
 * slots, rub out, accept typed characters, and confirm.
 */

#include "kilix_state.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KILIX_SCORE_TABLE_MAX 16u
#define KILIX_SCORE_NAME_MAX 8u
#define KILIX_SCORE_FORMAT_VERSION 1u
/* magic(4) version(2) capacity(1) count(1) + entries */
#define KILIX_SCORE_ENTRY_ENCODED_SIZE (KILIX_SCORE_NAME_MAX + 8u + 4u + 4u)
#define KILIX_SCORE_TABLE_ENCODED_MAX \
    (8u + KILIX_SCORE_TABLE_MAX * KILIX_SCORE_ENTRY_ENCODED_SIZE)

typedef struct kilix_score_entry {
    char name[KILIX_SCORE_NAME_MAX + 1u];
    uint64_t score;
    uint32_t detail; /* game-defined: mode, level reached, balls, ... */
    uint32_t stamp;  /* game-defined: date, sequence number, ... */
} kilix_score_entry;

typedef struct kilix_score_table {
    kilix_score_entry entries[KILIX_SCORE_TABLE_MAX];
    uint8_t count;
    uint8_t capacity;
} kilix_score_table;

/* capacity is clamped to 1..KILIX_SCORE_TABLE_MAX. */
void kilix_score_table_init(kilix_score_table *table, unsigned capacity);
/* Rank (0 = best) a new score would take, or -1 if it does not qualify.
 * Zero never qualifies. */
int kilix_score_table_rank(const kilix_score_table *table, uint64_t score);
/* Inserts and returns the rank, or -1. The name is sanitized: characters
 * outside printable ASCII become '?', and it is truncated to
 * KILIX_SCORE_NAME_MAX. An empty or NULL name is stored as "???". */
int kilix_score_table_insert(kilix_score_table *table, const char *name,
                             uint64_t score, uint32_t detail, uint32_t stamp);
/* Fill a fresh table with default entries (descending scores). names may
 * hold fewer than count entries; missing ones repeat the last. */
void kilix_score_table_seed(kilix_score_table *table, const char *const *names,
                            size_t name_count, uint64_t top_score,
                            uint64_t step);

bool kilix_score_table_encode(const kilix_score_table *table, uint8_t *bytes,
                              size_t capacity, size_t *size);
bool kilix_score_table_decode(const uint8_t *bytes, size_t size,
                              kilix_score_table *table);

/* Convenience wrappers over an initialized kilix-state store. Load leaves
 * *table untouched unless it returns KILIXSTATE_OK; a payload that fails to
 * decode is reported as KILIXSTATE_CORRUPT. */
kilixstate_result kilix_score_table_save(kilixstate_store *store,
                                         const kilix_score_table *table);
kilixstate_result kilix_score_table_load(kilixstate_store *store,
                                         kilix_score_table *table);

typedef struct kilix_initials {
    char text[KILIX_SCORE_NAME_MAX + 1u];
    char trimmed[KILIX_SCORE_NAME_MAX + 1u];
    uint8_t length;   /* slots in use, 1..KILIX_SCORE_NAME_MAX */
    uint8_t cursor;   /* slot being edited */
    bool done;
} kilix_initials;

/* Starts with length slots of 'A'. length is clamped to 1..NAME_MAX. */
void kilix_initials_init(kilix_initials *initials, unsigned length);
/* Cycles the current slot through A-Z, 0-9, space (wrapping). */
void kilix_initials_cycle(kilix_initials *initials, int direction);
/* Advance to the next slot; on the last slot this confirms (done = true). */
void kilix_initials_next(kilix_initials *initials);
/* Back one slot (no-op on the first). */
void kilix_initials_back(kilix_initials *initials);
/* Typed character: letters are upper-cased into the current slot and the
 * cursor advances (confirming after the last slot). Returns false for
 * characters outside A-Z, a-z, 0-9 and space. */
bool kilix_initials_type(kilix_initials *initials, uint32_t codepoint);
/* Trimmed name ("???" if blank) for kilix_score_table_insert. */
const char *kilix_initials_name(kilix_initials *initials);

#ifdef __cplusplus
}
#endif

#endif
