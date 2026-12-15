#include <stdio.h>
#include <string.h>
#include <SDL.h>
#include <SDL_ttf.h>
#include <SDL_image.h>
#include "game.h"
#include "internal.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

/* =========================
 * 美術與音效（feature/art-sound 分支）
 * 負責：視窗/渲染、文字、圖形、音效/BGM
 * 以 sprite PNG（build\assets\sprites）+ 系統字型呈現，
 * 貼圖載入失敗時退回幾何圖形
 * ========================= */

/* ---------- 影片/文字 ---------- */
static SDL_Window   *g_window   = NULL;
static SDL_Renderer *g_renderer = NULL;
static TTF_Font     *g_font     = NULL;

/* ---------- Sprite 貼圖 ---------- */
static SDL_Texture *tex_player        = NULL;
static SDL_Texture *tex_enemy_basic   = NULL;
static SDL_Texture *tex_enemy_fast    = NULL;
static SDL_Texture *tex_bullet_player = NULL;
static SDL_Texture *tex_bullet_enemy  = NULL;
static SDL_Texture *tex_explosion     = NULL;

/* 載入單張 PNG：嘗試多種位置（cwd 相对 / 專案根 / exe 所在目錄） */
static SDL_Texture *load_sprite(SDL_Renderer *ren, const char *name)
{
    const char *candidates[3];
    char path[512];
    char exe_assets[512];
    int ncand = 2;
    int i;

    candidates[0] = "assets/sprites/%s";        /* 從 build\ 執行 */
    candidates[1] = "build/assets/sprites/%s";  /* 從專案根執行 */
    exe_assets[0] = '\0';

#ifdef _WIN32
    {
        /* exe 所在目錄：雙擊執行檔時不管工作目錄為何都能找到資源。
         * 用 W 版取 Wide 路徑再轉 UTF-8，避免中文(username)路徑
         * 經 ANSI 代碼頁損壞（SDL 路徑一律以 UTF-8 解讀）。 */
        wchar_t wbase[512];
        char base[1024];
        char *slash;
        DWORD n = GetModuleFileNameW(NULL, wbase,
                                     (DWORD)(sizeof(wbase) / sizeof(wbase[0]) - 1));
        if (n > 0 && n < sizeof(wbase) / sizeof(wbase[0])) {
            wbase[n] = L'\0';
            if (WideCharToMultiByte(CP_UTF8, 0, wbase, -1, base,
                                    (int)sizeof(base), NULL, NULL) > 0) {
                slash = strrchr(base, '\\');
                if (slash) {
                    *slash = '\0';
                    SDL_snprintf(exe_assets, sizeof(exe_assets),
                                 "%s/assets/sprites/%%s", base);
                    candidates[2] = exe_assets;
                    ncand = 3;
                }
            }
        }
    }
#endif

    for (i = 0; i < ncand; i++) {
        SDL_Surface *surf;
        SDL_snprintf(path, sizeof(path), candidates[i], name);
        surf = IMG_Load(path);
        if (surf) {
            SDL_Texture *tex = SDL_CreateTextureFromSurface(ren, surf);
            SDL_FreeSurface(surf);
            if (tex) {
                return tex;
            }
        }
    }
    fprintf(stderr, "Warning: failed to load sprite '%s' (%s)\n", name, IMG_GetError());
    return NULL;
}

/* 有貼圖用貼圖，否則退回幾何圖形 */
static void draw_rect(float x, float y, float w, float h,
                      Uint8 r, Uint8 g, Uint8 b);

static void draw_sprite_or_rect(SDL_Texture *tex, const Rect *src,
                                Uint8 r, Uint8 g, Uint8 b)
{
    SDL_Rect rect;
    rect.x = (int)src->x;
    rect.y = (int)src->y;
    rect.w = src->w;
    rect.h = src->h;
    if (tex) {
        SDL_RenderCopy(g_renderer, tex, NULL, &rect);
    } else {
        draw_rect(src->x, src->y, (float)src->w, (float)src->h, r, g, b);
    }
}

/* ---------- 音效 ---------- */
#define AUDIO_RATE    22050
#define AUDIO_SAMPLES 1024

static int  g_audio_ready = 0;
static float g_phase = 0.0f;

