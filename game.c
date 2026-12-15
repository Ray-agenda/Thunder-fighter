#include <SDL.h>
#include "game.h"
#include "internal.h"

/* =========================
 * 核心流程（main.c 呼叫）
 * 負責：初始化、主循環、每幀更新、渲染、關閉
 * ========================= */

bool game_init(Game *game)
{
    if (!assets_init()) {
        return false;
    }

    /* 無音效裝置時遊戲仍可執行（無聲） */
    (void)audio_init();

    game_reset(game);
    game->state = GAME_STATE_MENU;
    return true;
}

void game_update(Game *game)
{
    if (game->state != GAME_STATE_PLAYING) {
        return;
    }

    game->frame_count++;

    /* 敵機生成計時 */
    game->enemy_spawn_timer++;
    if (game->enemy_spawn_timer >= game->enemy_spawn_interval) {
        game->enemy_spawn_timer = 0;
        enemy_spawn(game);
    }

    bullets_update(game);
    enemies_update(game);
    explosions_update(game);
    game_check_collisions(game);

    /* 玩家生命歸零 → 遊戲結束 */
    if (!game->player.alive) {
        game->state = GAME_STATE_GAME_OVER;
        audio_stop_bgm();
    }
}

void game_render(const Game *game)
{
    render_clear();

    switch (game->state) {
        case GAME_STATE_MENU:
            render_menu(game);
            break;

        case GAME_STATE_PLAYING:
        case GAME_STATE_PAUSED:
            render_player(&game->player);
            render_bullets(game->bullets, MAX_BULLETS);
            render_enemies(game->enemies, MAX_ENEMIES);
            render_explosions(game->explosions, MAX_EXPLOSIONS);
            render_hud(game);
            break;

        case GAME_STATE_GAME_OVER:
            render_player(&game->player);
            render_explosions(game->explosions, MAX_EXPLOSIONS);
            render_hud(game);
            render_game_over(game);
            break;

        default:
            break;
    }

    render_present();
}

void game_cleanup(Game *game)
{
    (void)game;
    audio_cleanup();
    assets_cleanup();
}

void game_run(Game *game)
{
    while (game->running) {
        Uint32 frame_start = SDL_GetTicks();

        if (!art_events_pump(game)) {
            break;
        }

        game_handle_input(game);
        game_update(game);
        game_render(game);

        /* 以「本幀已耗時」補足差額，避免與 vsync 疊加造成掉幀 */
        Uint32 elapsed = SDL_GetTicks() - frame_start;
        if (elapsed < FRAME_DELAY_MS) {
            SDL_Delay(FRAME_DELAY_MS - elapsed);
        }
    }
}
