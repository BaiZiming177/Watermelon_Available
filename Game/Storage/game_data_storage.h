#ifndef GAME_DATA_STORAGE_H
#define GAME_DATA_STORAGE_H

#include "../Logic/game_context.h"

#ifdef __cplusplus
extern "C" {
#endif

void game_storage_load_rank(game_context_t *ctx);
void game_storage_save_rank(game_context_t *ctx);

/** Thin wrappers (contract from game_context.h); 0 = OK-style, -1 = I/O failure */
int game_load_rank_from_sd(game_context_t *ctx);
int game_save_rank_to_sd(game_context_t *ctx);

#ifdef __cplusplus
}
#endif

#endif
