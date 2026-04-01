/**
 * @file game_logic.c
 * @brief Core FSM, preview queue, physics binding — no LVGL, no blocking FatFs in PLAYING.
 *
 * Layers: this file is the Logic layer; Storage callbacks are stubs until SD format exists.
 */

#include "game_logic.h"
#include "../Storage/game_data_storage.h"
#include "gd32h7xx.h"

#include <string.h>

/* -------------------------------------------------------------------------- */
/*  Physics binding (single registered world)                                  */
/* -------------------------------------------------------------------------- */

static game_physics_t *g_phys;

void game_logic_register_physics(game_physics_t *phys)
{
    g_phys = phys;
}

/* -------------------------------------------------------------------------- */
/*  PRNG: LFSR / LCG mix — seeded from SysTick + optional board hook           */
/* -------------------------------------------------------------------------- */

static uint32_t s_preview_rng = 0xC001D00Du;

/**
 * Optional weak hook: sample a floating ADC channel or TRNG if available.
 * Override in another translation unit on the board; default returns 0.
 */
#if defined(__CC_ARM) || defined(__ARMCC_VERSION)
__weak uint32_t game_board_adc_noise_sample(void)
#else
__attribute__((weak)) uint32_t game_board_adc_noise_sample(void)
#endif
{
    return 0u;
}

void game_logic_reseed_preview_rng(void)
{
    uint32_t e = (uint32_t)SysTick->VAL ^ ((uint32_t)SysTick->LOAD << 1);
    e ^= game_board_adc_noise_sample();
    e ^= (uint32_t)(uintptr_t)&s_preview_rng;
    if(e == 0u) {
        e = 0x1BADC0DEu;
    }
    s_preview_rng ^= e;
    if(s_preview_rng == 0u) {
        s_preview_rng = 0xA5A5A5A5u;
    }
}

//static uint32_t prng_next_u32(void)
//{
//    /* Numerical Recipes LCG (good enough for fruit tiers, not crypto) */
//    s_preview_rng = s_preview_rng * 1664525u + 1013904223u;
//    return s_preview_rng;
//}

/** Uniform 0..3 inclusive (preview tier) */
static void roll_initial_preview_pair(game_context_t *ctx)
{
    if(g_phys != NULL) {
        game_physics_roll_next_drop(g_phys);
        ctx->current_fruit.level = g_phys->next_drop_level;
        game_physics_roll_next_drop(g_phys);
        ctx->next_fruit.level = g_phys->next_drop_level;
    } else {
        ctx->current_fruit.level = 0;
        ctx->next_fruit.level = 0;
    }
}

/**
 * rank_list[0] highest … rank_list[4] lowest. Qualify if score beats the 5th slot.
 * @param write_sd 1 to call game_storage_save_rank (GAMEOVER path only).
 */
static void rank_try_insert_current_player(game_context_t *ctx, int write_sd)
{
    if(ctx == NULL) {
        return;
    }
    if(ctx->score <= ctx->rank_list[4].score) {
        return;
    }

    int ins = -1;
    for(unsigned i = 0; i < GAME_RANK_NUM_RECORDS; i++) {
        if(ctx->score > ctx->rank_list[i].score) {
            ins = (int)i;
            break;
        }
    }
    if(ins < 0) {
        return;
    }

    for(int i = (int)GAME_RANK_NUM_RECORDS - 1; i > ins; i--) {
        ctx->rank_list[i] = ctx->rank_list[i - 1];
    }

    memset(&ctx->rank_list[ins], 0, sizeof(ctx->rank_list[ins]));
    strncpy(ctx->rank_list[ins].name, ctx->player_name, GAME_PLAYER_NAME_MAX - 1u);
    ctx->rank_list[ins].name[GAME_PLAYER_NAME_MAX - 1u] = '\0';
    ctx->rank_list[ins].score = ctx->score;
    ctx->rank_dirty = 1u;

    if(write_sd) {
        game_storage_save_rank(ctx);
    }
}

/* -------------------------------------------------------------------------- */
/*  game_context.h API                                                         */
/* -------------------------------------------------------------------------- */

void game_context_init(game_context_t *ctx)
{
    if(ctx == NULL) {
        return;
    }
    memset(ctx, 0, sizeof(*ctx));
    ctx->state = GAME_STATE_LOGIN;
    game_storage_load_rank(ctx);
}

void game_rotate_preview_after_drop(game_context_t *ctx)
{
    if(ctx == NULL) {
        return;
    }
    ctx->current_fruit.level = ctx->next_fruit.level;
    if(g_phys != NULL) {
        game_physics_roll_next_drop(g_phys);
        ctx->next_fruit.level = g_phys->next_drop_level;
    }
}

