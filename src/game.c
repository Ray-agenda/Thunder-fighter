#include <stdio.h>
#include <stdlib.h>
#include "game.h"
#include "internal.h"

/* =========================
 * 核心流程
 * ========================= */

bool game_init(Game *game)
{
    if (!assets_init()) {
        fprintf(stderr, "Failed to initialize video/assets.\n");
        return false;
    }

    audio_init();

    game_reset(game);
    game->state = GAME_STATE_MENU;
    game->running = true;

    /* 主選單 BGM（Am-F-C-G，較快較明亮） */
    audio_set_bgm_style(BGM_STYLE_MENU);
    audio_play_bgm();
    return true;
}

void game_run(Game *game)
{
    Uint32 frame_start, frame_time;

    while (game->running) {
        frame_start = SDL_GetTicks();

        if (!art_events_pump(game)) {
            game->running = false;
            break;
        }

        game_handle_input(game);
        game_update(game);
        game_render(game);

        frame_time = SDL_GetTicks() - frame_start;
        if (frame_time < FRAME_DELAY_MS) {
            SDL_Delay(FRAME_DELAY_MS - frame_time);
        }
    }
}

void game_update(Game *game)
{
    /* 星空永遠更新（選單也有背景） */
    stars_update(game);

    /* 畫面震動倒數（所有狀態都遞減，確保 Boss 爆炸過場也震得到） */
    if (game->shake_timer > 0) {
        game->shake_timer--;
    }

    /* Boss 擊殺多段爆炸：所有狀態都持續推進（過場/破關畫面也要） */
    if (game->boss_fx_wave > 0) {
        boss_fx_update(game);
    }

    /* 過場動畫：Boss 被擊殺後播放，倒數結束進入下一關 */
    if (game->state == GAME_STATE_STAGE_CLEAR) {
        explosions_update(game);
        game->stage_clear_timer--;
        /* 倒數到 120（擊殺後約 1 秒）：Boss 爆炸音效已播完，
           此時播放過關 fanfare 才不會被爆炸聲蓋掉 */
        if (game->stage_clear_timer == 120) {
            audio_play_stage_clear();
        }
        if (game->stage_clear_timer <= 0) {
            stage_next(game);
        }
        return;
    }

    /* 破關畫面：讓最後一個 Boss 的爆炸動畫播完 */
    if (game->state == GAME_STATE_VICTORY) {
        explosions_update(game);
        /* 倒數結束（約 1 秒後）播放破關 fanfare */
        if (game->victory_sfx_timer > 0) {
            game->victory_sfx_timer--;
            if (game->victory_sfx_timer == 0) {
                audio_play_stage_clear();
            }
        }
        return;
    }

    /* 遊戲結束畫面：倒數結束自動回主選單（模式選擇畫面） */
    if (game->state == GAME_STATE_GAME_OVER) {
        if (game->game_over_timer > 0) {
            game->game_over_timer--;
        } else {
            game->state = GAME_STATE_MENU;
            audio_set_bgm_style(BGM_STYLE_MENU);
            audio_play_bgm();
        }
        return;
    }

    if (game->state != GAME_STATE_PLAYING) {
        return;
    }

    game->frame_count++;

    /* 無敵計時 */
    if (game->invincible_timer > 0) {
        game->invincible_timer--;
    }

    /* 被.hit 後的無敵計時 */
    if (game->hit_timer > 0) {
        game->hit_timer--;
    }

    /* 炸彈閃爍計時 */
    if (game->bomb_flash > 0) {
        game->bomb_flash--;
    }

    bullets_update(game);
    enemies_update(game);
    explosions_update(game);
    powerups_update(game);
    boss_update(game);
    lasers_update(game);

    /* 敵機生成：Boss 存在期間不生成小怪（Boss 被擊殺後才恢復） */
    if (!game->boss.active) {
        game->enemy_spawn_timer++;
        if (game->enemy_spawn_timer >= game->enemy_spawn_interval) {
            game->enemy_spawn_timer = 0;
            enemy_spawn(game);
        }
    }

    /* Boss 生成：每 30 秒；出現前 1.5 秒先閃 WARNING 警告
     * 注意：警告計時器只在「進入警告視窗」時設定一次，
     * 之後每幀遞減；若每幀重設會導致計時器不變、閃爍條件永遠不成立 */
    game->boss_spawn_timer++;
    if (game->boss_spawn_timer >= BOSS_SPAWN_INTERVAL - BOSS_WARNING_TIME &&
        !game->boss.active && game->boss_warning_timer <= 0) {
        game->boss_warning_timer = BOSS_WARNING_TIME;
    }
    if (game->boss_warning_timer > 0) {
        game->boss_warning_timer--;
    }
    if (game->boss_spawn_timer >= BOSS_SPAWN_INTERVAL) {
        game->boss_spawn_timer = 0;
        game->boss_warning_timer = 0;
        boss_spawn(game);
    }

    game_check_collisions(game);

    /* 玩家死亡 → 遊戲結束 + 儲存高分 */
    if (!game->player.alive) {
        game->state = GAME_STATE_GAME_OVER;
        game->game_over_timer = 150;   /* 2.5 秒後自動回主選單 */
        audio_stop_bgm();
        if (game->player.score > game->high_score) {
            game->high_score = game->player.score;
            highscore_save(game->high_score);
        }
    }
}

void game_render(const Game *game)
{
    bool shaking = false;
    int dx = 0, dy = 0;

    /* 畫面震動：把場景畫到離線圖層，再帶隨機偏移貼回視窗 */
    if (game->shake_timer > 0) {
        shaking = render_shake_begin();
        if (shaking) {
            int mag = game->shake_magnitude;
            dx = (rand() % (2 * mag + 1)) - mag;
            dy = (rand() % (2 * mag + 1)) - mag;
        }
    }

    render_clear(game->stage, game->boss_mode);

    /* 星空背景（所有狀態都畫） */
    render_starfield(game->stars, MAX_STARS);

    switch (game->state) {
        case GAME_STATE_MENU:
            render_menu(game);
            break;

        case GAME_STATE_PLAYING:
        case GAME_STATE_PAUSED:
            render_powerups(game->powerups, MAX_POWERUPS);
            render_player(&game->player, game->hit_timer, game->invincible_timer);
            render_bullets(game->bullets, MAX_BULLETS);
            render_enemies(game->enemies, MAX_ENEMIES);
            render_boss(&game->boss, game->stage, game->boss_mode);
            render_lasers(game->lasers, MAX_LASERS);
            render_explosions(game->explosions, MAX_EXPLOSIONS);
            render_hud(game);
            break;

        case GAME_STATE_GAME_OVER:
            render_game_over(game);
            break;

        case GAME_STATE_STAGE_CLEAR:
            /* 凍結的戰場 + 過場文字 */
            render_player(&game->player, game->hit_timer, game->invincible_timer);
            render_explosions(game->explosions, MAX_EXPLOSIONS);
            render_hud(game);
            render_stage_clear(game);
            break;

        case GAME_STATE_VICTORY:
            render_victory(game);
            break;

        default:
            break;
    }

    if (shaking) {
        render_shake_end(dx, dy);
    }

    render_present();
}

void game_cleanup(Game *game)
{
    (void)game;
    audio_cleanup();
    assets_cleanup();
}
