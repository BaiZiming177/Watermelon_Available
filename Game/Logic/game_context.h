/**
 * @file game_context.h
 * @brief Synthetic Big Watermelon — architecture blueprint (FSM, context, controller API).
 *
 * Layering (design contract):
 *   - Data I/O:    SD card via FatFs; only from LOGIN / GAMEOVER transitions (no f_write in PLAYING).
 *   - Core logic:  physics & scoring (math); no LVGL, no blocking I/O.
 *   - UI:          LVGL; reads context, never owns authoritative game state.
 *   - Controller:  input events + timers; calls logic + requests I/O only where allowed.
 */

#ifndef GAME_CONTEXT_H
#define GAME_CONTEXT_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* -------------------------------------------------------------------------- */
/*  Finite state machine                                                      */
/* -------------------------------------------------------------------------- */

typedef enum {
    GAME_STATE_LOGIN = 0,
    GAME_STATE_PLAYING,
    GAME_STATE_GAMEOVER,
} game_state_t;

/* -------------------------------------------------------------------------- */
/*  Preview / drop pipeline (logic layer; UI only mirrors these fields)         */
/* -------------------------------------------------------------------------- */

/**
 * Describes one fruit in the drop queue. Level indexes the fruit tier (0 .. N-1).
 * Extend with fields (e.g. skin_id) later without breaking the rotation contract.
 */
typedef struct {
    uint8_t level;
} game_fruit_slot_t;

#define GAME_RANK_NUM_RECORDS 5u
#define GAME_PLAYER_NAME_MAX  32u

/* -------------------------------------------------------------------------- */
/*  Leaderboard (persisted via SD outside PLAYING)                            */
/* -------------------------------------------------------------------------- */

typedef struct {
    char     name[GAME_PLAYER_NAME_MAX];
    uint32_t score;
} rank_record_t;

/* -------------------------------------------------------------------------- */
/*  Authoritative game context (single source of truth for high-level state)  */
/* -------------------------------------------------------------------------- */

typedef struct game_context {
    game_state_t     state;
    char             player_name[GAME_PLAYER_NAME_MAX];
    uint32_t         score;

    /** Fruit that will spawn on the next committed drop action */
    game_fruit_slot_t current_fruit;
    /** Shown in preview UI; becomes current after a successful spawn */
    game_fruit_slot_t next_fruit;

    rank_record_t     rank_list[GAME_RANK_NUM_RECORDS];
    uint8_t             rank_dirty; /**< 1 if RAM list differs from SD since last save */
} game_context_t;

/* -------------------------------------------------------------------------- */
/*  Controller / logic API (contracts only — no FatFs bodies here)          */
/* -------------------------------------------------------------------------- */

/** Zero context, set state LOGIN, clear scores and preview slots (no SD I/O). */
void game_context_init(game_context_t *ctx);

/**
 * Begin a session from LOGIN: copy player name, reset score, fill preview slots,
 * transition to PLAYING. Does not perform SD writes.
 */
void game_start_new_session(game_context_t *ctx, const char *player_name);

/**
 * Enter GAMEOVER from PLAYING; may queue rank merge (caller saves SD outside physics/UI timers).
 * Idempotent if already GAMEOVER.
 */
void game_trigger_gameover(game_context_t *ctx);

/**
 * Load leaderboard from SD into ctx->rank_list. Call only from LOGIN or during GAMEOVER handling.
 * @return 0 on success, non-zero FatFs / format error.
 */
int game_load_rank_from_sd(game_context_t *ctx);

/**
 * Write ctx->rank_list to SD. Call only from LOGIN or GAMEOVER transition — never from 15 ms / 33 ms timers.
 * @return 0 on success, non-zero on error.
 */
int game_save_rank_to_sd(game_context_t *ctx);

/**
 * After a successful spawn: current_fruit.level ← next_fruit.level; next_fruit.level ← ADC%4 (see game_logic.c).
 * No I/O. Called from game_logic_commit_drop only after spawn succeeds.
 */
void game_rotate_preview_after_drop(game_context_t *ctx);

/**
 * Optional: insert current session into rank_list in RAM, mark rank_dirty; still call game_save_rank_to_sd()
 * from an allowed context (e.g. right after game_trigger_gameover on main thread / LVGL idle).
 */
void game_merge_score_into_rank_table(game_context_t *ctx);

#ifdef __cplusplus
}
#endif

#endif /* GAME_CONTEXT_H */
