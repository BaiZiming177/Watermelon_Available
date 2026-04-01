#include "physics_engine.h"
#include <math.h>
#include <string.h>

#if defined(__CC_ARM) || defined(__ARMCC_VERSION)
#define fast_sqrtf __sqrtf
#else
#define fast_sqrtf sqrtf
#endif

static float s_phys_accumulator = 0.0f;
static const float PHYS_FIXED_DT = 0.01666f; /* 60 Hz fixed timestep */

const float FRUIT_RADII[MAX_LEVELS] = {
    14.0f, 18.0f, 22.0f, 28.0f, 34.0f, 42.0f, 52.0f, 62.0f, 74.0f, 88.0f, 102.0f
};

float game_physics_level_radius(uint8_t level)
{
    if(level >= MAX_LEVELS) {
        level = (uint8_t)(MAX_LEVELS - 1U);
    }
    return FRUIT_RADII[level];
}

static void entity_set_mass_from_radius(fruit_entity_t *e)
{
    float r = e->radius;
    if(r < 1.0f) {
        r = 1.0f;
    }
    e->mass = r * r;
    e->inv_mass = 1.0f / e->mass;
}

static float clampf(float v, float lo, float hi)
{
    if(v < lo) {
        return lo;
    }
    if(v > hi) {
        return hi;
    }
    return v;
}

static int find_free_slot(game_physics_t *p)
{
    for(uint32_t i = 0; i < GAME_PHYS_MAX_ENTITIES; i++) {
        if(!p->phys_world.entities[i].is_active) {
            return (int)i;
        }
    }
    return -1;
}

static void physics_integrate(game_physics_t *p, float dt)
{
    float g = p->world.gravity;
    float drag_mult = 1.0f / (1.0f + PHYS_DRAG * dt);

    for(uint32_t i = 0; i < GAME_PHYS_MAX_ENTITIES; i++) {
        fruit_entity_t *e = &p->phys_world.entities[i];
        if(!e->is_active) {
            continue;
        }
        e->vy += g * dt;
        e->vx *= drag_mult;
        e->vy *= drag_mult;
        e->x += e->vx * dt;
        e->y += e->vy * dt;
    }
}

static void wall_floor_resolve(game_physics_t *p, fruit_entity_t *e)
{
    float ox = p->phys_world.origin_x;
    float oy = p->phys_world.origin_y;
    float w = p->phys_world.width;
    float h = p->phys_world.height;
    float r = e->radius;

    float minx = ox + r;
    float maxx = ox + w - r;
    float maxy = oy + h - r;

    if(e->x < minx) {
        e->x = minx;
        e->vx = -e->vx * WALL_RESTITUTION;
    }
    if(e->x > maxx) {
        e->x = maxx;
        e->vx = -e->vx * WALL_RESTITUTION;
    }
    if(e->y > maxy) {
        e->y = maxy;
        if(e->vy > 0.0f) {
            e->vy = -e->vy * WALL_RESTITUTION;
        }
    }
}

