/**
 * @file game_logic.h
 * @brief Core FSM + preview queue + physics binding (no LVGL).
 */

#ifndef GAME_LOGIC_H
#define GAME_LOGIC_H

#include "game_context.h"
#include "physics_engine.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Must be called once before game_start_new_session / commit_drop (e.g. after physics_init). */
void game_logic_register_physics(game_physics_t *phys);

/* --- Declarations matching game_context.h (implemented in game_logic.c) --- */
void game_context_init(game_context_t *ctx);
void game_start_new_session(game_context_t *ctx, const char *player_name);
void game_trigger_gameover(game_context_t *ctx);
int game_load_rank_from_sd(game_context_t *ctx);
int game_save_rank_to_sd(game_context_t *ctx);
void game_rotate_preview_after_drop(game_context_t *ctx);
void game_merge_score_into_rank_table(game_context_t *ctx);

/* --- Explicit FSM transitions (logic-owned side effects) --- */
void game_set_state_login(game_context_t *ctx);
void game_set_state_playing(game_context_t *ctx);
void game_set_state_gameover(game_context_t *ctx);

/**
 * Drop pipeline: spawn with ctx->current_fruit.level first, then rotate preview (current ← next,
 * next ← game_board_adc_noise_sample() % 4). Uses internal spawn_y from physics world.
 * @return spawn slot (>= 0) or -1 if not PLAYING / no phys / spawn failed (preview not rotated).
 */
int game_logic_commit_drop(game_context_t *ctx, float aim_x, float aim_y);

/** Reseed preview PRNG from SysTick / entropy hook (not for crypto). */
void game_logic_reseed_preview_rng(void);

/** New round while staying on PLAYING: reset physics + scores + preview. */
void game_logic_restart_round(game_context_t *ctx);

#ifdef __cplusplus
}
#endif

#endif /* GAME_LOGIC_H */
