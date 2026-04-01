#ifndef PHYSICS_ENGINE_H
#define PHYSICS_ENGINE_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GAME_PHYS_MAX_ENTITIES   50U
#define GAME_FRUIT_LEVELS        11U
#define MAX_LEVELS               GAME_FRUIT_LEVELS

#define GAME_PHYS_STEP_MS        15U
#define GAME_PHYS_SUBSTEPS       3U

/* Simulation tuning (Cortex-M7 FPU) */
#define PHYS_GRAVITY             12000.0f
#define PHYS_DRAG                0.5f
#define VELOCITY_ITERATIONS      8
#define MAX_CORRECTION           3.0f
#define COLLISION_SLOP           0.1f
#define FRUIT_RESTITUTION        0.55f
#define WALL_RESTITUTION         0.30f
#define POP_IMPULSE              350.0f
#define MIN_SEP_DIST             0.0001f

extern const float FRUIT_RADII[MAX_LEVELS];

typedef struct {
    float x;
    float y;
    float vx;
    float vy;
    float radius;
    float mass;
    float inv_mass;
    uint8_t level;
    bool is_active;
    int16_t merge_partner_id; /* -1 = none; pair lock during merge */
} fruit_entity_t;

typedef fruit_entity_t game_fruit_entity_t;

typedef struct {
    fruit_entity_t entities[GAME_PHYS_MAX_ENTITIES];
    float width;       /* inner playable width (between walls) */
    float height;      /* inner playable height */
    float origin_x;    /* left inner edge (world X) */
    float origin_y;    /* top inner edge (world Y) */
    uint32_t score_delta;
} physics_world_t;

typedef struct {
    float play_x;
    float play_y;
    float play_w;
    float play_h;
    float gravity;
    float wall_pad;
    float danger_y;
    float spawn_y;
} game_world_params_t;

typedef struct {
    game_world_params_t world;
    physics_world_t phys_world;
    uint32_t score;
    uint8_t running;
    uint8_t game_over;
    uint8_t awaiting_aim;
    float aim_x;
    float aim_y;
    uint8_t next_drop_level;
    uint32_t rng_state;
    float drop_cooldown; /* Prevent rapid tapping */
    uint8_t max_level_ever;
    uint16_t drop_count;
} game_physics_t;

void game_physics_init(game_physics_t *p, float play_x, float play_y, float play_w, float play_h);

void game_physics_reset(game_physics_t *p);

void game_physics_step(game_physics_t *p, float dt_sec);

int game_physics_spawn_fruit(game_physics_t *p, float x, float y, uint8_t level);

void game_physics_set_aim_xy(game_physics_t *p, float x, float y);

void game_physics_roll_next_drop(game_physics_t *p);

float game_physics_level_radius(uint8_t level);

#ifdef __cplusplus
}
#endif

#endif
