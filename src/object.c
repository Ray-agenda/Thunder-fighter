#include <stdlib.h>
#include <math.h>
#include "game.h"

/* =========================
 * 物件設計
 * 負責：Player / Bullet / Enemy / Explosion / PowerUp / Star / Boss
 * ========================= */

/* ---------- Player ---------- */

void player_init(Player *player)
{
    player->rect.w = 48;
    player->rect.h = 48;
    player->rect.x = (SCREEN_WIDTH - player->rect.w) / 2.0f;
    player->rect.y = SCREEN_HEIGHT - player->rect.h - 16;
    player->speed = PLAYER_SPEED;
    player->hp = PLAYER_MAX_HP;
    player->lives = 1;
    player->score = 0;
    player->alive = true;
    player->fire_cooldown = 0;
}

void player_move(Player *player, int dx, int dy)
{
    if (!player->alive) {
        return;
    }

    player->rect.x += dx * player->speed;
    player->rect.y += dy * player->speed;

    if (player->rect.x < 0) {
        player->rect.x = 0;
    }
    if (player->rect.y < 0) {
        player->rect.y = 0;
    }
    if (player->rect.x + player->rect.w > SCREEN_WIDTH) {
        player->rect.x = SCREEN_WIDTH - player->rect.w;
    }
    if (player->rect.y + player->rect.h > SCREEN_HEIGHT) {
        player->rect.y = SCREEN_HEIGHT - player->rect.h;
    }
}

void player_fire(Game *game)
{
    if (!game->player.alive) {
        return;
    }
    if (game->player.fire_cooldown > 0) {
        return;
    }

    float cx = game->player.rect.x + game->player.rect.w / 2.0f;
    float cy = game->player.rect.y;

    /* 每發子彈傷害：基礎 10，彈道數每多 1 條衰減 5%
     * （1 級:10、2 級:9、3 級:9、4 級:8、5 級:8） */
    {
        float falloff = 1.0f - 0.05f * (float)(game->fire_level - 1);
        int dmg = (int)(PLAYER_BULLET_DAMAGE * falloff);
        if (dmg < 1) dmg = 1;

        /* 依火力等級發射不同彈數（最多 5 條彈道） */
        if (game->fire_level >= 5) {
            /* 5 級：中間 + 左右兩對，共 5 發 */
            bullet_spawn(game, cx - 2, cy, -BULLET_SPEED, 0, BULLET_OWNER_PLAYER, dmg);
            bullet_spawn(game, cx - 18, cy + 8, -BULLET_SPEED, 0, BULLET_OWNER_PLAYER, dmg);
            bullet_spawn(game, cx + 14, cy + 8, -BULLET_SPEED, 0, BULLET_OWNER_PLAYER, dmg);
            bullet_spawn(game, cx - 34, cy + 8, -BULLET_SPEED, 0, BULLET_OWNER_PLAYER, dmg);
            bullet_spawn(game, cx + 30, cy + 8, -BULLET_SPEED, 0, BULLET_OWNER_PLAYER, dmg);
        } else if (game->fire_level >= 4) {
            /* 4 級：左右兩對，共 4 發 */
            bullet_spawn(game, cx - 18, cy + 8, -BULLET_SPEED, 0, BULLET_OWNER_PLAYER, dmg);
            bullet_spawn(game, cx + 14, cy + 8, -BULLET_SPEED, 0, BULLET_OWNER_PLAYER, dmg);
            bullet_spawn(game, cx - 34, cy + 8, -BULLET_SPEED, 0, BULLET_OWNER_PLAYER, dmg);
            bullet_spawn(game, cx + 30, cy + 8, -BULLET_SPEED, 0, BULLET_OWNER_PLAYER, dmg);
        } else if (game->fire_level >= 3) {
            /* 3 級：三發平行 */
            bullet_spawn(game, cx - 2, cy, -BULLET_SPEED, 0, BULLET_OWNER_PLAYER, dmg);
            bullet_spawn(game, cx - 14, cy + 8, -BULLET_SPEED, 0, BULLET_OWNER_PLAYER, dmg);
            bullet_spawn(game, cx + 10, cy + 8, -BULLET_SPEED, 0, BULLET_OWNER_PLAYER, dmg);
        } else if (game->fire_level >= 2) {
            /* 2 級：兩發平行 */
            bullet_spawn(game, cx - 10, cy, -BULLET_SPEED, 0, BULLET_OWNER_PLAYER, dmg);
            bullet_spawn(game, cx + 6, cy, -BULLET_SPEED, 0, BULLET_OWNER_PLAYER, dmg);
        } else {
            /* 1 級：單發 */
            bullet_spawn(game, cx - 2, cy, -BULLET_SPEED, 0, BULLET_OWNER_PLAYER, dmg);
        }
    }

    game->player.fire_cooldown = PLAYER_FIRE_INTERVAL;
    audio_play_shoot();
}

/* ---------- Bullet ---------- */

void bullets_init(Bullet bullets[], int count)
{
    int i;
    for (i = 0; i < count; i++) {
        bullets[i].active = false;
    }
}

void bullet_spawn(Game *game, float x, float y, int vy, int vx, BulletOwner owner, int damage)
{
    bullet_spawn_f(game, x, y, (float)vx, (float)vy, owner, damage);
}

void bullet_spawn_f(Game *game, float x, float y, float fvx, float fvy, BulletOwner owner, int damage)
{
    int i;
    for (i = 0; i < MAX_BULLETS; i++) {
        Bullet *b = &game->bullets[i];
        if (!b->active) {
            b->rect.x = x;
            b->rect.y = y;
            /* 子彈大小 ×1.5（原 4×12 → 6×18），player/enemy/boss 通用 */
            b->rect.w = 6;
            b->rect.h = 18;
            b->vy = (int)fvy;
            b->vx = (int)fvx;
            b->fvx = fvx;
            b->fvy = fvy;
            b->damage = damage;
            b->active = true;
            b->owner = owner;
            return;
        }
    }
}