/* 一次性音效狀態（射擊/爆炸） */
static float  g_tone_freq = 0.0f;
static float  g_tone_gain = 0.0f;
static Uint32 g_tone_samples_left = 0;

/* BGM 狀態 */
static int     g_bgm_on = 0;
static Uint32  g_bgm_sample_pos = 0;

/* 簡易 BGM 音符循環（0 代表靜音） */
static const float g_bgm_notes[] = {
    262.0f, 294.0f, 330.0f, 349.0f,
    392.0f, 349.0f, 330.0f, 294.0f
};
#define BGM_NOTE_COUNT ((int)(sizeof(g_bgm_notes) / sizeof(g_bgm_notes[0])))

/* =========================
 * 音效引擎
 * ========================= */

static void audio_callback(void *userdata, Uint8 *stream, int len)
{
    Sint16 *out = (Sint16 *)stream;
    (void)userdata;
    int samples = len / 2;
    int i;

    for (i = 0; i < samples; i++) {
        float value = 0.0f;

        if (g_tone_samples_left > 0 && g_tone_gain > 0.0f) {
            /* 一次性音效優先 */
            g_phase += g_tone_freq / (float)AUDIO_RATE;
            if (g_phase >= 1.0f) {
                g_phase -= 1.0f;
            }
            value = (g_phase < 0.5f) ? g_tone_gain : -g_tone_gain;
            g_tone_samples_left--;
        } else if (g_bgm_on) {
            int note_idx = (int)((g_bgm_sample_pos / (AUDIO_RATE / 4)) % BGM_NOTE_COUNT);
            float freq = g_bgm_notes[note_idx];
            if (freq > 0.0f) {
                g_phase += freq / (float)AUDIO_RATE;
                if (g_phase >= 1.0f) {
                    g_phase -= 1.0f;
                }
                value = (g_phase < 0.5f) ? 0.12f : -0.12f;
            }
            g_bgm_sample_pos++;
        }

        out[i] = (Sint16)(value * 32767.0f);
    }
}

bool audio_init(void)
{
    SDL_AudioSpec want, have;

    SDL_zero(want);
    want.freq     = AUDIO_RATE;
    want.format   = AUDIO_S16SYS;
    want.channels = 1;
    want.samples  = AUDIO_SAMPLES;
    want.callback = audio_callback;

    if (SDL_OpenAudio(&want, &have) < 0) {
        /* 無音效裝置：遊戲仍可執行（無聲） */
        g_audio_ready = 0;
        return false;
    }

    g_audio_ready = 1;
    SDL_PauseAudio(0);
    return true;
}

void audio_cleanup(void)
{
    if (g_audio_ready) {
        SDL_CloseAudio();
        g_audio_ready = 0;
    }
}

void audio_play_shoot(void)
{
    if (!g_audio_ready) return;
    g_tone_freq = 880.0f;
    g_tone_gain = 0.25f;
    g_tone_samples_left = (Uint32)(AUDIO_RATE * 0.05); /* 50ms */
}

void audio_play_explosion(void)
{
    if (!g_audio_ready) return;
    g_tone_freq = 120.0f;
    g_tone_gain = 0.35f;
    g_tone_samples_left = (Uint32)(AUDIO_RATE * 0.15); /* 150ms */
}

void audio_play_bgm(void)
{
    if (!g_audio_ready) return;
    g_bgm_on = 1;
    g_bgm_sample_pos = 0;
}

void audio_stop_bgm(void)
{
    g_bgm_on = 0;
}

/* =========================
 * 影片/資源
 * ========================= */