static void fruit_pair_collision(game_physics_t *p, uint32_t ia, uint32_t ib)
{
    fruit_entity_t *a = &p->phys_world.entities[ia];
    fruit_entity_t *b = &p->phys_world.entities[ib];

    if(!a->is_active || !b->is_active) {
        return;
    }

    float min_d = a->radius + b->radius;
    float min_d2 = min_d * min_d;

    float ax = b->x - a->x;
    float ay = b->y - a->y;

    /* Broad-phase Y-axis early-out: if vertical gap already exceeds sum of radii, skip */
    if(fabsf(ay) > min_d) {
        return;
    }

    float d2 = ax * ax + ay * ay;
    if(d2 >= min_d2) {
        return;
    }

    float d = fast_sqrtf(d2);
    if(d < MIN_SEP_DIST) {
        ax = MIN_SEP_DIST;
        ay = 0.0f;
        d = MIN_SEP_DIST;
    }
    float nx = ax / d;
    float ny = ay / d;

    /* Deferred merge: lock pair, no impulse (still solid to others) */
    if(a->level == b->level && a->level < (uint8_t)(MAX_LEVELS - 1U) && a->merge_partner_id < 0 &&
       b->merge_partner_id < 0) {
        a->merge_partner_id = (int16_t)ib;
        b->merge_partner_id = (int16_t)ia;
        return;
    }

    if(a->merge_partner_id == (int16_t)ib || b->merge_partner_id == (int16_t)ia) {
        return;
    }

    float inv_a = a->inv_mass;
    float inv_b = b->inv_mass;
    float inv_sum = inv_a + inv_b;
    if(inv_sum < 1e-12f) {
        return;
    }

    float penetration = min_d - d;
    float corr_mag = penetration - COLLISION_SLOP;
    if(corr_mag > 0.0f) {
        if(corr_mag > MAX_CORRECTION) {
            corr_mag = MAX_CORRECTION;
        }
        float wa = inv_a / inv_sum;
        float wb = inv_b / inv_sum;
        a->x -= nx * corr_mag * wa;
        a->y -= ny * corr_mag * wa;
        b->x += nx * corr_mag * wb;
        b->y += ny * corr_mag * wb;
    }

    float rvx = b->vx - a->vx;
    float rvy = b->vy - a->vy;
    float reln = rvx * nx + rvy * ny;
    if(reln >= 0.0f) {
        return;
    }

    float current_restitution = FRUIT_RESTITUTION;
    uint8_t la = a->level;
    uint8_t lb = b->level;
    uint8_t lvl_diff = (la > lb) ? (uint8_t)(la - lb) : (uint8_t)(lb - la);

    /* 针对同级或差1级的碰撞补偿 */
    if(lvl_diff <= 1U) {
        current_restitution += 0.35f;
    }

    /* [新增] 针对小方块的专属高弹补偿：如果两个水果都很小（<=2级），让它们更活跃 */
    if(a->level <= 2U && b->level <= 2U) {
        current_restitution += 0.45f;
    }

    /* 限制最高弹性 */
    if(current_restitution > 0.95f) {
        current_restitution = 0.95f;
    }

    float j = -(1.0f + current_restitution) * reln / inv_sum;
    float jx = j * nx;
    float jy = j * ny;
    a->vx -= jx * inv_a;
    a->vy -= jy * inv_a;
    b->vx += jx * inv_b;
    b->vy += jy * inv_b;
}

static void merge_post_clamp(game_physics_t *p, fruit_entity_t *e)
{
    wall_floor_resolve(p, e);
}

static void merge_execute_frame(game_physics_t *p)
{
    fruit_entity_t *ents = p->phys_world.entities;

    for(uint32_t i = 0; i < GAME_PHYS_MAX_ENTITIES; i++) {
        if(!ents[i].is_active) {
            continue;
        }
        int j = (int)ents[i].merge_partner_id;
        if(j < 0) {
            continue;
        }
        if(j <= (int)i) {
            continue;
        }
        if(!ents[j].is_active || ents[j].merge_partner_id != (int16_t)i) {
            ents[i].merge_partner_id = -1;
            continue;
        }

        fruit_entity_t *a = &ents[i];
        fruit_entity_t *b = &ents[j];

        float vx = (a->vx + b->vx) * 0.5f;
        float vy = (a->vy + b->vy) * 0.5f;
        float mx = (a->x + b->x) * 0.5f;
        float my = (a->y + b->y) * 0.5f;

        b->is_active = false;
        b->merge_partner_id = -1;

        a->level = (uint8_t)(a->level + 1U);
        if(a->level >= MAX_LEVELS) {
            a->level = (uint8_t)(MAX_LEVELS - 1U);
        }
        if(a->level > p->max_level_ever) {
            p->max_level_ever = a->level;
        }
        a->radius = FRUIT_RADII[a->level];
        entity_set_mass_from_radius(a);
        a->vx = vx;
        a->vy = vy;
        a->x = mx;
        a->y = my;
        a->merge_partner_id = -1;

        merge_post_clamp(p, a);

        uint32_t new_lv = (uint32_t)a->level;
        p->phys_world.score_delta += (uint32_t)(1u << new_lv) * 10u;

        float pop_r = a->radius * 2.0f;
        float pop_r2 = pop_r * pop_r;

        for(uint32_t k = 0; k < GAME_PHYS_MAX_ENTITIES; k++) {
            if(k == i || k == (uint32_t)j) {
                continue;
            }
            fruit_entity_t *o = &ents[k];
            if(!o->is_active) {
                continue;
            }
            float pdx = o->x - mx;
            float pdy = o->y - my;
            float pd2 = pdx * pdx + pdy * pdy;
            if(pd2 > pop_r2 || pd2 < 1e-10f) {
                continue;
            }
            float pd = fast_sqrtf(pd2);
            if(pd < MIN_SEP_DIST) {
                pdx = MIN_SEP_DIST;
                pdy = 0.0f;
                pd = MIN_SEP_DIST;
            }
            float pnx = pdx / pd;
            float pny = pdy / pd;
            // Direct velocity boost for arcade feel, bypassing inv_mass scaling
            // 150.0f provides a satisfying visual "pop" separation
            o->vx += pnx * 150.0f;
            o->vy += pny * 150.0f;
        }
    }
}