void bullets_update(Game *game)
{
    int i;

    if (game->player.fire_cooldown > 0) {
        game->player.fire_cooldown--;
    }

    for (i = 0; i < MAX_BULLETS; i++) {
        Bullet *b = &game->bullets[i];
        if (!b->active) {
            continue;
        }
        b->rect.y += b->fvy;
        b->rect.x += b->fvx;
        if (b->rect.y + b->rect.h < 0 || b->rect.y > SCREEN_HEIGHT ||
            b->rect.x + b->rect.w < 0 || b->rect.x > SCREEN_WIDTH) {
            b->active = false;
        }
    }
}

/* ---------- Laser（Boss 模式雷射） ---------- */

void lasers_init(Laser lasers[], int count)
{
    int i;
    for (i = 0; i < count; i++) {
        lasers[i].active = false;
    }
}

/* 找一個可用的 Laser 槽位（沒有回傳 NULL） */
static Laser *laser_alloc(Game *game)
{
    int i;
    for (i = 0; i < MAX_LASERS; i++) {
        if (!game->lasers[i].active) {
            return &game->lasers[i];
        }
    }
    return NULL;
}

/* 垂直雷射：y_top 往下貫穿整個畫面
 * follow_boss=true 時，警告階段 X 跟隨 Boss（ANGRY 機翼雷射用） */
void laser_spawn_vertical(Game *game, float x, float y_top, int width,
                          int warn_frames, int fire_frames, int damage,
                          bool follow_boss, float follow_off,
                          int r, int g, int b)
{
    Laser *l = laser_alloc(game);
    if (!l) return;
    l->active = true;
    l->type = LASER_VERTICAL;
    l->x = x;
    l->y_top = y_top;
    l->width = width;
    l->state = 0;
    l->timer = warn_frames;
    l->fire_frames = fire_frames;
    l->damage = damage;
    l->follow_boss = follow_boss;
    l->follow_off = follow_off;
    l->sweep_vx = 0.0f;
    l->r = r; l->g = g; l->b = b;
    l->rect.w = 0;
    l->rect.h = 0;
}

/* 掃射雷射：垂直光束從 y_top=0 開始，發射後以 sweep_vx 水平掃過畫面；
 * sweep_stop != 0 時，光束掃到該 X 座標就停住（不掃出畫面邊緣） */
void laser_spawn_sweep(Game *game, float x, float sweep_vx, int width,
                       int warn_frames, int fire_frames, int damage,
                       float sweep_stop, int r, int g, int b)
{
    Laser *l = laser_alloc(game);
    if (!l) return;
    l->active = true;
    l->type = LASER_SWEEP;
    l->x = x;
    l->y_top = 0.0f;
    l->width = width;
    l->state = 0;
    l->timer = warn_frames;
    l->fire_frames = fire_frames;
    l->damage = damage;
    l->follow_boss = false;
    l->follow_off = 0.0f;
    l->sweep_vx = sweep_vx;
    l->sweep_stop = sweep_stop;
    l->r = r; l->g = g; l->b = b;
    l->rect.w = 0;
    l->rect.h = 0;
}

void lasers_update(Game *game)
{
    int i;
    for (i = 0; i < MAX_LASERS; i++) {
        Laser *l = &game->lasers[i];
        if (!l->active) {
            continue;
        }

        l->timer--;

        if (l->state == 0) {
            /* 警告階段：機翼雷射跟隨 Boss 移動 */
            if (l->follow_boss && game->boss.active) {
                l->x = game->boss.rect.x + game->boss.rect.w / 2.0f + l->follow_off;
            }
            if (l->timer <= 0) {
                /* 進入發射階段 */
                l->state = 1;
                l->timer = l->fire_frames;
            }
        } else {
            /* 發射階段：掃射雷射水平移動（有停止點時掃到就停住） */
            if (l->type == LASER_SWEEP) {
                float nx = l->x + l->sweep_vx;
                if (l->sweep_stop != 0.0f) {
                    if (l->sweep_vx > 0.0f && nx >= l->sweep_stop) {
                        nx = l->sweep_stop;
                    } else if (l->sweep_vx < 0.0f && nx <= l->sweep_stop) {
                        nx = l->sweep_stop;
                    }
                }
                l->x = nx;
                if (l->x < -40.0f || l->x > (float)SCREEN_WIDTH + 40.0f) {
                    l->active = false;
                    continue;
                }
            }
            if (l->timer <= 0) {
                l->active = false;
                continue;
            }
        }

        /* 更新碰撞範圍（僅發射階段） */
        if (l->state == 1) {
            l->rect.x = l->x - l->width / 2.0f;
            l->rect.y = l->y_top;
            l->rect.w = l->width;
            l->rect.h = SCREEN_HEIGHT - (int)l->y_top;
        }
    }
}

/* ---------- Enemy ---------- */

void enemies_init(Enemy enemies[], int count)
{
    int i;
    for (i = 0; i < count; i++) {
        enemies[i].active = false;
    }
}

/* 通用小怪生成：hp 決定血量（一般小兵 20、神怒干擾小怪 10）。
 * 種類分布：15% 重型（只有一般關卡的小怪會出，神怒召喚的不會）、
 *           25% 快速、60% 基本 */