void game_start_new_session(game_context_t *ctx, const char *player_name)
{
    if(ctx == NULL || g_phys == NULL) {
        return;
    }

    game_logic_reseed_preview_rng();

    if(player_name != NULL) {
        strncpy(ctx->player_name, player_name, GAME_PLAYER_NAME_MAX - 1u);
        ctx->player_name[GAME_PLAYER_NAME_MAX - 1u] = '\0';
    } else {
        ctx->player_name[0] = '\0';
    }

    ctx->score = 0u;
    roll_initial_preview_pair(ctx);

    game_physics_reset(g_phys);
    g_phys->score = 0u;
    g_phys->game_over = 0u;
    g_phys->running = 1u;
    g_phys->next_drop_level = ctx->next_fruit.level;
    g_phys->aim_x = g_phys->world.play_x + g_phys->world.play_w * 0.5f;

    ctx->state = GAME_STATE_PLAYING;
}

void game_trigger_gameover(game_context_t *ctx)
{
    if(ctx == NULL) {
        return;
    }
    if(ctx->state == GAME_STATE_GAMEOVER) {
        return;
    }
    if(ctx->state != GAME_STATE_PLAYING) {
        return;
    }

    if(g_phys != NULL) {
        ctx->score = g_phys->score;
        g_phys->running = 0u;
        g_phys->game_over = 1u;
    }

    ctx->state = GAME_STATE_GAMEOVER;

    rank_try_insert_current_player(ctx, 1);
}

void game_merge_score_into_rank_table(game_context_t *ctx)
{
    rank_try_insert_current_player(ctx, 0);
}

/* -------------------------------------------------------------------------- */
/*  Explicit FSM helpers                                                       */
/* -------------------------------------------------------------------------- */

void game_set_state_login(game_context_t *ctx)
{
    if(ctx == NULL) {
        return;
    }
    ctx->state = GAME_STATE_LOGIN;
    game_storage_load_rank(ctx);
    if(g_phys != NULL) {
        g_phys->running = 0u;
    }
}

void game_set_state_playing(game_context_t *ctx)
{
    if(ctx == NULL) {
        return;
    }
    ctx->state = GAME_STATE_PLAYING;
    if(g_phys != NULL) {
        g_phys->running = 1u;
    }
}

void game_set_state_gameover(game_context_t *ctx)
{
    game_trigger_gameover(ctx);
}

/* -------------------------------------------------------------------------- */
/*  Spawn pipeline                                                             */
/* -------------------------------------------------------------------------- */

int game_logic_commit_drop(game_context_t *ctx, float aim_x, float aim_y)
{
    if(ctx == NULL || g_phys == NULL) {
        return -1;
    }
    if(ctx->state != GAME_STATE_PLAYING) {
        return -1;
    }
    if(g_phys->game_over) {
        return -1;
    }

    game_physics_set_aim_xy(g_phys, aim_x, aim_y);
    aim_x = g_phys->aim_x;
    aim_y = g_phys->aim_y;
    /* 1) Spawn first at aim_x/aim_y using physics clamp (aim_xy) */
    int slot = game_physics_spawn_fruit(g_phys, aim_x, aim_y, ctx->current_fruit.level);
    if(slot < 0) {
        return -1;
    }
    /* 1b) Post-spawn initialization: ensure a small downward velocity to overcome friction */
    if(slot < (int)GAME_PHYS_MAX_ENTITIES) {
        g_phys->phys_world.entities[(uint32_t)slot].vy = 100.0f;
    }
    /* 2)–3) Rotate queue only after successful spawn */
    game_rotate_preview_after_drop(ctx);
    return slot;
}

void game_logic_restart_round(game_context_t *ctx)
{
    if(ctx == NULL || g_phys == NULL) {
        return;
    }

    /* 1. Total wipe: all entities cleared (50 slots) */
    game_physics_reset(g_phys);

    /* 2. Force run / not game over */
    g_phys->running = 1u;
    g_phys->game_over = 0u;

    /* 3. Score + FSM */
    ctx->score = 0u;
    ctx->state = GAME_STATE_PLAYING;

    /* 4. Immediate preview seed from board hook */
    game_physics_roll_next_drop(g_phys);
    ctx->current_fruit.level = g_phys->next_drop_level;
    game_physics_roll_next_drop(g_phys);
    ctx->next_fruit.level = g_phys->next_drop_level;
}