static void check_game_over(game_physics_t *p)
{
    for(uint32_t i = 0; i < GAME_PHYS_MAX_ENTITIES; i++) {
        fruit_entity_t *e = &p->phys_world.entities[i];
        if(!e->is_active) {
            continue;
        }

        if(e->y - e->radius < p->world.danger_y) {
            // CRITICAL FIX: Only trigger game over if the fruit is relatively still.
            // Ignore freshly spawned fruits (vy = ~120) or those popped upward (vy < -25).
            if(e->vy > -25.0f && e->vy < 25.0f) {
                p->game_over = 1;
                p->running = 0;
                return;
            }
        }
    }
}

void game_physics_init(game_physics_t *p, float play_x, float play_y, float play_w, float play_h)
{
    memset(p, 0, sizeof(*p));
    p->world.play_x = play_x;
    p->world.play_y = play_y;
    p->world.play_w = play_w;
    p->world.play_h = play_h;
    p->world.gravity = PHYS_GRAVITY;
    p->world.wall_pad = 6.0f;
    p->world.danger_y = play_y + 95.0f;
    p->world.spawn_y = play_y + 72.0f;

    float pad = p->world.wall_pad;
    p->phys_world.origin_x = play_x + pad;
    p->phys_world.origin_y = play_y;
    p->phys_world.width = play_w - 2.0f * pad;
    p->phys_world.height = play_h;
    p->phys_world.score_delta = 0U;

    p->rng_state = 0xACE1u;
    game_physics_reset(p);
}

void game_physics_reset(game_physics_t *p)
{
    memset(p->phys_world.entities, 0, sizeof(p->phys_world.entities));
    for(uint32_t i = 0; i < GAME_PHYS_MAX_ENTITIES; i++) {
        p->phys_world.entities[i].merge_partner_id = -1;
    }
    p->phys_world.score_delta = 0U;
    p->score = 0U;
    p->game_over = 0U;
    p->awaiting_aim = 1U;
    p->aim_x = p->world.play_x + p->world.play_w * 0.5f;
    game_physics_set_aim_xy(p, p->aim_x, 9999.0f);
    p->max_level_ever = 0;
    p->drop_count = 0;
    game_physics_roll_next_drop(p);
}

void game_physics_set_aim_xy(game_physics_t *p, float x, float y)
{
    uint8_t lv = p->next_drop_level;
    if(lv >= MAX_LEVELS) {
        lv = (uint8_t)(MAX_LEVELS - 1U);
    }
    float r = FRUIT_RADII[lv];

    /* 1. X 轴边界限制（保持与物理世界一致） */
    float lo_x = p->world.play_x + p->world.wall_pad + r + 2.0f;
    float hi_x = p->world.play_x + p->world.play_w - p->world.wall_pad - r - 2.0f;
    p->aim_x = clampf(x, lo_x, hi_x);

    /* 2. Y 轴严格钳制到 [0, 150]（逻辑层定义的预览控制区） */
    if(y < 0.0f) {
        p->aim_y = 0.0f;
    } else if(y > 150.0f) {
        p->aim_y = 150.0f;
    } else {
        p->aim_y = y;
    }
}