void enemy_spawn_ex(Game *game, int hp)
{
    int i;
    for (i = 0; i < MAX_ENEMIES; i++) {
        Enemy *e = &game->enemies[i];
        if (!e->active) {
            int roll = rand() % 100;

            e->active = true;
            e->shoot_timer = 30 + rand() % 60;  /* 錯開射擊時間 */

            if (roll < 15 && hp >= ENEMY_HP) {
                /* 重型：體型大、速度慢、血量 2 倍、分數高、下墜時左右搖擺 */
                e->type = ENEMY_TYPE_TANK;
                e->rect.w = 56;
                e->rect.h = 56;
                e->speed = 1 + rand() % 2;   /* 1~2：慢 */
                e->hp = hp * 2;
                e->score_value = 250;
            } else if (roll < 40) {
                /* 快速款：瘦長、速度快 */
                e->type = ENEMY_TYPE_FAST;
                e->rect.w = 48;
                e->rect.h = 48;
                e->speed = ENEMY_SPEED_MAX + 2;
                e->hp = hp;
                e->score_value = 150;
            } else {
                /* 基本款 */
                e->type = ENEMY_TYPE_BASIC;
                e->rect.w = 48;
                e->rect.h = 48;
                e->speed = ENEMY_SPEED_MIN + rand() % (ENEMY_SPEED_MAX - ENEMY_SPEED_MIN + 1);
                e->hp = hp;
                e->score_value = 100;
            }
            e->max_hp = e->hp;
            e->rect.x = rand() % (SCREEN_WIDTH - e->rect.w);
            e->rect.y = -e->rect.h;
            return;
        }
    }
}

void enemy_spawn(Game *game)
{
    enemy_spawn_ex(game, ENEMY_HP);
}

/* 神怒模式召喚的干擾小怪：血量低（1 級火力 1 下打死）但會射擊、
 * 逼迫玩家閃避，打亂玩家走位 */
void enemy_spawn_minion(Game *game)
{
    enemy_spawn_ex(game, MINION_HP);
}

void enemies_update(Game *game)
{
    int i;
    for (i = 0; i < MAX_ENEMIES; i++) {
        Enemy *e = &game->enemies[i];
        if (!e->active) {
            continue;
        }
        e->rect.y += e->speed;

        /* 重型飛船下墜時左右搖擺（正弦波，不需要額外狀態） */
        if (e->type == ENEMY_TYPE_TANK) {
            e->rect.x += 1.2f * sinf(e->rect.y * 0.04f);
            if (e->rect.x < 0) {
                e->rect.x = 0;
            }
            if (e->rect.x > SCREEN_WIDTH - e->rect.w) {
                e->rect.x = (float)(SCREEN_WIDTH - e->rect.w);
            }
        }

        /* 敵機反擊：在畫面上時射擊 */
        if (e->rect.y > 0 && e->rect.y < SCREEN_HEIGHT - 100) {
            e->shoot_timer--;
            if (e->shoot_timer <= 0) {
                e->shoot_timer = ENEMY_SHOOT_INTERVAL + rand() % 30;
                /* 朝玩家方向射擊 */
                float dx = (game->player.rect.x + game->player.rect.w / 2.0f)
                         - (e->rect.x + e->rect.w / 2.0f);
                float dy = (game->player.rect.y + game->player.rect.h / 2.0f)
                         - (e->rect.y + e->rect.h / 2.0f);
                float dist = sqrtf(dx * dx + dy * dy);
                if (dist < 1.0f) dist = 1.0f;
                float speed = 5.0f;
                int vx = (int)((dx / dist) * speed);
                int vy = (int)((dy / dist) * speed);
                if (vy < 1) vy = 1;  /* 至少往下 */
                bullet_spawn(game,
                             e->rect.x + e->rect.w / 2.0f - 2,
                             e->rect.y + e->rect.h,
                             vy, vx, BULLET_OWNER_ENEMY, ENEMY_BULLET_DAMAGE);
            }
        }

        if (e->rect.y > SCREEN_HEIGHT) {
            e->active = false;
        }
    }
}

/* ---------- Explosion ---------- */

void explosions_init(Explosion explosions[], int count)
{
    int i;
    for (i = 0; i < count; i++) {
        explosions[i].active = false;
    }
}

/* 指定尺寸的爆炸（給 Boss 擊殺特效的大爆炸用） */
void explosion_spawn_ex(Game *game, float x, float y, int w, int h)
{
    int i;
    for (i = 0; i < MAX_EXPLOSIONS; i++) {
        Explosion *ex = &game->explosions[i];
        if (!ex->active) {
            ex->rect.w = w;
            ex->rect.h = h;
            ex->rect.x = x - w / 2.0f;
            ex->rect.y = y - h / 2.0f;
            ex->frame = 0;
            ex->max_frame = 8;
            ex->timer = 0;
            ex->active = true;
            return;
        }
    }
}

void explosion_spawn(Game *game, float x, float y)
{
    explosion_spawn_ex(game, x, y, 64, 64);
}

void explosions_update(Game *game)
{
    int i;
    for (i = 0; i < MAX_EXPLOSIONS; i++) {
        Explosion *ex = &game->explosions[i];
        if (!ex->active) {
            continue;
        }
        ex->timer++;
        if (ex->timer >= 6) {
            ex->timer = 0;
            ex->frame++;
            if (ex->frame >= ex->max_frame) {
                ex->active = false;
            }
        }
    }
}

/* ---------- Boss 擊殺多段爆炸特效 ----------
 * 共 3 波，每波間隔 15 幀（0.25 秒），由 boss_fx_update 每幀推進：
 *   第 1 波：6 朵環繞爆炸（半徑 45）＋ 畫面震動
 *   第 2 波：8 朵更大範圍環繞（半徑 80，角度錯開半格）＋ 震動
 *   第 3 波：中央巨大爆炸（160×160）＋ 4 朵中型補刀 ＋ 最大震動
 */
#define BOSS_FX_WAVE_GAP 15   /* 波與波之間的間隔幀數 */
#define BOSS_FX_WAVES    3    /* 總波數 */

