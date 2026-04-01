/**
 * @file game_data_storage.c
 * @brief FatFs persistence for leaderboard (LOGIN / GAMEOVER only — not from timers).
 */

#include "game_data_storage.h"
#include "ff.h"

#include <string.h>

#define RANK_FILE_PATH   "0:/watermelon_rank.bin"

static void game_storage_rank_defaults(game_context_t *ctx)
{
    if(ctx == NULL) {
        return;
    }
    for(unsigned i = 0; i < GAME_RANK_NUM_RECORDS; i++) {
        memset(&ctx->rank_list[i], 0, sizeof(ctx->rank_list[i]));
        strncpy(ctx->rank_list[i].name, "---", GAME_PLAYER_NAME_MAX - 1u);
        ctx->rank_list[i].name[GAME_PLAYER_NAME_MAX - 1u] = '\0';
        ctx->rank_list[i].score = 0u;
    }
}

void game_storage_load_rank(game_context_t *ctx)
{
    if(ctx == NULL) {
        return;
    }

    const UINT expect = (UINT)(sizeof(rank_record_t) * GAME_RANK_NUM_RECORDS);
    FIL fp;
    FRESULT fr = f_open(&fp, RANK_FILE_PATH, FA_READ);
    if(fr != FR_OK) {
        game_storage_rank_defaults(ctx);
        return;
    }

    UINT br = 0u;
    fr = f_read(&fp, ctx->rank_list, expect, &br);
    f_close(&fp);

    if(fr != FR_OK || br != expect) {
        game_storage_rank_defaults(ctx);
    }
}

void game_storage_save_rank(game_context_t *ctx)
{
    if(ctx == NULL) {
        return;
    }

    const UINT nb = (UINT)(sizeof(rank_record_t) * GAME_RANK_NUM_RECORDS);
    FIL fp;
    FRESULT fr = f_open(&fp, RANK_FILE_PATH, FA_WRITE | FA_CREATE_ALWAYS);
    if(fr != FR_OK) {
        return;
    }

    UINT bw = 0u;
    fr = f_write(&fp, ctx->rank_list, nb, &bw);
    f_close(&fp);

    if(fr == FR_OK && bw == nb) {
        ctx->rank_dirty = 0u;
    }
}

int game_load_rank_from_sd(game_context_t *ctx)
{
    game_storage_load_rank(ctx);
    return 0;
}

int game_save_rank_to_sd(game_context_t *ctx)
{
    game_storage_save_rank(ctx);
    return 0;
}
