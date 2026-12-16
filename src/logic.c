#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "game.h"
#include "internal.h"

/* =========================
 * 遊戲邏輯
 * 負責：輸入、碰撞、計分、狀態切換、重置、高分
 * ========================= */

bool rect_intersect(Rect a, Rect b)
{
    return a.x < b.x + b.w &&
           a.x + a.w > b.x &&
           a.y < b.y + b.h &&
           a.y + a.h > b.y;
}

/* ---------- 高分記錄 ---------- */

static const char *HIGHSCORE_FILE = "C:/Thunder fighter/build/highscore.txt";

void highscore_load(void)
{
    FILE *f = fopen(HIGHSCORE_FILE, "r");
    if (f) {
        int score = 0;
        if (fscanf(f, "%d", &score) == 1 && score > 0) {
            /* 由 game_reset 或 game_init 呼叫後設定 */
        }
        fclose(f);
    }
}

void highscore_save(int score)
{
    FILE *f = fopen(HIGHSCORE_FILE, "w");
    if (f) {
        fprintf(f, "%d\n", score);
        fclose(f);
    }
}

/* 讀取高分（回傳分數，失敗回傳 0） */
static int highscore_read(void)
{
    FILE *f = fopen(HIGHSCORE_FILE, "r");
    int score = 0;
    if (f) {
        if (fscanf(f, "%d", &score) != 1) {
            score = 0;
        }
        fclose(f);
    }
    return score;
}

/* ---------- 遊戲重置 ---------- */

void game_reset(Game *game)
{
    player_init(&game->player);
    bullets_init(game->bullets, MAX_BULLETS);
    lasers_init(game->lasers, MAX_LASERS);
    enemies_init(game->enemies, MAX_ENEMIES);
    explosions_init(game->explosions, MAX_EXPLOSIONS);
    powerups_init(game->powerups, MAX_POWERUPS);
    stars_init(game->stars, MAX_STARS);

    game->boss.active = false;
    game->boss.hp = 0;
    game->boss.max_hp = BOSS_HP;

    game->enemy_spawn_timer = 0;
    game->enemy_spawn_interval = 60;
    game->boss_spawn_timer = 0;
    game->boss_warning_timer = 0;
    game->frame_count = 0;
    game->running = true;

    game->fire_level = 1;
    game->invincible_timer = 0;
    game->hit_timer = 0;
    game->bomb_flash = 0;
    game->high_score = highscore_read();

    /* 關卡系統：從第 1 關開始 */
    game->stage = 1;
    game->stage_clear_timer = 0;
    game->victory_sfx_timer = 0;
    game->game_over_timer = 0;
    game->boss_fx_wave = 0;
    game->boss_fx_timer = 0;

    /* 注意：boss_mode 不在此重設！
     * 玩家在選單選的模式（憤怒/激怒/神怒）必須保留到遊戲開始，
     * 否則每次 ENTER 開始遊戲都會被重置回普通模式，導致光效與攻擊力失效。
     * 初始值由 main.c 的 Game game = {0} 保證為 BOSS_MODE_NORMAL。 */
}

/* ---------- 進入下一關（過場動畫結束時呼叫） ---------- */

void stage_next(Game *game)
{
    int i;

    game->stage++;

    /* 清除畫面上的敵機、子彈、道具、Boss */
    for (i = 0; i < MAX_ENEMIES; i++)  game->enemies[i].active = false;
    for (i = 0; i < MAX_BULLETS; i++)  game->bullets[i].active = false;
    for (i = 0; i < MAX_POWERUPS; i++) game->powerups[i].active = false;
    for (i = 0; i < MAX_LASERS; i++)   game->lasers[i].active = false;
    game->boss.active = false;
    game->boss_fx_wave = 0;
    game->boss_fx_timer = 0;

    /* 計時器重置；每過一關敵機更密集（60 → 52 → 44 → 36 → 28） */
    game->enemy_spawn_timer = 0;
    game->boss_spawn_timer = 0;
    game->boss_warning_timer = 0;
    game->enemy_spawn_interval = 60 - (game->stage - 1) * 8;
    if (game->enemy_spawn_interval < 25) {
        game->enemy_spawn_interval = 25;
    }

    game->state = GAME_STATE_PLAYING;
}

/* ---------- 輸入處理 ---------- */