/* 在指定半徑的圓環上生成 count 朵爆炸（angle_offset 讓相鄰波次錯開角度） */
static void boss_fx_ring(Game *game, float cx, float cy, int count,
                         float radius, float angle_offset)
{
    int i;
    for (i = 0; i < count; i++) {
        float ang = 2.0f * 3.14159265f * i / count + angle_offset;
        explosion_spawn(game,
                        cx + radius * cosf(ang),
                        cy + radius * sinf(ang));
    }
}

void boss_fx_start(Game *game, float cx, float cy)
{
    game->boss_fx_wave = 1;
    game->boss_fx_timer = 0;   /* 第 1 波立即播放 */
    game->boss_fx_cx = cx;
    game->boss_fx_cy = cy;
}

void boss_fx_update(Game *game)
{
    if (game->boss_fx_wave <= 0) {
        return;
    }

    /* 還沒到下一波的時間 */
    if (game->boss_fx_timer > 0) {
        game->boss_fx_timer--;
        return;
    }

    switch (game->boss_fx_wave) {
        case 1:
            boss_fx_ring(game, game->boss_fx_cx, game->boss_fx_cy, 6, 45.0f, 0.0f);
            game->shake_timer = 18;
            game->shake_magnitude = 8;
            break;
        case 2:
            boss_fx_ring(game, game->boss_fx_cx, game->boss_fx_cy, 8, 80.0f,
                         3.14159265f / 8.0f);
            game->shake_timer = 14;
            game->shake_magnitude = 6;
            break;
        case 3:
            explosion_spawn_ex(game, game->boss_fx_cx, game->boss_fx_cy, 160, 160);
            boss_fx_ring(game, game->boss_fx_cx, game->boss_fx_cy, 4, 60.0f,
                         3.14159265f / 4.0f);
            game->shake_timer = 24;
            game->shake_magnitude = 12;
            break;
        default:
            break;
    }

    audio_play_explosion();

    game->boss_fx_wave++;
    if (game->boss_fx_wave > BOSS_FX_WAVES) {
        game->boss_fx_wave = 0;   /* 全部播完 */
        return;
    }
    game->boss_fx_timer = BOSS_FX_WAVE_GAP;
}

/* ---------- PowerUp ---------- */

void powerups_init(PowerUp powerups[], int count)
{
    int i;
    for (i = 0; i < count; i++) {
        powerups[i].active = false;
    }
}

void powerup_spawn(Game *game, float x, float y)
{
    int i;
    for (i = 0; i < MAX_POWERUPS; i++) {
        PowerUp *p = &game->powerups[i];
        if (!p->active) {
            p->rect.w = 31;   /* 24 * 1.3 ≈ 31：道具放大 1.3 倍 */
            p->rect.h = 31;
            p->rect.x = x;
            p->rect.y = y;
            p->vy = POWERUP_FALL_SPEED;
            p->active = true;
            /* 動態道具機率：
             * - 火力道具：(40 - (fire_level-1)*5)%，火力滿等(5)時不出現
             * - 回血道具：(20 + (100-hp)*0.3)%，HP 越低機率越高
             * - 炸彈和無敵：剩餘機率平均分配
             */
            /* 火力道具機率：1級40%、2級35%、3級30%、4級25%；滿等(5級)不出現 */
            int fire_prob;
            if (game->fire_level >= MAX_FIRE_LEVEL) {
                fire_prob = 0;  /* 火力滿等時完全不出現火力道具 */
            } else {
                fire_prob = 40 - (game->fire_level - 1) * 5;
            }
            
            int heal_prob = 20 + (int)((100 - game->player.hp) * 0.3);
            if (heal_prob > 80) heal_prob = 80;  /* 上限 80% */
            
            int remaining = 100 - fire_prob - heal_prob;
            if (remaining < 0) remaining = 0;
            int bomb_prob = remaining / 2;
            int invincible_prob = remaining - bomb_prob;
            
            int r = rand() % 100;
            if (r < fire_prob) {
                p->type = POWERUP_FIRE;
            } else if (r < fire_prob + heal_prob) {
                p->type = POWERUP_HEAL;
            } else if (r < fire_prob + heal_prob + bomb_prob) {
                p->type = POWERUP_BOMB;
            } else {
                p->type = POWERUP_INVINCIBLE;
            }
            return;
        }
    }
}

void powerups_update(Game *game)
{
    int i;
    for (i = 0; i < MAX_POWERUPS; i++) {
        PowerUp *p = &game->powerups[i];
        if (!p->active) {
            continue;
        }
        p->rect.y += p->vy;
        if (p->rect.y > SCREEN_HEIGHT) {
            p->active = false;
        }
    }
}

void powerup_apply(Game *game, PowerUpType type)
{
    switch (type) {
        case POWERUP_FIRE:
            if (game->fire_level < MAX_FIRE_LEVEL) {
                game->fire_level++;
            }
            break;
        case POWERUP_BOMB:
            /* 清除畫面上所有敵機 + 敵方子彈 */
            {
                int i;
                for (i = 0; i < MAX_ENEMIES; i++) {
                    if (game->enemies[i].active) {
                        explosion_spawn(game,
                                        game->enemies[i].rect.x,
                                        game->enemies[i].rect.y);
                        game->player.score += game->enemies[i].score_value;
                        game->enemies[i].active = false;
                        /* 炸彈擊殺也給掉落機會（與子彈擊殺一致，30%） */
                        if (rand() % 100 < POWERUP_DROP_CHANCE) {
                            powerup_spawn(game,
                                          game->enemies[i].rect.x + game->enemies[i].rect.w / 2.0f - 15,
                                          game->enemies[i].rect.y + game->enemies[i].rect.h / 2.0f - 15);
                        }
                    }
                }
                for (i = 0; i < MAX_BULLETS; i++) {
                    if (game->bullets[i].active &&
                        game->bullets[i].owner == BULLET_OWNER_ENEMY) {
                        game->bullets[i].active = false;
                    }
                }
                game->bomb_flash = 15;  /* 閃爍 15 幀 */
                audio_play_explosion();
            }
            break;
        case POWERUP_INVINCIBLE:
            game->invincible_timer = INVINCIBLE_DURATION;
            break;
        case POWERUP_HEAL:
            /* 回血 25 點（不超過上限） */
            game->player.hp += 25;
            if (game->player.hp > PLAYER_MAX_HP) {
                game->player.hp = PLAYER_MAX_HP;
            }
            break;
    }
    audio_play_powerup();
}

