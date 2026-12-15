#include <stdlib.h>
#include "game.h"

/* =========================
 * 物件設計（feature/object-design 分支）
 * 負責：Player / Bullet / Enemy / Explosion 的
 *       初始化、生成與基本更新（不含複雜規則）
 * ========================= */

/* ---------- Player ---------- */

void player_init(Player *player)
{
    player->rect.w = 32;
    player->rect.h = 32;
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

    /* 限制在視窗範圍內 */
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

    bullet_spawn(game,
                 game->player.rect.x + game->player.rect.w / 2.0f - 2,
                 game->player.rect.y,
                 -BULLET_SPEED,
                 BULLET_OWNER_PLAYER);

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

void bullet_spawn(Game *game, float x, float y, int vy, BulletOwner owner)
{
    int i;
    for (i = 0; i < MAX_BULLETS; i++) {
        Bullet *b = &game->bullets[i];
        if (!b->active) {
            b->rect.x = x;
            b->rect.y = y;
            b->rect.w = 4;
            b->rect.h = 12;
            b->vy = vy;
            b->damage = 1;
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
        b->rect.y += b->vy;
        if (b->rect.y + b->rect.h < 0 || b->rect.y > SCREEN_HEIGHT) {
            b->active = false;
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

void enemy_spawn(Game *game)
{
    int i;
    for (i = 0; i < MAX_ENEMIES; i++) {
        Enemy *e = &game->enemies[i];
        if (!e->active) {
            int w = 28;
            int h = 28;

            e->rect.w = w;
            e->rect.h = h;
            e->rect.x = rand() % (SCREEN_WIDTH - w);
            e->rect.y = -h;
            e->hp = 1;
            e->active = true;

            /* 25% 機率出現快速敵機 */
            if (rand() % 4 == 0) {
                e->type = ENEMY_TYPE_FAST;
                e->speed = ENEMY_SPEED_MAX + 2;
                e->score_value = 150;
            } else {
                e->type = ENEMY_TYPE_BASIC;
                e->speed = ENEMY_SPEED_MIN + rand() % (ENEMY_SPEED_MAX - ENEMY_SPEED_MIN + 1);
                e->score_value = 100;
            }
            return;
        }
    }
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

void explosion_spawn(Game *game, float x, float y)
{
    int i;
    for (i = 0; i < MAX_EXPLOSIONS; i++) {
        Explosion *ex = &game->explosions[i];
        if (!ex->active) {
            ex->rect.w = 32;
            ex->rect.h = 32;
            ex->rect.x = x - ex->rect.w / 2.0f;
            ex->rect.y = y - ex->rect.h / 2.0f;
            ex->frame = 0;
            ex->max_frame = 8;
            ex->timer = 0;
            ex->active = true;
            return;
        }
    }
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
        if (ex->timer >= 6) { /* 每 6 幀推進一格動畫 */
            ex->timer = 0;
            ex->frame++;
            if (ex->frame >= ex->max_frame) {
                ex->active = false;
            }
        }
    }
}