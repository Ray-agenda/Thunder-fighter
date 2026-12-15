#include <stdio.h>
#include <string.h>
#include <math.h>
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

/* BGM：150 BPM，16 分音符為一步（2 小節循環） */
#define BGM_BPM          150.0f
#define BGM_STEPS        32
#define BGM_STEP_SAMPLES ((Uint32)(AUDIO_RATE * 60.0f / BGM_BPM / 4.0f))

/* 一次性音效 Voice 池（射擊/爆炸可重疊播放） */
#define MAX_VOICES 8

typedef enum {
    VOICE_OFF = 0,
    VOICE_LASER,
    VOICE_EXPLOSION,
} VoiceType;

typedef struct {
    VoiceType type;
    float     phase;         /* 振盪器相位 0..1 */
    float     freq;          /* 起始頻率 */
    float     gain;          /* 音量 */
    Uint32    samples_left;  /* 剩餘取樣 */
    Uint32    total;         /* 總取樣數 */
    Uint32    noise;         /* 偽隨機狀態（爆炸用） */
} Voice;

static int   g_audio_ready = 0;
static Voice g_voices[MAX_VOICES];

/* BGM 狀態 */
static int     g_bgm_on = 0;
static Uint32  g_bgm_step = 0;          /* 目前步 (0..BGM_STEPS-1) */
static Uint32  g_bgm_step_samples = 0;  /* 目前步內取樣計數 */
static float   g_mel_phase = 0.0f;      /* 主旋律相位 */
static float   g_bass_phase = 0.0f;     /* 貝斯相位 */
static float   g_kick_phase = 0.0f;     /* 大鼓相位 */
static Uint32  g_noise = 0x12345678u;   /* 鼓聲偽隨機狀態 */

/* 主旋律（方波 lead），MIDI 音高，0 = 靜音。和聲走向 Am-F-G-Em */
static const Uint8 g_melody[BGM_STEPS] = {
    69, 72, 76, 72, 69, 72, 76, 81,   /* Am */
    65, 69, 72, 69, 65, 69, 72, 77,   /* F  */
    67, 71, 74, 71, 67, 71, 74, 79,   /* G  */
    64, 67, 71, 67, 64, 67, 71, 76    /* Em */
};

/* 貝斯（低八度方波），根音＋八度跳動 */
static const Uint8 g_bass[BGM_STEPS] = {
    45, 45, 57, 45, 45, 45, 57, 45,   /* Am */
    41, 41, 53, 41, 41, 41, 53, 41,   /* F  */
    43, 43, 55, 43, 43, 43, 55, 43,   /* G  */
    40, 40, 52, 40, 40, 40, 52, 40    /* Em */
};

/* MIDI 音高 -> 頻率 (A4=440Hz) */
static float midi_to_freq(int midi)
{
    return 440.0f * powf(2.0f, (midi - 69) / 12.0f);
}

/* 音符包絡：快速起音後衰減至約 40% */
static float note_env(float t)
{
    if (t < 0.08f) return t / 0.08f;
    return 1.0f - 0.6f * (t - 0.08f) / 0.92f;
}

/* 偽隨機 -1..1（鼓聲/爆炸用） */
static float next_noise(void)
{
    g_noise = (g_noise * 1103515245u + 12345u) & 0x7fffffffu;
    return ((float)(g_noise & 0xffff) / 32768.0f) - 1.0f;
}

/* =========================
 * 音效引擎
 * ========================= */

/* 渲染單一一次性音效Voice，回傳取樣值並遞減計數 */
static float render_voice(Voice *v)
{
    float t = 1.0f - (float)v->samples_left / (float)v->total; /* 0..1 進度 */
    float s = 0.0f;

    if (v->type == VOICE_LASER) {
        /* 激光：頻率由高往下掃描的方波 */
        float f = v->freq * (1.0f - 0.75f * t);
        v->phase += f / (float)AUDIO_RATE;
        if (v->phase >= 1.0f) v->phase -= 1.0f;
        float sq = (v->phase < 0.5f) ? 1.0f : -1.0f;
        s = sq * v->gain * (1.0f - t);
    } else if (v->type == VOICE_EXPLOSION) {
        /* 爆炸：噪音爆響＋低頻撞擊，快速衰減 */
        float n = next_noise();
        float f = 150.0f * (1.0f - 0.7f * t);
        v->phase += f / (float)AUDIO_RATE;
        if (v->phase >= 1.0f) v->phase -= 1.0f;
        float thump = (v->phase < 0.5f) ? 1.0f : -1.0f;
        float env = 1.0f - t;
        env *= env;
        s = (n * 0.6f + thump * 0.5f) * v->gain * env;
    }

    v->samples_left--;
    if (v->samples_left == 0) v->type = VOICE_OFF;
    return s;
}