/* ---------- Star ---------- */

void stars_init(Star stars[], int count)
{
    int i;
    for (i = 0; i < count; i++) {
        stars[i].x = (float)(rand() % SCREEN_WIDTH);
        stars[i].y = (float)(rand() % SCREEN_HEIGHT);
        stars[i].speed = 0.5f + (float)(rand() % 3) * 0.8f;  /* 視差 */
        stars[i].brightness = 100 + rand() % 156;
        stars[i].size = 1 + rand() % 3;
    }
}

void stars_update(Game *game)
{
    int i;
    for (i = 0; i < MAX_STARS; i++) {
        Star *s = &game->stars[i];
        s->y += s->speed;
        if (s->y > SCREEN_HEIGHT) {
            s->y = 0;
            s->x = (float)(rand() % SCREEN_WIDTH);
        }
    }
}

/* ---------- Boss ---------- */

void boss_spawn(Game *game)
{
    int size_mult, hp_mult;

    if (game->boss.active) {
        return;  /* 已有 Boss 在場 */
    }

    /* 根據 Boss 模式取得倍率 */
    switch (game->boss_mode) {
        case BOSS_MODE_ANGRY:
            size_mult = BOSS_MODE_ANGRY_SIZE_MULT;
            hp_mult = BOSS_MODE_ANGRY_HP_MULT;
            break;
        case BOSS_MODE_ENRAGED:
            size_mult = BOSS_MODE_ENRAGED_SIZE_MULT;
            hp_mult = BOSS_MODE_ENRAGED_HP_MULT;
            break;
        case BOSS_MODE_GOD_ANGER:
            size_mult = BOSS_MODE_GOD_SIZE_MULT;
            hp_mult = BOSS_MODE_GOD_HP_MULT;
            break;
        case BOSS_MODE_NORMAL:
        default:
            size_mult = BOSS_MODE_NORMAL_SIZE_MULT;
            hp_mult = BOSS_MODE_NORMAL_HP_MULT;
            break;
    }

    /* 基礎尺寸 160x120，依模式縮放（整數運算：基準 10） */
    game->boss.rect.w = (160 * size_mult) / 10;
    game->boss.rect.h = (120 * size_mult) / 10;
    game->boss.rect.x = (SCREEN_WIDTH - game->boss.rect.w) / 2;
    game->boss.rect.y = -game->boss.rect.h;  /* 從上方進入 */
    /* Boss 血量隨關卡翻倍成長 × 模式倍率 */
    game->boss.max_hp = (BOSS_HP << (game->stage - 1)) * hp_mult;
    game->boss.hp = game->boss.max_hp;
    game->boss.active = true;
    game->boss.move_dir = 1;
    game->boss.shoot_timer = 60;
    game->boss.entering = true;
    game->boss.entry_timer = 0;
    game->boss.attack_timer = 90;    /* 特殊攻擊首次倒數 */
    game->boss.attack_phase = 3;     /* 設為 3：首次更新時進階段 0（掃射雷射） */
    game->boss.phase_timer = 0;      /* 0 = 立即進入下一階段 */
    game->boss.phase_sub = 0;
    game->boss.spiral_angle = 0.0f;
    game->boss.spiral_timer = 0;

    /* Boss 來臨時清除畫面上所有小怪（Boss 存在期間不再生成小怪，
     * 讓玩家專注打 Boss；Boss 被擊殺後小怪會重新出現） */
    {
        int i;
        for (i = 0; i < MAX_ENEMIES; i++) {
            game->enemies[i].active = false;
        }
    }
}

/* 依 Boss 模式取得攻擊力：普通 25、憤怒 30、激怒 35、神怒 40
 * 每個關卡的 Boss 都套用同一模式數值 */
int boss_mode_attack(BossMode mode)
{
    switch (mode) {
        case BOSS_MODE_ANGRY:
            return BOSS_MODE_ANGRY_ATK;
        case BOSS_MODE_ENRAGED:
            return BOSS_MODE_ENRAGED_ATK;
        case BOSS_MODE_GOD_ANGER:
            return BOSS_MODE_GOD_ANGER_ATK;
        case BOSS_MODE_NORMAL:
        default:
            return BOSS_MODE_NORMAL_ATK;
    }
}

