#include <string.h>
#include <SDL.h>
#include "game.h"

/* =========================
 * 遊戲邏輯（feature/game-logic 分支）
 * 負責：輸入、碰撞、計分、狀態切換、重置
 * ========================= */

bool rect_intersect(Rect a, Rect b)
{
    return a.x < b.x + b.w &&
           a.x + a.w > b.x &&
           a.y < b.y + b.h &&
           a.y + a.h > b.y;
}

void game_reset(Game *game)
{
    player_init(&game->player);
    bullets_init(game->bullets, MAX_BULLETS);
    enemies_init(game->enemies, MAX_ENEMIES);
    explosions_init(game->explosions, MAX_EXPLOSIONS);

    game->enemy_spawn_timer = 0;
    game->enemy_spawn_interval = 60; /* 每 60 幀生成一台敵機 */
    game->frame_count = 0;
    game->running = true;
}

void game_handle_input(Game *game)
{
    static Uint8 prev_keys[SDL_NUM_SCANCODES];
    const Uint8 *keys = SDL_GetKeyboardState(NULL);

    bool enter_pressed = keys[SDL_SCANCODE_RETURN] && !prev_keys[SDL_SCANCODE_RETURN];
    bool p_pressed     = keys[SDL_SCANCODE_P] && !prev_keys[SDL_SCANCODE_P];
    bool esc_pressed   = keys[SDL_SCANCODE_ESCAPE] && !prev_keys[SDL_SCANCODE_ESCAPE];

    if (esc_pressed) {
        game->running = false;
        memcpy(prev_keys, keys, sizeof(prev_keys));
        return;
    }

    switch (game->state) {
        case GAME_STATE_MENU:
        case GAME_STATE_GAME_OVER:
            if (enter_pressed) {
                game_reset(game);
                game->state = GAME_STATE_PLAYING;
                audio_play_bgm();
            }
            break;

        case GAME_STATE_PLAYING:
        case GAME_STATE_PAUSED:
            if (p_pressed) {
                if (game->state == GAME_STATE_PLAYING) {
                    game->state = GAME_STATE_PAUSED;
                    audio_stop_bgm();
                } else {
                    game->state = GAME_STATE_PLAYING;
                    audio_play_bgm();
                }
            }

            if (game->state == GAME_STATE_PLAYING) {
                int dx = 0, dy = 0;

                if (keys[SDL_SCANCODE_LEFT] || keys[SDL_SCANCODE_A])  dx -= 1;
                if (keys[SDL_SCANCODE_RIGHT] || keys[SDL_SCANCODE_D]) dx += 1;
                if (keys[SDL_SCANCODE_UP] || keys[SDL_SCANCODE_W])    dy -= 1;
                if (keys[SDL_SCANCODE_DOWN] || keys[SDL_SCANCODE_S])  dy += 1;

                player_move(&game->player, dx, dy);

                if (keys[SDL_SCANCODE_SPACE]) {
                    player_fire(game);
                }
            }
            break;

        default:
            break;
    }

    memcpy(prev_keys, keys, sizeof(prev_keys));
}

void game_check_collisions(Game *game)
{
    int i, j;

    /* 玩家子彈 vs 敵機 */
    for (i = 0; i < MAX_BULLETS; i++) {
        Bullet *b = &game->bullets[i];
        if (!b->active || b->owner != BULLET_OWNER_PLAYER) {
            continue;
        }
        for (j = 0; j < MAX_ENEMIES; j++) {
            Enemy *e = &game->enemies[j];
            if (!e->active) {
                continue;
            }
            if (rect_intersect(b->rect, e->rect)) {
                b->active = false;
                e->hp -= b->damage;
                if (e->hp <= 0) {
                    e->active = false;
                    game->player.score += e->score_value;
                    explosion_spawn(game, e->rect.x, e->rect.y);
                    audio_play_explosion();
                }
                break;
            }
        }
    }

    /* 敵機機體 vs 玩家 */
    for (j = 0; j < MAX_ENEMIES; j++) {
        Enemy *e = &game->enemies[j];
        if (!e->active) {
            continue;
        }
        if (rect_intersect(e->rect, game->player.rect)) {
            e->active = false;
            explosion_spawn(game, e->rect.x, e->rect.y);
            audio_play_explosion();
            game->player.hp -= 1;
            if (game->player.hp <= 0) {
                game->player.alive = false;
            }
        }
    }
}