void game_physics_roll_next_drop(game_physics_t *p)
{
    if(p->drop_count < 10) {
        p->next_drop_level = 0;
        return;
    }

    p->rng_state = p->rng_state * 1103515245u + 12345u;

    int small_fruit_count = 0;
    uint8_t max_board_level = 0;

    /* 1. 扫描当前场上存活的水果状态 */
    for(uint32_t i = 0; i < GAME_PHYS_MAX_ENTITIES; i++) {
        if(p->phys_world.entities[i].is_active) {
            uint8_t lvl = p->phys_world.entities[i].level;
            if(lvl <= 1) {
                small_fruit_count++;
            }
            if(lvl > max_board_level) {
                max_board_level = lvl;
            }
        }
    }

    /* 2. 动态计算允许掉落的最高等级 */
    uint8_t allowed_max_drop = 0;

    /* 如果场上小方块很少（<3），且已经合出了较大的水果，才允许掉落更大的水果来救场 */
    if(small_fruit_count < 3 && max_board_level >= 2) {
        allowed_max_drop = (uint8_t)(max_board_level / 2U);
        /* 最高只允许直接掉落 3 级（对应第4个大小）的水果 */
        if(allowed_max_drop > 3U) {
            allowed_max_drop = 3U;
        }
    } else {
        /* 否则（开局或场上小方块很多），只能掉落 0 级或 1 级的最小水果 */
        allowed_max_drop = 1U;
    }

    /* 3. 随机生成 */
    p->next_drop_level = (uint8_t)((p->rng_state >> 16) % (uint32_t)(allowed_max_drop + 1U));
}

void game_physics_step(game_physics_t *p, float dt_sec)
{
    if(p->drop_cooldown > 0.0f) {
        p->drop_cooldown -= dt_sec;
        if(p->drop_cooldown < 0.0f) {
            p->drop_cooldown = 0.0f;
        }
    }

    if(!p->running || p->game_over) {
        return;
    }

    /* Fixed timestep accumulator: decouple physics from frame rate */
    s_phys_accumulator += dt_sec;
    /* Prevent spiral of death: clamp accumulator to at most 4 fixed steps */
    if(s_phys_accumulator > PHYS_FIXED_DT * 4.0f) {
        s_phys_accumulator = PHYS_FIXED_DT * 4.0f;
    }

    while(s_phys_accumulator >= PHYS_FIXED_DT) {
        s_phys_accumulator -= PHYS_FIXED_DT;

        p->phys_world.score_delta = 0U;
        float h = PHYS_FIXED_DT / (float)GAME_PHYS_SUBSTEPS;

        for(int s = 0; s < (int)GAME_PHYS_SUBSTEPS; s++) {
            physics_integrate(p, h);

            for(int iter = 0; iter < VELOCITY_ITERATIONS; iter++) {
                for(uint32_t i = 0; i < GAME_PHYS_MAX_ENTITIES; i++) {
                    for(uint32_t j = i + 1; j < GAME_PHYS_MAX_ENTITIES; j++) {
                        fruit_pair_collision(p, i, j);
                    }
                }
                for(uint32_t i = 0; i < GAME_PHYS_MAX_ENTITIES; i++) {
                    if(p->phys_world.entities[i].is_active) {
                        wall_floor_resolve(p, &p->phys_world.entities[i]);
                    }
                }
            }
        }

        merge_execute_frame(p);
        p->score += p->phys_world.score_delta;
        p->phys_world.score_delta = 0U;

        check_game_over(p);
        if(p->game_over) {
            break;
        }
    }
}

int game_physics_spawn_fruit(game_physics_t *p, float x, float y, uint8_t level)
{
    if(p->drop_cooldown > 0.0f) {
        return -1;
    }
    if(level >= MAX_LEVELS) {
        level = (uint8_t)(MAX_LEVELS - 1U);
    }
    int slot = find_free_slot(p);
    if(slot < 0) {
        return -1;
    }
    fruit_entity_t *e = &p->phys_world.entities[(uint32_t)slot];
    memset(e, 0, sizeof(*e));
    e->is_active = true;
    e->merge_partner_id = -1;
    e->level = level;
    e->radius = FRUIT_RADII[level];
    entity_set_mass_from_radius(e);
    e->x = x;
    e->y = y;
    e->vx = 0.0f;
    e->vy = 800.0f;
    p->drop_cooldown = 0.25f;
    p->drop_count++;
    return slot;
}