void boss_update(Game *game)
{
    Boss *b = &game->boss;
    int spd_mult;
    int move_speed;
    int atk_damage;

    if (!b->active) {
        return;
    }

    /* 根據 Boss 模式取得移動速度倍率和攻擊力 */
    switch (game->boss_mode) {
        case BOSS_MODE_ANGRY:
            spd_mult = BOSS_MODE_ANGRY_SPD_MULT;
            break;
        case BOSS_MODE_ENRAGED:
            spd_mult = BOSS_MODE_ENRAGED_SPD_MULT;
            break;
        case BOSS_MODE_GOD_ANGER:
            spd_mult = BOSS_MODE_GOD_SPD_MULT;
            break;
        case BOSS_MODE_NORMAL:
        default:
            spd_mult = BOSS_MODE_NORMAL_SPD_MULT;
            break;
    }
    atk_damage = boss_mode_attack(game->boss_mode);
    move_speed = (BOSS_MOVE_SPEED * spd_mult) / 10;
    if (move_speed < 1) move_speed = 1;

    /* 入場：從上方移到 y=70（避開畫面上方的 Boss 血條） */
    if (b->entering) {
        b->rect.y += 2;
        if (b->rect.y >= 70) {
            b->rect.y = 70;
            b->entering = false;
        }
        return;
    }

    /* 左右移動 */
    b->rect.x += b->move_dir * move_speed;
    if (b->rect.x <= 0) {
        b->rect.x = 0;
        b->move_dir = 1;
    }
    if (b->rect.x + b->rect.w >= SCREEN_WIDTH) {
        b->rect.x = SCREEN_WIDTH - b->rect.w;
        b->move_dir = -1;
    }

    /* 射擊：依 Boss 模式使用不同攻擊方式 */
    switch (game->boss_mode) {
        case BOSS_MODE_NORMAL:
            /* 普通模式：原有三方向瞄準彈（不變） */
            b->shoot_timer--;
            if (b->shoot_timer <= 0) {
                b->shoot_timer = BOSS_SHOOT_INTERVAL + rand() % 20;
                {
                    float cx = b->rect.x + b->rect.w / 2.0f;
                    float cy = b->rect.y + b->rect.h;

                    /* Boss 發射三方向彈幕 */
                    float dx = (game->player.rect.x + game->player.rect.w / 2.0f) - cx;
                    float dy = (game->player.rect.y + game->player.rect.h / 2.0f) - cy;
                    float dist = sqrtf(dx * dx + dy * dy);
                    if (dist < 1.0f) dist = 1.0f;
                    float speed = 4.0f;
                    int vx = (int)((dx / dist) * speed);
                    int vy = (int)((dy / dist) * speed);
                    if (vy < 1) vy = 1;

                    bullet_spawn(game, cx - 2, cy, vy, vx, BULLET_OWNER_ENEMY, atk_damage);
                    /* 左右散射 */
                    bullet_spawn(game, cx - 20, cy, vy, vx - 2, BULLET_OWNER_ENEMY, atk_damage);
                    bullet_spawn(game, cx + 16, cy, vy, vx + 2, BULLET_OWNER_ENEMY, atk_damage);
                }
            }
            break;

        case BOSS_MODE_ANGRY:
            /* 憤怒模式：三方向瞄準彈 + 左右機翼垂直雷射 */
            b->shoot_timer--;
            if (b->shoot_timer <= 0) {
                b->shoot_timer = BOSS_SHOOT_INTERVAL + rand() % 20;
                {
                    float cx = b->rect.x + b->rect.w / 2.0f;
                    float cy = b->rect.y + b->rect.h;

                    float dx = (game->player.rect.x + game->player.rect.w / 2.0f) - cx;
                    float dy = (game->player.rect.y + game->player.rect.h / 2.0f) - cy;
                    float dist = sqrtf(dx * dx + dy * dy);
                    if (dist < 1.0f) dist = 1.0f;
                    float speed = 4.0f;
                    int vx = (int)((dx / dist) * speed);
                    int vy = (int)((dy / dist) * speed);
                    if (vy < 1) vy = 1;

                    bullet_spawn(game, cx - 2, cy, vy, vx, BULLET_OWNER_ENEMY, atk_damage);
                    bullet_spawn(game, cx - 20, cy, vy, vx - 2, BULLET_OWNER_ENEMY, atk_damage);
                    bullet_spawn(game, cx + 16, cy, vy, vx + 2, BULLET_OWNER_ENEMY, atk_damage);
                }
            }
            /* 機翼雷射：週期性從左右機翼發射（警告 0.75 秒 → 發射） */
            b->attack_timer--;
            if (b->attack_timer <= 0) {
                b->attack_timer = 150 + rand() % 60;
                {
                    float cx = b->rect.x + b->rect.w / 2.0f;
                    float wing_off = b->rect.w * 0.35f;  /* 機翼位置：中心 ±35% 寬度 */
                    float y_top = b->rect.y + b->rect.h;
                    laser_spawn_vertical(game, cx - wing_off, y_top, 16,
                                         45, 35, atk_damage,
                                         true, -wing_off, 255, 60, 60);
                    laser_spawn_vertical(game, cx + wing_off, y_top, 16,
                                         45, 35, atk_damage,
                                         true, wing_off, 255, 60, 60);
                }
            }
            break;

        case BOSS_MODE_ENRAGED:
            /* 激怒模式：旋轉螺旋彈幕（雙向螺旋 + 週期性環形爆射） */
            b->spiral_timer--;
            if (b->spiral_timer <= 0) {
                b->spiral_timer = 6;
                b->spiral_angle += 0.42f;
                if (b->spiral_angle > 6.2831853f) {
                    b->spiral_angle -= 6.2831853f;
                }
                {
                    float cx = b->rect.x + b->rect.w / 2.0f;
                    float cy = b->rect.y + b->rect.h * 0.7f;
                    float spd = 3.4f;
                    /* 雙向螺旋：同一角度發射兩顆（正反方向） */
                    bullet_spawn_f(game, cx - 3, cy - 3,
                                   cosf(b->spiral_angle) * spd,
                                   sinf(b->spiral_angle) * spd,
                                   BULLET_OWNER_ENEMY, atk_damage);
                    bullet_spawn_f(game, cx - 3, cy - 3,
                                   -cosf(b->spiral_angle) * spd,
                                   -sinf(b->spiral_angle) * spd,
                                   BULLET_OWNER_ENEMY, atk_damage);
                }
            }
            /* 週期性 12 發環形爆射 */
            b->attack_timer--;
            if (b->attack_timer <= 0) {
                b->attack_timer = 200 + rand() % 60;
                {
                    float cx = b->rect.x + b->rect.w / 2.0f;
                    float cy = b->rect.y + b->rect.h * 0.7f;
                    int k;
                    for (k = 0; k < 12; k++) {
                        float ang = 6.2831853f * k / 12.0f + b->spiral_angle;
                        bullet_spawn_f(game, cx - 3, cy - 3,
                                       cosf(ang) * 3.0f, sinf(ang) * 3.0f,
                                       BULLET_OWNER_ENEMY, atk_damage);
                    }
                }
            }
            break;

        case BOSS_MODE_GOD_ANGER:
            /* 神怒模式：四階段攻擊循環
             * 階段 0（5 秒）：掃射雷射 + 普通模式瞄準彈
             *   警告線鎖定玩家「警告開始當下」的位置，光束發射後
             *   朝玩家所在的那一側掃去，掃到該側邊緣前 60px 就停住
             * 階段 1（4 秒）：環形爆射彈幕
             * 階段 2（5 秒）：召喚低血量干擾小怪 + 快慢節奏彈幕
             *   （密集小彈 2 秒 → 停頓 0.5 秒 → 大波扇形彈）
             * 階段 3（3 秒）：暴走（隨機：中速下壓再飛回 / 橫向衝撞） */
            b->phase_timer--;
            if (b->phase_timer <= 0) {
                b->attack_phase = (b->attack_phase + 1) % 4;
                b->phase_sub = 0;
                switch (b->attack_phase) {
                    case 0: {
                        b->phase_timer = 300;   /* 5 秒 */
                        b->shoot_timer = 30;    /* 階段開始後快速發射第一輪 */
                        /* 掃射雷射：警告線鎖定玩家目前位置，
                         * 發射後掃向玩家那一側，停在邊緣前 60px */
                        {
                            float px = game->player.rect.x + game->player.rect.w / 2.0f;
                            float stop, sweep_vx;
                            if (px >= (float)SCREEN_WIDTH / 2.0f) {
                                sweep_vx = 2.5f;                        /* 向右掃 */
                                stop = (float)SCREEN_WIDTH - 60.0f;     /* 右緣前 60px */
                            } else {
                                sweep_vx = -2.5f;                       /* 向左掃 */
                                stop = 60.0f;                           /* 左緣前 60px */
                            }
                            /* 雷射傷害＝神怒模式攻擊力（40） */
                            laser_spawn_sweep(game, px, sweep_vx, 18,
                                              45, 255, BOSS_MODE_GOD_ANGER_ATK, stop,
                                              255, 255, 255);
                        }
                        break;
                    }
                    case 1:
                        b->phase_timer = 240;   /* 4 秒 */
                        b->attack_timer = 30;   /* 第一發環射稍延遲 */
                        break;
                    case 2:
                        b->phase_timer = 300;   /* 5 秒 */
                        b->shoot_timer = 60;    /* 第一波小怪 */
                        b->attack_timer = 120;  /* 密集小彈階段 2 秒 */
                        break;
                    case 3:
                        b->phase_timer = 180;   /* 3 秒 */
                        b->attack_timer = 20;
                        /* 隨機暴走方式：0=下壓飛回、1=橫向衝撞 */
                        b->phase_sub = rand() % 2;
                        break;
                }
            }

            switch (b->attack_phase) {
                case 0: {
                    /* 階段 0：一般模式三方向瞄準彈（與普通模式相同） */
                    b->shoot_timer--;
                    if (b->shoot_timer <= 0) {
                        b->shoot_timer = BOSS_SHOOT_INTERVAL + rand() % 20;
                        {
                            float cx = b->rect.x + b->rect.w / 2.0f;
                            float cy = b->rect.y + b->rect.h;
                            float dx = (game->player.rect.x + game->player.rect.w / 2.0f) - cx;
                            float dy = (game->player.rect.y + game->player.rect.h / 2.0f) - cy;
                            float dist = sqrtf(dx * dx + dy * dy);
                            float vx, vy;
                            if (dist < 1.0f) dist = 1.0f;
                            vx = (dx / dist) * 4.0f;
                            vy = (dy / dist) * 4.0f;
                            if (vy < 1.0f) vy = 1.0f;
                            bullet_spawn_f(game, cx - 3, cy - 3, vx, vy,
                                           BULLET_OWNER_ENEMY, atk_damage);
                            bullet_spawn_f(game, cx - 3, cy - 3, vx - 2.0f, vy,
                                           BULLET_OWNER_ENEMY, atk_damage);
                            bullet_spawn_f(game, cx - 3, cy - 3, vx + 2.0f, vy,
                                           BULLET_OWNER_ENEMY, atk_damage);
                        }
                    }
                    break;
                }
                case 1: {
                    /* 階段 1：環形爆射（14 發全向，每 80 幀一波） */
                    b->attack_timer--;
                    if (b->attack_timer <= 0) {
                        b->attack_timer = 80;
                        {
                            float cx = b->rect.x + b->rect.w / 2.0f;
                            float cy = b->rect.y + b->rect.h * 0.7f;
                            int k;
                            for (k = 0; k < 14; k++) {
                                float ang = 6.2831853f * k / 14.0f + b->spiral_angle;
                                bullet_spawn_f(game, cx - 3, cy - 3,
                                               cosf(ang) * 3.0f, sinf(ang) * 3.0f,
                                               BULLET_OWNER_ENEMY, atk_damage);
                            }
                            b->spiral_angle += 0.22f;  /* 下一波錯開角度 */
                            if (b->spiral_angle > 6.2831853f) {
                                b->spiral_angle -= 6.2831853f;
                            }
                        }
                    }
                    break;
                }
                case 2: {
                    /* 階段 2：定時召喚干擾小怪（1～2 隻，血量低） */
                    b->shoot_timer--;
                    if (b->shoot_timer <= 0) {
                        b->shoot_timer = 150 + rand() % 60;
                        enemy_spawn_minion(game);
                        if (rand() % 2 == 0) {
                            enemy_spawn_minion(game);  /* 偶爾一次召兩隻 */
                        }
                    }
                    /* 快慢節奏：密集小彈 → 停頓半秒 → 大波扇形 */
                    b->attack_timer--;
                    if (b->phase_sub == 0) {
                        /* 密集小彈：每 14 幀 3 發瞄準小彈（已降頻＋加寬間距，留出閃躲縫隙） */
                        if (b->attack_timer % 14 == 0) {
                            float cx = b->rect.x + b->rect.w / 2.0f;
                            float cy = b->rect.y + b->rect.h;
                            float dx = (game->player.rect.x + game->player.rect.w / 2.0f) - cx;
                            float dy = (game->player.rect.y + game->player.rect.h / 2.0f) - cy;
                            float dist = sqrtf(dx * dx + dy * dy);
                            float vx, vy;
                            if (dist < 1.0f) dist = 1.0f;
                            vx = (dx / dist) * 3.5f;
                            vy = (dy / dist) * 3.5f;
                            if (vy < 1.0f) vy = 1.0f;
                            bullet_spawn_f(game, cx - 3, cy - 3, vx, vy,
                                           BULLET_OWNER_ENEMY, atk_damage);
                            bullet_spawn_f(game, cx - 3, cy - 3, vx - 3.5f, vy,
                                           BULLET_OWNER_ENEMY, atk_damage);
                            bullet_spawn_f(game, cx - 3, cy - 3, vx + 3.5f, vy,
                                           BULLET_OWNER_ENEMY, atk_damage);
                        }
                        if (b->attack_timer <= 0) {
                            b->phase_sub = 1;      /* 進入停頓 */
                            b->attack_timer = 30;  /* 0.5 秒 */
                        }
                    } else {
                        if (b->attack_timer <= 0) {
                            /* 大波扇形：11 發 ±75°（減少數量，加大相鄰縫隙） */
                            float cx = b->rect.x + b->rect.w / 2.0f;
                            float cy = b->rect.y + b->rect.h;
                            int k;
                            for (k = 0; k < 11; k++) {
                                float ang = -1.31f + (2.62f * k) / 10.0f;
                                bullet_spawn_f(game, cx - 3, cy - 3,
                                               sinf(ang) * 3.5f, cosf(ang) * 3.5f,
                                               BULLET_OWNER_ENEMY, atk_damage);
                            }
                            b->phase_sub = 0;
                            b->attack_timer = 120;  /* 回到密集階段 */
                        }
                    }
                    break;
                }
                case 3: {
                    /* 階段 3：暴走（phase_sub：0=下壓中、1=橫向衝撞、2=飛回中） */
                    if (b->phase_sub == 0) {
                        /* 下壓：中等速度（3px/幀）衝到 y=340 */
                        b->rect.y += 3;
                        if (b->rect.y >= 340) {
                            b->rect.y = 340;
                            b->phase_sub = 2;  /* 開始飛回 */
                        }
                        /* 下壓途中偶爾發射瞄準彈（已降密度＋散開，留出閃躲縫隙） */
                        b->attack_timer--;
                        if (b->attack_timer <= 0) {
                            b->attack_timer = 32;   /* 發射間隔 20→32 幀，降低密度 */
                            {
                                float cx = b->rect.x + b->rect.w / 2.0f;
                                float cy = b->rect.y + b->rect.h;
                                float dx = (game->player.rect.x + game->player.rect.w / 2.0f) - cx;
                                float dy = (game->player.rect.y + game->player.rect.h / 2.0f) - cy;
                                /* 瞄準方向加隨機散開角（±0.30 弧度），不再是死鎖玩家的彈牆 */
                                float ang = atan2f(dy, dx)
                                          + (((float)(rand() % 1000) / 1000.0f) - 0.5f) * 0.60f;
                                bullet_spawn_f(game, cx - 3, cy - 3,
                                               cosf(ang) * 3.2f, sinf(ang) * 3.2f,
                                               BULLET_OWNER_ENEMY, atk_damage);
                            }
                        }
                    } else if (b->phase_sub == 2) {
                        /* 飛回：以同樣速度回到 y=70 */
                        b->rect.y -= 3;
                        if (b->rect.y <= 70) b->rect.y = 70;
                    } else {
                        /* 橫向衝撞：加速左右移動並持續發射瞄準彈 */
                        b->rect.x += b->move_dir * 4;
                        if (b->rect.x <= 0) {
                            b->rect.x = 0;
                            b->move_dir = 1;
                        }
                        if (b->rect.x + b->rect.w >= SCREEN_WIDTH) {
                            b->rect.x = SCREEN_WIDTH - b->rect.w;
                            b->move_dir = -1;
                        }
                        b->attack_timer--;
                        if (b->attack_timer <= 0) {
                            b->attack_timer = 28;   /* 發射間隔 15→28 幀，降低密度 */
                            {
                                float cx = b->rect.x + b->rect.w / 2.0f;
                                float cy = b->rect.y + b->rect.h;
                                float dx = (game->player.rect.x + game->player.rect.w / 2.0f) - cx;
                                float dy = (game->player.rect.y + game->player.rect.h / 2.0f) - cy;
                                /* 瞄準方向加隨機散開角（±0.30 弧度），不再是死鎖玩家的彈牆 */
                                float ang = atan2f(dy, dx)
                                          + (((float)(rand() % 1000) / 1000.0f) - 0.5f) * 0.60f;
                                bullet_spawn_f(game, cx - 3, cy - 3,
                                               cosf(ang) * 3.2f, sinf(ang) * 3.2f,
                                               BULLET_OWNER_ENEMY, atk_damage);
                            }
                        }
                    }
                    break;
                }
                default:
                    break;
            }
            break;

        default:
            break;
    }
}