bool assets_init(void)
{
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) < 0) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return false;
    }

    g_window = SDL_CreateWindow(GAME_TITLE,
                                SDL_WINDOWPOS_CENTERED,
                                SDL_WINDOWPOS_CENTERED,
                                SCREEN_WIDTH, SCREEN_HEIGHT,
                                SDL_WINDOW_SHOWN);
    if (!g_window) {
        fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        return false;
    }

    g_renderer = SDL_CreateRenderer(g_window, -1,
                                    SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!g_renderer) {
        g_renderer = SDL_CreateRenderer(g_window, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!g_renderer) {
        fprintf(stderr, "SDL_CreateRenderer failed: %s\n", SDL_GetError());
        return false;
    }

    if ((IMG_Init(IMG_INIT_PNG) & IMG_INIT_PNG) == 0) {
        fprintf(stderr, "IMG_Init failed: %s (sprites disabled)\n", IMG_GetError());
    }

    tex_player        = load_sprite(g_renderer, "player.png");
    tex_enemy_basic   = load_sprite(g_renderer, "enemy_basic.png");
    tex_enemy_fast    = load_sprite(g_renderer, "enemy_fast.png");
    tex_bullet_player = load_sprite(g_renderer, "bullet_player.png");
    tex_bullet_enemy  = load_sprite(g_renderer, "bullet_enemy.png");
    tex_explosion     = load_sprite(g_renderer, "explosion.png");

    if (TTF_Init() == 0) {
        g_font = TTF_OpenFont("C:/Windows/Fonts/arial.ttf", 20);
        if (!g_font) {
            fprintf(stderr, "TTF_OpenFont failed: %s (text will use placeholder)\n",
                    TTF_GetError());
        }
    } else {
        fprintf(stderr, "TTF_Init failed: %s (text will use placeholder)\n",
                TTF_GetError());
    }

    return true;
}

void assets_cleanup(void)
{
    if (tex_player)        { SDL_DestroyTexture(tex_player);        tex_player = NULL; }
    if (tex_enemy_basic)   { SDL_DestroyTexture(tex_enemy_basic);   tex_enemy_basic = NULL; }
    if (tex_enemy_fast)    { SDL_DestroyTexture(tex_enemy_fast);    tex_enemy_fast = NULL; }
    if (tex_bullet_player) { SDL_DestroyTexture(tex_bullet_player); tex_bullet_player = NULL; }
    if (tex_bullet_enemy)  { SDL_DestroyTexture(tex_bullet_enemy);  tex_bullet_enemy = NULL; }
    if (tex_explosion)     { SDL_DestroyTexture(tex_explosion);     tex_explosion = NULL; }
    IMG_Quit();

    if (g_font) {
        TTF_CloseFont(g_font);
        g_font = NULL;
    }
    TTF_Quit();

    if (g_renderer) {
        SDL_DestroyRenderer(g_renderer);
        g_renderer = NULL;
    }
    if (g_window) {
        SDL_DestroyWindow(g_window);
        g_window = NULL;
    }

    SDL_Quit();
}

/* =========================
 * 事件處理
 * ========================= */

bool art_events_pump(Game *game)
{
    SDL_Event event;

    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_QUIT) {
            game->running = false;
            return false;
        }
    }
    return true;
}

/* =========================
 * 渲染helper
 * ========================= */

static void draw_rect(float x, float y, float w, float h,
                      Uint8 r, Uint8 g, Uint8 b)
{
    SDL_Rect rect;
    rect.x = (int)x;
    rect.y = (int)y;
    rect.w = (int)w;
    rect.h = (int)h;
    SDL_SetRenderDrawColor(g_renderer, r, g, b, 255);
    SDL_RenderFillRect(g_renderer, &rect);
}

static void draw_text(const char *text, int x, int y, int size,
                      Uint8 r, Uint8 g, Uint8 b, bool center)
{
    SDL_Surface *surf;
    SDL_Texture *tex;
    SDL_Color color;
    SDL_Rect dst;
    int w, h;

    if (!g_font) {
        /* 字型 unavailable：以占位長條呈現 */
        SDL_Rect bar;
        bar.x = x;
        bar.y = y;
        bar.w = (int)SDL_strlen(text) * 8;
        bar.h = size;
        SDL_SetRenderDrawColor(g_renderer, 255, 255, 255, 255);
        SDL_RenderFillRect(g_renderer, &bar);
        return;
    }

    TTF_SetFontSize(g_font, size);
    color.r = r;
    color.g = g;
    color.b = b;
    color.a = 255;

    surf = TTF_RenderUTF8_Blended(g_font, text, color);
    if (!surf) {
        return;
    }

    tex = SDL_CreateTextureFromSurface(g_renderer, surf);
    w = surf->w;
    h = surf->h;
    SDL_FreeSurface(surf);

    if (!tex) {
        return;
    }

    if (center) {
        x -= w / 2;
    }

    dst.x = x;
    dst.y = y;
    dst.w = w;
    dst.h = h;
    SDL_RenderCopy(g_renderer, tex, NULL, &dst);
    SDL_DestroyTexture(tex);
}