/* 渲染 BGM 一個取樣（主旋律＋貝斯＋鼓），並推進步進計數 */
static float render_bgm(void)
{
    float s = 0.0f;
    int step = (int)(g_bgm_step % BGM_STEPS);
    int in_step = (int)(g_bgm_step_samples % BGM_STEP_SAMPLES);
    float t = (float)in_step / (float)BGM_STEP_SAMPLES; /* 0..1 步內位置 */

    /* 步進計數 */
    g_bgm_step_samples++;
    if (g_bgm_step_samples >= BGM_STEP_SAMPLES) {
        g_bgm_step_samples = 0;
        g_bgm_step++;
    }

    /* 主旋律（方波） */
    Uint8 m = g_melody[step];
    if (m) {
        float f = midi_to_freq(m);
        g_mel_phase += f / (float)AUDIO_RATE;
        if (g_mel_phase >= 1.0f) g_mel_phase -= 1.0f;
        float sq = (g_mel_phase < 0.5f) ? 1.0f : -1.0f;
        s += sq * 0.09f * note_env(t);
    }

    /* 貝斯（低八度方波） */
    Uint8 b = g_bass[step];
    if (b) {
        float f = midi_to_freq(b);
        g_bass_phase += f / (float)AUDIO_RATE;
        if (g_bass_phase >= 1.0f) g_bass_phase -= 1.0f;
        float sq = (g_bass_phase < 0.5f) ? 1.0f : -1.0f;
        s += sq * 0.12f;
    }

    /* 鼓：大鼓（每拍）／小鼓（反拍）／hi-hat（八分音符） */
    if (step % 4 == 0) {
        float f = 60.0f + 80.0f * (1.0f - t); /* 音高下滑 */
        g_kick_phase += f / (float)AUDIO_RATE;
        if (g_kick_phase >= 1.0f) g_kick_phase -= 1.0f;
        float thump = (g_kick_phase < 0.5f) ? 1.0f : -1.0f;
        s += thump * 0.18f * (1.0f - t);
    }
    if (step % 8 == 4) {
        s += next_noise() * 0.10f * (1.0f - t);
    }
    if (step % 2 == 0) {
        s += next_noise() * 0.04f * (1.0f - t);
    }

    return s;
}

static void audio_callback(void *userdata, Uint8 *stream, int len)
{
    Sint16 *out = (Sint16 *)stream;
    int samples = len / 2;
    int i;
    (void)userdata;

    for (i = 0; i < samples; i++) {
        float value = 0.0f;
        int v;

        /* 疊加所有作用中的音效Voice */
        for (v = 0; v < MAX_VOICES; v++) {
            if (g_voices[v].type != VOICE_OFF) {
                value += render_voice(&g_voices[v]);
            }
        }

        /* 疊加 BGM */
        if (g_bgm_on) {
            value += render_bgm();
        }

        /* 限幅避免破音 */
        if (value > 1.0f) value = 1.0f;
        if (value < -1.0f) value = -1.0f;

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
    memset(g_voices, 0, sizeof(g_voices));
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

/* 觸發一個一次性音效Voice（無空閒槽則占用第一槽） */
static void play_voice(VoiceType type, float freq, float gain, float seconds)
{
    int i, slot = -1;
    Voice *v;

    if (!g_audio_ready) return;

    for (i = 0; i < MAX_VOICES; i++) {
        if (g_voices[i].type == VOICE_OFF) { slot = i; break; }
    }
    if (slot < 0) slot = 0; /* 全滿：覆蓋第一槽 */

    v = &g_voices[slot];
    v->type = type;
    v->freq = freq;
    v->gain = gain;
    v->total = (Uint32)(AUDIO_RATE * seconds);
    v->samples_left = v->total;
    v->phase = 0.0f;
}

void audio_play_shoot(void)
{
    play_voice(VOICE_LASER, 1200.0f, 0.22f, 0.08f);
}

void audio_play_explosion(void)
{
    play_voice(VOICE_EXPLOSION, 150.0f, 0.40f, 0.30f);
}

void audio_play_bgm(void)
{
    if (!g_audio_ready) return;
    g_bgm_on = 1;
    g_bgm_step = 0;
    g_bgm_step_samples = 0;
    g_mel_phase = 0.0f;
    g_bass_phase = 0.0f;
    g_kick_phase = 0.0f;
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