void game_handle_input(Game *game)
{
    static Uint8 prev_keys[SDL_NUM_SCANCODES];
    const Uint8 *keys = SDL_GetKeyboardState(NULL);

    bool enter_pressed = keys[SDL_SCANCODE_RETURN] && !prev_keys[SDL_SCANCODE_RETURN];
    bool p_pressed     = keys[SDL_SCANCODE_P] && !prev_keys[SDL_SCANCODE_P];
    bool esc_pressed   = keys[SDL_SCANCODE_ESCAPE] && !prev_keys[SDL_SCANCODE_ESCAPE];
    bool space_pressed = keys[SDL_SCANCODE_SPACE] && !prev_keys[SDL_SCANCODE_SPACE];
    bool up_pressed    = keys[SDL_SCANCODE_UP] && !prev_keys[SDL_SCANCODE_UP];
    bool down_pressed  = keys[SDL_SCANCODE_DOWN] && !prev_keys[SDL_SCANCODE_DOWN];
    bool w_pressed     = keys[SDL_SCANCODE_W] && !prev_keys[SDL_SCANCODE_W];
    bool s_pressed     = keys[SDL_SCANCODE_S] && !prev_keys[SDL_SCANCODE_S];

    if (enter_pressed) { dbg_log("ACTION: Enter -> start/restart\n"); }
    if (p_pressed)     { dbg_log("ACTION: P -> toggle pause\n"); }
    if (esc_pressed)   { dbg_log("ACTION: Esc -> quit\n"); }
    if (space_pressed) { dbg_log("ACTION: Space -> fire\n"); }

    if (esc_pressed) {
        game->running = false;
        memcpy(prev_keys, keys, sizeof(prev_keys));
        return;
    }

    switch (game->state) {
        case GAME_STATE_MENU:
            /* 選單：用上下鍵切換 Boss 模式 */
            if (up_pressed || w_pressed) {
                game->boss_mode = (game->boss_mode + BOSS_MODE_COUNT - 1) % BOSS_MODE_COUNT;
            }
            if (down_pressed || s_pressed) {
                game->boss_mode = (game->boss_mode + 1) % BOSS_MODE_COUNT;
            }
            if (enter_pressed) {
                game_reset(game);
                game->state = GAME_STATE_PLAYING;
                audio_set_bgm_style(BGM_STYLE_GAME);
                audio_play_bgm();
            }
            break;

        case GAME_STATE_GAME_OVER:
            /* 死亡後按 ENTER 直接回主選單（不按也會在倒數後自動回去） */
            if (enter_pressed) {
                game->state = GAME_STATE_MENU;
                audio_set_bgm_style(BGM_STYLE_MENU);
                audio_play_bgm();
            }
            break;

        case GAME_STATE_VICTORY:
            if (enter_pressed) {
                game_reset(game);
                game->state = GAME_STATE_MENU;
                audio_set_bgm_style(BGM_STYLE_MENU);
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

/* ---------- 碰撞檢測 ---------- */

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
                    /* 掉落道具 */
                    if (rand() % 100 < POWERUP_DROP_CHANCE) {
                        powerup_spawn(game, e->rect.x + e->rect.w / 2.0f - 15,
                                      e->rect.y + e->rect.h / 2.0f - 15);
                    }
                }
                break;
            }
        }

        /* 玩家子彈 vs Boss */
        if (b->active && game->boss.active && !game->boss.entering) {
            if (rect_intersect(b->rect, game->boss.rect)) {
                b->active = false;
                game->boss.hp -= b->damage;
                if (game->boss.hp <= 0) {
                    game->boss.active = false;
                    /* Boss 死亡：清除所有雷射（避免死後光束繼續存在） */
                    {
                        int li;
                        for (li = 0; li < MAX_LASERS; li++) {
                            game->lasers[li].active = false;
                        }
                    }
                    game->player.score += 1000;  /* Boss 擊殺高分 */
                    /* 擊殺特效：多段爆炸（3 波）＋ 專屬音效 ＋ 畫面震動 */
                    boss_fx_start(game,
                                  game->boss.rect.x + game->boss.rect.w / 2.0f,
                                  game->boss.rect.y + game->boss.rect.h / 2.0f);
                    audio_play_boss_explosion();

                    /* Boss 擊殺必給道具：直接套用到玩家（隨機類型） */
                    {
                        int r = rand() % 4;
                        PowerUpType t;
                        if (r == 0)      t = POWERUP_FIRE;
                        else if (r == 1) t = POWERUP_BOMB;
                        else if (r == 2) t = POWERUP_INVINCIBLE;
                        else             t = POWERUP_HEAL;
                        powerup_apply(game, t);
                    }

                    if (game->stage < TOTAL_STAGES) {
                        /* 還有下一關 → 播放過場動畫 */
                        game->state = GAME_STATE_STAGE_CLEAR;
                        game->stage_clear_timer = STAGE_CLEAR_TIME;
                    } else {
                        /* 第 5 關 Boss 擊殺 → 破關！儲存高分 */
                        game->state = GAME_STATE_VICTORY;
                        audio_stop_bgm();
                        game->victory_sfx_timer = 60;  /* 等爆炸音效播完再放 fanfare */
                        if (game->player.score > game->high_score) {
                            game->high_score = game->player.score;
                        }
                        highscore_save(game->high_score);
                    }
                }
            }
        }
    }

    /* 敵方子彈 vs 玩家（有無敵幀時不受傷） */
    if (game->invincible_timer <= 0 && game->hit_timer <= 0 && game->player.alive) {
        for (i = 0; i < MAX_BULLETS; i++) {
            Bullet *b = &game->bullets[i];
            if (!b->active || b->owner != BULLET_OWNER_ENEMY) {
                continue;
            }
            if (rect_intersect(b->rect, game->player.rect)) {
                b->active = false;
                game->player.hp -= b->damage;  /* 用子彈實際傷害（敵機=10、Boss=依模式 25/30/35/40） */
                game->hit_timer = HIT_INVINCIBLE;  /* 被.hit 後無敵 */
                if (game->player.hp <= 0) {
                    game->player.alive = false;
                }
            }
        }
    }

    /* 雷射 vs 玩家（僅發射階段有碰撞；有無敵幀時不受傷） */
    if (game->invincible_timer <= 0 && game->hit_timer <= 0 && game->player.alive) {
        int k;
        for (k = 0; k < MAX_LASERS; k++) {
            Laser *l = &game->lasers[k];
            if (!l->active || l->state != 1) {
                continue;
            }
            if (rect_intersect(l->rect, game->player.rect)) {
                game->player.hp -= l->damage;
                game->hit_timer = HIT_INVINCIBLE;
                if (game->player.hp <= 0) {
                    game->player.alive = false;
                }
                break;  /* 每幀最多被雷射 hit 一次 */
            }
        }
    }

    /* 敵機機體 vs 玩家 */
    if (game->invincible_timer <= 0 && game->hit_timer <= 0 && game->player.alive) {
        for (j = 0; j < MAX_ENEMIES; j++) {
            Enemy *e = &game->enemies[j];
            if (!e->active) {
                continue;
            }
            if (rect_intersect(e->rect, game->player.rect)) {
                e->active = false;
                explosion_spawn(game, e->rect.x, e->rect.y);
                audio_play_explosion();
                game->player.hp -= ENEMY_COLLIDE_DAMAGE;  /* 敵機撞玩家 = 小怪攻擊力 */
                game->hit_timer = HIT_INVINCIBLE;
                if (game->player.hp <= 0) {
                    game->player.alive = false;
                }
            }
        }

        /* Boss 機體 vs 玩家 */
        if (game->boss.active && !game->boss.entering) {
            if (rect_intersect(game->boss.rect, game->player.rect)) {
                game->player.hp -= boss_mode_attack(game->boss_mode);  /* Boss 撞玩家 = 模式攻擊力 */
                game->hit_timer = HIT_INVINCIBLE;
                if (game->player.hp <= 0) {
                    game->player.alive = false;
                }
            }
        }
    }

    /* 玩家 vs 道具 */
    for (i = 0; i < MAX_POWERUPS; i++) {
        PowerUp *p = &game->powerups[i];
        if (!p->active) {
            continue;
        }
        if (rect_intersect(p->rect, game->player.rect)) {
            p->active = false;
            powerup_apply(game, p->type);
        }
    }

    /* 檢查死亡 */
    if (!game->player.alive && game->state == GAME_STATE_PLAYING) {
        game->state = GAME_STATE_GAME_OVER;
        game->game_over_timer = 150;   /* 2.5 秒後自動回主選單 */
        audio_stop_bgm();              /* 音樂急停：死亡瞬間音樂消失 */
        audio_play_death();            /* 播放玩家死亡音效 */
        highscore_save(game->player.score);
    }
}