/* =========================
 * 渲染
 * ========================= */

void render_clear(void)
{
    SDL_SetRenderDrawColor(g_renderer, 10, 10, 30, 255); /* 深藍夜空 */
    SDL_RenderClear(g_renderer);
}

void render_present(void)
{
    SDL_RenderPresent(g_renderer);
}

void render_player(const Player *player)
{
    if (!player->alive) {
        return;
    }
    draw_sprite_or_rect(tex_player, &player->rect, 60, 160, 255);
}

void render_bullets(const Bullet bullets[], int count)
{
    int i;
    for (i = 0; i < count; i++) {
        const Bullet *b = &bullets[i];
        if (!b->active) {
            continue;
        }
        if (b->owner == BULLET_OWNER_PLAYER) {
            draw_sprite_or_rect(tex_bullet_player, &b->rect, 255, 230, 80);
        } else {
            draw_sprite_or_rect(tex_bullet_enemy, &b->rect, 255, 120, 80);
        }
    }
}

void render_enemies(const Enemy enemies[], int count)
{
    int i;
    for (i = 0; i < count; i++) {
        const Enemy *e = &enemies[i];
        if (!e->active) {
            continue;
        }
        if (e->type == ENEMY_TYPE_FAST) {
            draw_sprite_or_rect(tex_enemy_fast, &e->rect, 255, 90, 90);
        } else {
            draw_sprite_or_rect(tex_enemy_basic, &e->rect, 200, 60, 60);
        }
    }
}

void render_explosions(const Explosion explosions[], int count)
{
    int i;
    for (i = 0; i < count; i++) {
        const Explosion *ex = &explosions[i];
        Rect rect;
        int grow;
        if (!ex->active) {
            continue;
        }
        grow = ex->frame * 4;
        rect.x = ex->rect.x - grow;
        rect.y = ex->rect.y - grow;
        rect.w = ex->rect.w + grow * 2;
        rect.h = ex->rect.h + grow * 2;
        draw_sprite_or_rect(tex_explosion, &rect, 255, 160, 40);
    }
}

void render_hud(const Game *game)
{
    char buf[64];

    SDL_snprintf(buf, sizeof(buf), "SCORE %d", game->player.score);
    draw_text(buf, 10, 10, 20, 255, 255, 255, false);

    SDL_snprintf(buf, sizeof(buf), "HP %d", game->player.hp);
    draw_text(buf, SCREEN_WIDTH - 90, 10, 20, 120, 255, 120, false);

    if (game->state == GAME_STATE_PAUSED) {
        draw_text("PAUSED", SCREEN_WIDTH / 2, SCREEN_HEIGHT / 2, 32,
                  255, 255, 255, true);
    }
}

void render_menu(const Game *game)
{
    (void)game;
    draw_text("THUNDER FIGHTER", SCREEN_WIDTH / 2, 160, 36, 120, 200, 255, true);
    draw_text("ARROWS / WASD  MOVE", SCREEN_WIDTH / 2, 300, 20, 200, 200, 200, true);
    draw_text("SPACE  FIRE", SCREEN_WIDTH / 2, 330, 20, 200, 200, 200, true);
    draw_text("P  PAUSE   ESC  QUIT", SCREEN_WIDTH / 2, 360, 20, 200, 200, 200, true);
    draw_text("PRESS ENTER TO START", SCREEN_WIDTH / 2, 430, 24, 255, 230, 80, true);
}

void render_game_over(const Game *game)
{
    char buf[64];
    draw_text("GAME OVER", SCREEN_WIDTH / 2, 220, 40, 255, 90, 90, true);
    SDL_snprintf(buf, sizeof(buf), "FINAL SCORE %d", game->player.score);
    draw_text(buf, SCREEN_WIDTH / 2, 300, 24, 255, 255, 255, true);
    draw_text("PRESS ENTER TO RESTART", SCREEN_WIDTH / 2, 380, 22, 255, 230, 80, true);
}