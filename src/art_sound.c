#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>
#include <stdlib.h>
#include <SDL.h>
#include <SDL_ttf.h>
#include <SDL_image.h>
#include "game.h"
#include "internal.h"

#ifdef _WIN32
#include <windows.h>
#include <imm.h>
#include <SDL_syswm.h>
#endif

/* =========================
 * 美術與音效（feature/art-sound 分支）
 * 負責：視窗/渲染、文字、圖形、音效/BGM
 * 目前以幾何圖形 + 系統字型呈現，方便替換成sprite/資源
 * ========================= */

/* ---------- 影片/文字 ---------- */
static SDL_Window   *g_window   = NULL;
static SDL_Renderer *g_renderer = NULL;
static TTF_Font     *g_font     = NULL;
static SDL_Texture  *g_offscreen = NULL;  /* 離線圖層：畫面震動時先畫這裡再偏移貼上 */

/* --- 文字快取：避免每幀重新點陣化字型 + 上傳/摧毀紋理（效能優化） ---
 * 相同文字+大小+顏色的呼叫會直接重用已建好的紋理；
 * 快取額滿時以 LRU（最久未使用）淘汰。 */
#define TEXT_CACHE_SIZE 128
#define TEXT_CACHE_LEN  128

typedef struct {
    char text[TEXT_CACHE_LEN];
    int size;
    Uint8 r, g, b;
    SDL_Texture *tex;
    int w, h;
    unsigned int used;      /* LRU 時間戳 */
} TextCacheEntry;

static TextCacheEntry g_text_cache[TEXT_CACHE_SIZE];
static unsigned int g_text_clock = 0;
static int g_last_font_size = -1;   /* 避免重複呼叫 TTF_SetFontSize（會使字型快取失效） */

/* ---------- 圖形 sprite（PNG，透明背景） ---------- */
static SDL_Texture *g_tex_player          = NULL;
static SDL_Texture *g_tex_bullet_player   = NULL;
static SDL_Texture *g_tex_bullet_enemy    = NULL;
static SDL_Texture *g_tex_enemy_basic     = NULL;
static SDL_Texture *g_tex_enemy_fast      = NULL;
static SDL_Texture *g_tex_enemy_tank      = NULL;
static SDL_Texture *g_tex_explosion       = NULL;
static SDL_Texture *g_tex_boss[TOTAL_STAGES] = { NULL };  /* 5 關 Boss 圖 */
static SDL_Texture *g_bg_tex = NULL;  /* 背景圖（載入失敗時保持 NULL，改用純色） */
static SDL_Texture *g_bg_god_tex = NULL;  /* 神怒模式專用背景「機械要塞決戰」（載入失敗時退回一般背景） */
static SDL_Texture *g_bg_fire_tex = NULL; /* ENRAGED 模式專用背景「熔岩烈焰」（載入失敗時退回一般背景） */
static SDL_Texture *g_bg_ice_tex = NULL;  /* ANGRY 模式專用背景「冰霜星環」（載入失敗時退回一般背景） */

#define EXPLOSION_FRAME_W 64   /* 爆炸圖條：9 格、每格 64x64 */

/* ---------- 音效 ---------- */
#define AUDIO_RATE    22050
#define AUDIO_SAMPLES 1024

typedef enum {
    SFX_SHOOT = 0,
    SFX_EXPLOSION,
    SFX_BOOM,       /* Boss 爆炸：低頻轟鳴掃描 + 雜訊碎片 */
    SFX_POWERUP,    /* 道具拾取：上升 chirp */
    SFX_STAGE_CLEAR,/* 關卡通過：上升琶音小號fanfare */
    SFX_DEATH       /* 玩家死亡：方波下滑 + 雜訊 */
} SfxKind;

static int     g_audio_ready = 0;
static float   g_phase = 0.0f;       /* 旋律相位累積器 */
static float   g_phase_bass = 0.0f;  /* 低音相位累積器 */
static Uint32  g_noise_state = 0x12345678u;

/* 音效狀態：audio thread 與 main thread 共用 */
static SfxKind g_sfx_kind = SFX_SHOOT;
static float   g_sfx_freq = 0.0f;
static float   g_sfx_gain = 0.0f;
static Uint32  g_sfx_total = 0;
static Uint32  g_sfx_left = 0;

/* =========================================================
 * BGM：雙聲部合成（旋律 + 低音），兩種風格：
 * 選單 Am-F-C-G / 遊戲中 C-G-Am-F，正弦波音色
 * ========================================================= */

/* 選單 BGM：和弦進行 Am-F-C-G / i-VI-III-VII */
static const float g_menu_melody[] = {
    261.63f, 329.63f, 440.00f, 329.63f,  /* Am: C4 E4 A4 E4 */
    220.00f, 261.63f, 349.23f, 261.63f,  /* F:  A3 C4 F4 C4 */
    196.00f, 261.63f, 329.63f, 261.63f,  /* C:  G3 C4 E4 C4 */
    246.94f, 293.66f, 392.00f, 293.66f   /* G:  B3 D4 G4 D4 */
};
static const float g_menu_bass[] = {
    110.00f, 0.0f, 110.00f, 0.0f,  /* A2 */
     87.31f, 0.0f,  87.31f, 0.0f,  /* F2 */
    130.81f, 0.0f, 130.81f, 0.0f,  /* C3 */
     98.00f, 0.0f,  98.00f, 0.0f   /* G2 */
};
#define MENU_LEN ((int)(sizeof(g_menu_melody) / sizeof(g_menu_melody[0])))

/* 遊戲中 BGM：和弦進行 C-G-Am-F / I-V-vi-IV，
   節奏較慢、音量較輕，不擾亂玩家 */
static const float g_game_melody[] = {
    261.63f, 329.63f, 392.00f, 329.63f,  /* C:  C4 E4 G4 E4 */
    246.94f, 293.66f, 392.00f, 293.66f,  /* G:  B3 D4 G4 D4 */
    220.00f, 261.63f, 329.63f, 261.63f,  /* Am: A3 C4 E4 C4 */
    174.61f, 220.00f, 261.63f, 220.00f   /* F:  F3 A3 C4 A3 */
};
static const float g_game_bass[] = {
    130.81f, 0.0f, 0.0f, 0.0f,  /* C3：每個和弦只響一次長音，不搶戲 */
     98.00f, 0.0f, 0.0f, 0.0f,  /* G2 */
    110.00f, 0.0f, 0.0f, 0.0f,  /* A2 */
     87.31f, 0.0f, 0.0f, 0.0f   /* F2 */
};
#define GAME_LEN ((int)(sizeof(g_game_melody) / sizeof(g_game_melody[0])))

/* BGM 狀態 */
static int     g_bgm_on = 0;
static Uint32  g_bgm_sample_pos = 0;

/* 目前播放中的旋律/低音表與長度（由 audio_set_bgm_style 切換） */
static const float *g_bgm_melody = g_menu_melody;
static const float *g_bgm_bass   = g_menu_bass;
static int          g_bgm_len    = MENU_LEN;

/* BGM 風格參數：選單較快較明亮；遊戲中較慢較輕柔 */
static int     g_bgm_style     = BGM_STYLE_MENU;
static Uint32  g_bgm_step_len  = AUDIO_RATE / 3; /* 每個音符的取樣數 */
static float   g_melody_gain   = 0.10f;          /* 旋律音量 */
static float   g_bass_gain     = 0.09f;          /* 低音音量 */

static float audio_noise(void)
{
    g_noise_state = g_noise_state * 1664525u + 1013904223u;
    return (float)((int)(g_noise_state >> 16) - 32768) / 32768.0f;
}

/* =========================
 * 除錯記錄（寫到 build\input.log）
 * ========================= */
void dbg_log(const char *fmt, ...)
{
    FILE *f;
    va_list args;

    f = fopen("C:/Thunder fighter/build/input.log", "a");
    if (!f) {
        return;
    }
    va_start(args, fmt);
    vfprintf(f, fmt, args);
    va_end(args);
    fclose(f);
}

/* =========================
 * 音效引擎
 * ========================= */

static void audio_callback(void *userdata, Uint8 *stream, int len)
{
    float *out = (float *)stream;
    const int samples = len / 4;   /* AUDIO_F32SYS：每個取樣 4 bytes */
    int i;

    (void)userdata;

    for (i = 0; i < samples; i++) {
        float value = 0.0f;

        if (g_sfx_left > 0 && g_sfx_gain > 0.0f) {
            float progress = 1.0f - (float)g_sfx_left / (float)g_sfx_total;
            float envelope = 1.0f - progress; /* 線性衰減包絡 */
            float freq = g_sfx_freq;

            if (envelope < 0.0f) {
                envelope = 0.0f;
            }

            if (g_sfx_kind == SFX_SHOOT) {
                /* 頻率由高掃到低，做出「 pew 」激光感 */
                float t = 1.0f - progress;          /* 1 → 0 */
                freq = 200.0f + 800.0f * t * t;     /* 1000 → 200 Hz */
            } else if (g_sfx_kind == SFX_BOOM) {
                /* Boss 爆炸：低頻「轟」聲 200Hz 掃描到 45Hz（墜落感）
                   疊加雜訊碎裂聲（爆炸碎片的「劈啪」聲） */
                freq = 200.0f - 155.0f * progress;
                value = audio_noise() * 0.6f;
            } else if (g_sfx_kind == SFX_POWERUP) {
                /* 道具：上升 chirp（600 → 1500 Hz），正弦波較圓潤 */
                freq = 600.0f + 900.0f * progress;
            } else if (g_sfx_kind == SFX_STAGE_CLEAR) {
                /* 關卡通過：上升琶音 fanfare C5-E5-G5-C6，每音 0.15 秒 */
                static const float notes[4] = { 523.25f, 659.25f, 783.99f, 1046.50f };
                int note = (int)(progress * 4.0f);
                if (note > 3) {
                    note = 3;
                }
                freq = notes[note];
            } else if (g_sfx_kind == SFX_DEATH) {
                /* 玩家死亡：方波 500→60Hz 下滑 + 雜訊（墜毀感） */
                freq = 500.0f - 440.0f * progress;
                value = audio_noise() * 0.5f;
            } else {
                /* 一般爆炸：頻率略微下滑 + 雜訊 */
                freq = 180.0f - 120.0f * progress;
                value = audio_noise() * 0.7f;
            }

            g_phase += freq / (float)AUDIO_RATE;
            if (g_phase >= 1.0f) {
                g_phase -= 1.0f;
            }

            if (g_sfx_kind == SFX_POWERUP || g_sfx_kind == SFX_STAGE_CLEAR) {
                value = sinf(6.2831853f * g_phase) * 0.9f;
            } else if (g_sfx_kind == SFX_EXPLOSION || g_sfx_kind == SFX_BOOM) {
                float tone = (g_phase < 0.5f) ? 1.0f : -1.0f;
                value = (value + tone * 0.45f) * 0.5f;
            } else if (g_sfx_kind == SFX_DEATH) {
                /* 方波主音 + 雜訊底層，做出「墜毀」的粗糙感 */
                float tone = (g_phase < 0.5f) ? 1.0f : -1.0f;
                value = (value + tone * 0.55f) * 0.5f;
            } else {
                value = (g_phase < 0.5f) ? 1.0f : -1.0f;
            }

            value *= g_sfx_gain * envelope;
            g_sfx_left--;
        } else if (g_bgm_on) {
            int step = (int)((g_bgm_sample_pos / g_bgm_step_len) % g_bgm_len);
            float mfreq = g_bgm_melody[step];
            float bfreq = g_bgm_bass[step];
            float mval = 0.0f, bval = 0.0f;

            if (mfreq > 0.0f) {
                g_phase += mfreq / (float)AUDIO_RATE;
                if (g_phase >= 1.0f) {
                    g_phase -= 1.0f;
                }
                mval = g_melody_gain * sinf(6.2831853f * g_phase);
            }
            if (bfreq > 0.0f) {
                g_phase_bass += bfreq / (float)AUDIO_RATE;
                if (g_phase_bass >= 1.0f) {
                    g_phase_bass -= 1.0f;
                }
                bval = g_bass_gain * sinf(6.2831853f * g_phase_bass);
            }
            value = mval + bval;
            g_bgm_sample_pos++;
        }

        out[i] = value;
    }
}

bool audio_init(void)
{
    SDL_AudioSpec want, have;

    SDL_zero(want);
    want.freq     = AUDIO_RATE;
    want.format   = AUDIO_F32SYS;   /* 32-bit float：與 WASAPI 原生格式相符 */
    want.channels = 1;
    want.samples  = AUDIO_SAMPLES;
    want.callback = audio_callback;

    if (SDL_OpenAudio(&want, &have) < 0) {
        /* 無音效裝置：遊戲仍可執行（無聲） */
        g_audio_ready = 0;
        fprintf(stderr, "SDL_OpenAudio failed: %s (game runs muted)\n", SDL_GetError());
        dbg_log("audio_init: SDL_OpenAudio FAILED (%s)\n", SDL_GetError());
        return false;
    }

    g_audio_ready = 1;
    SDL_PauseAudio(0);
    dbg_log("audio_init: OK freq=%d format=0x%04x channels=%d samples=%d\n",
            have.freq, have.format, have.channels, have.samples);
    return true;
}

void audio_cleanup(void)
{
    if (g_audio_ready) {
        SDL_CloseAudio();
        g_audio_ready = 0;
    }
}

/* 內部共用：觸發一次性音效 */
static void audio_play(SfxKind kind, float freq, float gain, float seconds)
{
    if (!g_audio_ready) {
        return;
    }

    SDL_LockAudio();
    g_sfx_kind = kind;
    g_sfx_freq = freq;
    g_sfx_gain = gain;
    g_sfx_total = (Uint32)(AUDIO_RATE * seconds);
    if (g_sfx_total < 1) {
        g_sfx_total = 1;
    }
    g_sfx_left = g_sfx_total;
    g_phase = 0.0f;
    SDL_UnlockAudio();
}

void audio_play_shoot(void)
{
    audio_play(SFX_SHOOT, 800.0f, 0.08f, 0.10f);
}

void audio_play_explosion(void)
{
    audio_play(SFX_EXPLOSION, 180.0f, 0.40f, 0.35f);
}

void audio_play_boss_explosion(void)
{
    /* 低頻轟鳴 200→45Hz 掃描 + 雜訊碎片，0.8 秒、音量 0.55 */
    audio_play(SFX_BOOM, 200.0f, 0.55f, 0.80f);
}

void audio_play_powerup(void)
{
    /* 上升 chirp 600→1500Hz，0.12 秒 */
    audio_play(SFX_POWERUP, 600.0f, 0.20f, 0.12f);
}

void audio_play_stage_clear(void)
{
    /* 上升琶音 fanfare C5-E5-G5-C6，0.6 秒、音量 0.22 */
    audio_play(SFX_STAGE_CLEAR, 523.25f, 0.22f, 0.60f);
}

void audio_play_death(void)
{
    /* 方波下滑 500→60Hz + 雜訊，1.2 秒、音量 0.35 */
    audio_play(SFX_DEATH, 500.0f, 0.35f, 1.20f);
}

void audio_play_bgm(void)
{
    if (!g_audio_ready) return;
    SDL_LockAudio();
    g_bgm_on = 1;
    g_bgm_sample_pos = 0;
    g_phase_bass = 0.0f;
    SDL_UnlockAudio();
}

void audio_stop_bgm(void)
{
    SDL_LockAudio();
    g_bgm_on = 0;
    SDL_UnlockAudio();
}

/* 切換 BGM 風格：
 * BGM_STYLE_MENU：選單——較快、較明亮（Am-F-C-G）
 * BGM_STYLE_GAME：遊戲中——較慢、較輕柔（C-G-Am-F） */
void audio_set_bgm_style(int style)
{
    SDL_LockAudio();
    g_bgm_style = style;
    if (style == BGM_STYLE_GAME) {
        g_bgm_melody   = g_game_melody;
        g_bgm_bass     = g_game_bass;
        g_bgm_len      = GAME_LEN;
        g_bgm_step_len = (AUDIO_RATE * 2) / 5; /* 每步 0.4 秒，較慢 */
        g_melody_gain  = 0.05f;                /* 較輕，不擾亂玩家 */
        g_bass_gain    = 0.04f;
    } else {
        g_bgm_melody   = g_menu_melody;
        g_bgm_bass     = g_menu_bass;
        g_bgm_len      = MENU_LEN;
        g_bgm_step_len = AUDIO_RATE / 3;       /* 每步 0.3 秒 */
        g_melody_gain  = 0.10f;
        g_bass_gain    = 0.09f;
    }
    SDL_UnlockAudio();
}

/* =========================
 * 影片/資源
 * ========================= */

/* 載入資源紋理：先試相對路徑 relpath，再試 ../relpath，
 * 最後試 exe 所在資料夾（無論從哪裡啟動都找得到）。 */
static SDL_Texture *load_asset_tex(const char *relpath)
{
    SDL_Texture *tex;
    char path[512];

    SDL_snprintf(path, sizeof(path), "%s", relpath);
    tex = IMG_LoadTexture(g_renderer, path);
    if (!tex) {
        SDL_snprintf(path, sizeof(path), "../%s", relpath);
        tex = IMG_LoadTexture(g_renderer, path);
    }
#ifdef _WIN32
    /* 第三線：exe 所在資料夾（無論從哪裡啟動都找得到圖片）。
       注意：SDL 路徑要用 UTF-8，必須走寬字元再轉 UTF-8，
       否則中文資料夾名（如「初版雷霆戰機」）會變亂碼而載入失敗。 */
    if (!tex) {
        wchar_t wexe[MAX_PATH];
        if (GetModuleFileNameW(NULL, wexe, MAX_PATH)) {
            wchar_t *slash = wcsrchr(wexe, L'\\');
            if (slash) {
                *slash = L'\0';
                char utf8[MAX_PATH * 4];
                if (WideCharToMultiByte(CP_UTF8, 0, wexe, -1,
                                        utf8, sizeof(utf8), NULL, NULL) > 0) {
                    SDL_snprintf(path, sizeof(path), "%s/%s", utf8, relpath);
                    tex = IMG_LoadTexture(g_renderer, path);
                }
            }
        }
    }
#endif
    if (!tex) {
        fprintf(stderr, "IMG_LoadTexture failed for %s: %s\n",
                relpath, IMG_GetError());
    }
    return tex;
}

/* 載入 sprite（assets/sprites/ 下的 PNG） */
static SDL_Texture *load_sprite(const char *name)
{
    char relpath[288];
    SDL_snprintf(relpath, sizeof(relpath), "assets/sprites/%s", name);
    return load_asset_tex(relpath);
}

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

    /* 把視窗拉到最前面並取得鍵盤焦點 */
    SDL_RaiseWindow(g_window);

#ifdef _WIN32
    /* 停用輸入法（IME）：避免中文輸入法攔截 Space / P 等按鍵。
     * 這是「遊戲按鍵失效」最常見的原因。 */
    {
        SDL_SysWMinfo wmi;
        SDL_VERSION(&wmi.version);
        if (SDL_GetWindowWMInfo(g_window, &wmi) &&
            wmi.subsystem == SDL_SYSWM_WINDOWS) {
            HWND hwnd = (HWND)wmi.info.win.window;
            HIMC hPrev = ImmAssociateContext(hwnd, NULL);
            dbg_log("IME disabled for hwnd=%p (prev IMC=%p)\n",
                    (void *)hwnd, (void *)hPrev);
        } else {
            dbg_log("SDL_GetWindowWMInfo failed: %s\n", SDL_GetError());
        }
    }
#endif

    g_renderer = SDL_CreateRenderer(g_window, -1,
                                    SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!g_renderer) {
        g_renderer = SDL_CreateRenderer(g_window, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!g_renderer) {
        fprintf(stderr, "SDL_CreateRenderer failed: %s\n", SDL_GetError());
        return false;
    }

    /* 建立離線圖層（與視窗同尺寸），供「畫面震動」效果使用 */
    g_offscreen = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_ARGB8888,
                                    SDL_TEXTUREACCESS_TARGET,
                                    SCREEN_WIDTH, SCREEN_HEIGHT);
    if (!g_offscreen) {
        fprintf(stderr, "SDL_CreateTexture (offscreen) failed: %s (shake disabled)\n",
                SDL_GetError());
    }

    /* 初始化 SDL2_image 並載入所有 sprite（PNG） */
    if ((IMG_Init(IMG_INIT_PNG) & IMG_INIT_PNG) == 0) {
        fprintf(stderr, "IMG_Init failed: %s (sprites disabled)\n",
                IMG_GetError());
    } else {
        g_tex_player        = load_sprite("player.png");
        g_tex_bullet_player = load_sprite("bullet_player.png");
        g_tex_bullet_enemy  = load_sprite("bullet_enemy.png");
        g_tex_enemy_basic   = load_sprite("enemy_basic.png");
        g_tex_enemy_fast    = load_sprite("enemy_fast.png");
        g_tex_enemy_tank    = load_sprite("enemy_tank.png");
        g_tex_explosion     = load_sprite("explosion.png");
        {
            int i;
            char name[16];
            for (i = 0; i < TOTAL_STAGES; i++) {
                SDL_snprintf(name, sizeof(name), "boss%d.png", i);
                g_tex_boss[i] = load_sprite(name);
            }
        }
        /* 背景圖（載入失敗時 g_bg_tex 為 NULL，render_clear 會退回純色） */
        g_bg_tex = load_asset_tex("assets/bg.png");
        /* 神怒模式背景（載入失敗時 g_bg_god_tex 為 NULL，神怒模式退回一般背景） */
        g_bg_god_tex = load_asset_tex("assets/bg_god.png");
        /* ENRAGED/ANGRY 模式背景（載入失敗時退回一般背景） */
        g_bg_fire_tex = load_asset_tex("assets/bg_fire.png");
        g_bg_ice_tex = load_asset_tex("assets/bg_ice.png");
    }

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
    if (g_tex_player)        { SDL_DestroyTexture(g_tex_player);        g_tex_player = NULL; }
    if (g_tex_bullet_player) { SDL_DestroyTexture(g_tex_bullet_player); g_tex_bullet_player = NULL; }
    if (g_tex_bullet_enemy)  { SDL_DestroyTexture(g_tex_bullet_enemy);  g_tex_bullet_enemy = NULL; }
    if (g_tex_enemy_basic)   { SDL_DestroyTexture(g_tex_enemy_basic);   g_tex_enemy_basic = NULL; }
    if (g_tex_enemy_fast)    { SDL_DestroyTexture(g_tex_enemy_fast);    g_tex_enemy_fast = NULL; }
    if (g_tex_enemy_tank)    { SDL_DestroyTexture(g_tex_enemy_tank);    g_tex_enemy_tank = NULL; }
    if (g_tex_explosion)     { SDL_DestroyTexture(g_tex_explosion);     g_tex_explosion = NULL; }
    {
        int i;
        for (i = 0; i < TOTAL_STAGES; i++) {
            if (g_tex_boss[i]) { SDL_DestroyTexture(g_tex_boss[i]); g_tex_boss[i] = NULL; }
        }
    }
    if (g_bg_tex) { SDL_DestroyTexture(g_bg_tex); g_bg_tex = NULL; }
    if (g_bg_god_tex) { SDL_DestroyTexture(g_bg_god_tex); g_bg_god_tex = NULL; }
    if (g_bg_fire_tex) { SDL_DestroyTexture(g_bg_fire_tex); g_bg_fire_tex = NULL; }
    if (g_bg_ice_tex) { SDL_DestroyTexture(g_bg_ice_tex); g_bg_ice_tex = NULL; }

    /* 文字快取 */
    {
        int i;
        for (i = 0; i < TEXT_CACHE_SIZE; i++) {
            if (g_text_cache[i].tex) {
                SDL_DestroyTexture(g_text_cache[i].tex);
                g_text_cache[i].tex = NULL;
            }
        }
    }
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

        /* 記錄按鍵事件（僅初次按下/放開，不記系統重複） */
        if ((event.type == SDL_KEYDOWN || event.type == SDL_KEYUP) &&
            !event.key.repeat) {
            dbg_log("event=%-7s scancode=%-3d sym=%d\n",
                    (event.type == SDL_KEYDOWN) ? "KEYDOWN" : "KEYUP",
                    (int)event.key.keysym.scancode,
                    (int)event.key.keysym.sym);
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

/* 計算 sprite 貼入 rect 後的 dst 矩形（維持長寬比、置中） */
static void fit_sprite_dst(SDL_Texture *tex, Rect rect, SDL_Rect *dst)
{
    int tw = 0, th = 0;
    float scale;
    int dw, dh;
    SDL_Rect box;

    box.x = (int)rect.x;
    box.y = (int)rect.y;
    box.w = rect.w;
    box.h = rect.h;

    SDL_QueryTexture(tex, NULL, NULL, &tw, &th);
    if (tw <= 0 || th <= 0 || box.w <= 0 || box.h <= 0) {
        dst->x = box.x;
        dst->y = box.y;
        dst->w = box.w;
        dst->h = box.h;
        return;
    }

    if ((float)tw / (float)th > (float)box.w / (float)box.h) {
        scale = (float)box.h / (float)th;
    } else {
        scale = (float)box.w / (float)tw;
    }
    dw = (int)(tw * scale);
    dh = (int)(th * scale);
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;

    dst->x = box.x + (box.w - dw) / 2;
    dst->y = box.y + (box.h - dh) / 2;
    dst->w = dw;
    dst->h = dh;
}

/* 將 sprite 貼到 rect 內：維持長寬比、置中。
 * 若 texture 載入失敗，改畫色塊（fallback）。
 * 參數 rect 為遊戲內的 Rect（x/y 為 float），內部轉成 SDL_Rect。 */
static void draw_sprite_fitted(SDL_Texture *tex, Rect rect,
                               Uint8 r, Uint8 g, Uint8 b)
{
    SDL_Rect dst;

    if (!tex) {
        draw_rect(rect.x, rect.y, rect.w, rect.h, r, g, b);
        return;
    }

    fit_sprite_dst(tex, rect, &dst);
    SDL_RenderCopy(g_renderer, tex, NULL, &dst);
}

/* 從爆炸圖條取一格播放（9 格、每格 32x32） */
static void draw_explosion_frame(SDL_Texture *tex, Rect rect, int frame)
{
    SDL_Rect src, dst;

    if (!tex) {
        draw_rect(rect.x, rect.y, rect.w, rect.h, 255, 160, 40);
        return;
    }
    if (frame < 0) frame = 0;

    src.x = frame * EXPLOSION_FRAME_W;
    src.y = 0;
    src.w = EXPLOSION_FRAME_W;
    src.h = EXPLOSION_FRAME_W;
    dst.x = (int)rect.x;
    dst.y = (int)rect.y;
    dst.w = rect.w;
    dst.h = rect.h;
    SDL_RenderCopy(g_renderer, tex, &src, &dst);
}

static void draw_text(const char *text, int x, int y, int size,
                      Uint8 r, Uint8 g, Uint8 b, bool center)
{
    SDL_Surface *surf;
    SDL_Color color;
    SDL_Rect dst;
    TextCacheEntry *entry = NULL;
    int w, h;
    int i;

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

    g_text_clock++;

    /* 1. 在快取中尋找相同（文字、大小、顏色）的條目 */
    for (i = 0; i < TEXT_CACHE_SIZE; i++) {
        if (g_text_cache[i].tex &&
            g_text_cache[i].size == size &&
            g_text_cache[i].r == r &&
            g_text_cache[i].g == g &&
            g_text_cache[i].b == b &&
            strcmp(g_text_cache[i].text, text) == 0) {
            entry = &g_text_cache[i];
            break;
        }
    }

    /* 2. 未命中：點陣化文字、建立紋理、存入快取 */
    if (!entry) {
        SDL_Texture *tex;

        if (g_last_font_size != size) {
            TTF_SetFontSize(g_font, size);
            g_last_font_size = size;
        }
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

        /* 找空槽；若已滿則淘汰最久未使用的條目 */
        {
            int victim = -1;
            unsigned int oldest = 0xFFFFFFFFu;
            for (i = 0; i < TEXT_CACHE_SIZE; i++) {
                if (!g_text_cache[i].tex) {
                    victim = i;
                    break;
                }
                if (g_text_cache[i].used < oldest) {
                    oldest = g_text_cache[i].used;
                    victim = i;
                }
            }
            if (victim < 0) {
                victim = 0;
            }
            if (g_text_cache[victim].tex) {
                SDL_DestroyTexture(g_text_cache[victim].tex);
            }
            entry = &g_text_cache[victim];
            SDL_snprintf(entry->text, sizeof(entry->text), "%s", text);
            entry->size = size;
            entry->r = r;
            entry->g = g;
            entry->b = b;
            entry->tex = tex;
            entry->w = w;
            entry->h = h;
        }
    }

    entry->used = g_text_clock;
    w = entry->w;
    h = entry->h;

    if (center) {
        x -= w / 2;
    }

    dst.x = x;
    dst.y = y;
    dst.w = w;
    dst.h = h;
    SDL_RenderCopy(g_renderer, entry->tex, NULL, &dst);
}

/* =========================
 * 渲染
 * ========================= */

void render_clear(int stage, BossMode mode)
{
    /* 神怒模式：繪製「機械要塞決戰」背景圖（載入失敗時退回一般背景/純色） */
    if (mode == BOSS_MODE_GOD_ANGER && g_bg_god_tex) {
        SDL_RenderClear(g_renderer);
        SDL_RenderCopy(g_renderer, g_bg_god_tex, NULL, NULL);
        return;
    }

    /* ENRAGED 模式：繪製「熔岩烈焰」背景圖（載入失敗時退回一般背景/純色） */
    if (mode == BOSS_MODE_ENRAGED && g_bg_fire_tex) {
        SDL_RenderClear(g_renderer);
        SDL_RenderCopy(g_renderer, g_bg_fire_tex, NULL, NULL);
        return;
    }

    /* ANGRY 模式：繪製「冰霜星環」背景圖（載入失敗時退回一般背景/純色） */
    if (mode == BOSS_MODE_ANGRY && g_bg_ice_tex) {
        SDL_RenderClear(g_renderer);
        SDL_RenderCopy(g_renderer, g_bg_ice_tex, NULL, NULL);
        return;
    }

    /* 有背景圖：直接繪製全螢幕背景圖 */
    if (g_bg_tex) {
        SDL_RenderClear(g_renderer);
        SDL_RenderCopy(g_renderer, g_bg_tex, NULL, NULL);
        return;
    }

    /* 無背景圖：每關不同純色調（皆為暗色，確保sprite和星空清楚可見） */
    Uint8 r = 10, g = 10, b = 30;
    switch (stage) {
        case 1:  r = 12; g = 26; b = 66; break;  /* 第 1 關：藍天 */
        case 2:  r = 66; g = 30; b = 16; break;  /* 第 2 關：黃昏 */
        case 3:  r = 42; g = 12; b = 66; break;  /* 第 3 關：深紫 */
        case 4:  r = 10; g = 50; b = 46; break;  /* 第 4 關：暗青 */
        case 5:  r = 58; g = 10; b = 18; break;  /* 第 5 關：暗紅 */
        default: break;
    }
    SDL_SetRenderDrawColor(g_renderer, r, g, b, 255);
    SDL_RenderClear(g_renderer);
}

void render_present(void)
{
    SDL_RenderPresent(g_renderer);
}

/* --- 畫面震動：把場景先畫到離線圖層，再帶偏移貼回視窗 --- */
bool render_shake_begin(void)
{
    if (!g_offscreen) {
        return false;               /* 離線圖層建立失敗 → 不震動 */
    }
    if (SDL_SetRenderTarget(g_renderer, g_offscreen) != 0) {
        return false;
    }
    return true;
}

void render_shake_end(int dx, int dy)
{
    SDL_Rect dst;
    if (!g_offscreen) {
        return;
    }
    SDL_SetRenderTarget(g_renderer, NULL);
    /* 先填黑，避免震動時邊緣出現殘影 */
    SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 255);
    SDL_RenderClear(g_renderer);
    dst.x = dx;
    dst.y = dy;
    dst.w = SCREEN_WIDTH;
    dst.h = SCREEN_HEIGHT;
    SDL_RenderCopy(g_renderer, g_offscreen, NULL, &dst);
}

/* --- 星空背景 --- */
void render_starfield(const Star stars[], int count)
{
    int i;
    for (i = 0; i < count; i++) {
        const Star *s = &stars[i];
        SDL_Rect r;
        r.x = (int)s->x;
        r.y = (int)s->y;
        r.w = s->size;
        r.h = s->size;
        SDL_SetRenderDrawColor(g_renderer,
                               s->brightness, s->brightness,
                               (Uint8)(s->brightness + 40), 255);
        SDL_RenderFillRect(g_renderer, &r);
    }
}

/* --- 血條 --- */
void render_hp_bar(float x, float y, float w, float h, int hp, int max_hp)
{
    SDL_Rect bg, fg;
    float ratio;
    Uint8 r, g, b;

    if (max_hp <= 0) return;
    ratio = (float)hp / (float)max_hp;
    if (ratio < 0) ratio = 0;
    if (ratio > 1) ratio = 1;

    /* 背景（深灰） */
    bg.x = (int)x;
    bg.y = (int)y;
    bg.w = (int)w;
    bg.h = (int)h;
    SDL_SetRenderDrawColor(g_renderer, 60, 60, 60, 255);
    SDL_RenderFillRect(g_renderer, &bg);

    /* 前景（綠→黃→紅，平滑過渡） */
    fg.x = (int)x;
    fg.y = (int)y;
    fg.w = (int)(w * ratio);
    fg.h = (int)h;

    if (ratio > 0.5f) {
        /* 綠→黃：ratio 1.0→0.5 */
        float t = (ratio - 0.5f) * 2.0f;  /* 0.0→1.0 */
        r = (Uint8)(220 - 140 * t);       /* 220→80 */
        g = (Uint8)(200 + 20 * t);        /* 200→220 */
        b = (Uint8)(60 + 20 * t);         /* 60→80 */
    } else {
        /* 黃→紅：ratio 0.5→0.0 */
        float t = ratio * 2.0f;           /* 0.0→1.0 */
        r = 220;
        g = (Uint8)(60 + 140 * t);        /* 60→200 */
        b = 60;
    }
    SDL_SetRenderDrawColor(g_renderer, r, g, b, 255);
    SDL_RenderFillRect(g_renderer, &fg);

    /* 邊框 */
    SDL_SetRenderDrawColor(g_renderer, 200, 200, 200, 255);
    SDL_RenderDrawRect(g_renderer, &bg);
}

void render_player(const Player *player, int hit_timer, int invincible_timer)
{
    if (!player->alive) {
        return;
    }

    /* 無敵或受擊後閃爍：每 4 幀切換可見性 */
    bool flash_on = true;
    if (hit_timer > 0 || invincible_timer > 0) {
        flash_on = ((hit_timer + invincible_timer) / 4) % 2 == 0;
    }

    if (flash_on) {
        if (g_tex_player) {
            draw_sprite_fitted(g_tex_player, player->rect, 255, 255, 255);
        } else {
            /* fallback：無圖片時畫簡易戰機 */
            draw_rect(player->rect.x, player->rect.y,
                      player->rect.w, player->rect.h, 60, 160, 255);
            draw_rect(player->rect.x + player->rect.w / 2.0f - 4,
                      player->rect.y + 4, 8, 8, 200, 230, 255);
        }
    }

    /* 血條：顯示在玩家頭頂（不閃爍，always 可見） */
    render_hp_bar(player->rect.x, player->rect.y - 10,
                  player->rect.w, 6, player->hp, PLAYER_MAX_HP);
}

void render_bullets(const Bullet bullets[], int count)
{
    int i;
    SDL_Rect r;
    SDL_Rect core;

    for (i = 0; i < count; i++) {
        const Bullet *b = &bullets[i];
        if (!b->active) {
            continue;
        }

        /* convert game Rect to SDL_Rect */
        core.x = (int)b->rect.x;
        core.y = (int)b->rect.y;
        core.w = b->rect.w;
        core.h = b->rect.h;

        if (b->owner == BULLET_OWNER_PLAYER) {
            /* 玩家子彈：青色能量光束 + 光暈 */
            SDL_SetRenderDrawBlendMode(g_renderer, SDL_BLENDMODE_BLEND);

            /* 外層光暈（半透明） */
            r = core;
            r.x -= 3;
            r.y -= 2;
            r.w += 6;
            r.h += 4;
            SDL_SetRenderDrawColor(g_renderer, 0, 200, 255, 60);
            SDL_RenderFillRect(g_renderer, &r);

            /* 中層光暈 */
            r = core;
            r.x -= 1;
            r.y -= 1;
            r.w += 2;
            r.h += 2;
            SDL_SetRenderDrawColor(g_renderer, 100, 230, 255, 120);
            SDL_RenderFillRect(g_renderer, &r);

            /* 核心（亮青色） */
            SDL_SetRenderDrawColor(g_renderer, 180, 255, 255, 255);
            SDL_RenderFillRect(g_renderer, &core);

            /* 白色高光中心 */
            r = core;
            r.x += r.w / 4;
            r.y += r.h / 4;
            r.w /= 2;
            r.h /= 2;
            SDL_SetRenderDrawColor(g_renderer, 255, 255, 255, 255);
            SDL_RenderFillRect(g_renderer, &r);

            SDL_SetRenderDrawBlendMode(g_renderer, SDL_BLENDMODE_NONE);
        } else {
            /* 敵方子彈：紅/橘色能量球 + 光暈 */
            SDL_SetRenderDrawBlendMode(g_renderer, SDL_BLENDMODE_BLEND);

            /* 外層光暈 */
            r = core;
            r.x -= 4;
            r.y -= 4;
            r.w += 8;
            r.h += 8;
            SDL_SetRenderDrawColor(g_renderer, 255, 80, 30, 50);
            SDL_RenderFillRect(g_renderer, &r);

            /* 中層 */
            r = core;
            r.x -= 2;
            r.y -= 2;
            r.w += 4;
            r.h += 4;
            SDL_SetRenderDrawColor(g_renderer, 255, 120, 50, 100);
            SDL_RenderFillRect(g_renderer, &r);

            /* 核心（紅橘色） */
            SDL_SetRenderDrawColor(g_renderer, 255, 160, 60, 255);
            SDL_RenderFillRect(g_renderer, &core);

            /* 黃色高光中心 */
            r = core;
            r.x += r.w / 3;
            r.y += r.h / 3;
            r.w /= 3;
            r.h /= 3;
            SDL_SetRenderDrawColor(g_renderer, 255, 255, 100, 255);
            SDL_RenderFillRect(g_renderer, &r);

            SDL_SetRenderDrawBlendMode(g_renderer, SDL_BLENDMODE_NONE);
        }
    }
}

void render_lasers(const Laser lasers[], int count)
{
    int i;
    static int laser_frame = 0;   /* 警告線閃爍用計數 */
    SDL_Rect r;

    laser_frame++;

    for (i = 0; i < count; i++) {
        const Laser *l = &lasers[i];
        int lx, lw;
        if (!l->active) {
            continue;
        }
        lx = (int)l->x - l->width / 2;
        lw = l->width;

        if (l->state == 0) {
            /* 警告階段：細閃爍預覽線（每 6 幀閃一次） */
            if ((laser_frame / 6) % 2 == 0) {
                SDL_SetRenderDrawBlendMode(g_renderer, SDL_BLENDMODE_BLEND);
                r.x = (int)l->x - 1;
                r.y = (int)l->y_top;
                r.w = 2;
                r.h = SCREEN_HEIGHT - (int)l->y_top;
                SDL_SetRenderDrawColor(g_renderer, l->r, l->g, l->b, 140);
                SDL_RenderFillRect(g_renderer, &r);
                SDL_SetRenderDrawBlendMode(g_renderer, SDL_BLENDMODE_NONE);
            }
        } else {
            /* 發射階段：外暈 + 主光束 + 白熱核心（疊加混合發光） */
            SDL_SetRenderDrawBlendMode(g_renderer, SDL_BLENDMODE_ADD);

            /* 外層光暈（2.2 倍寬、半透明） */
            r.x = lx - lw;
            r.y = (int)l->y_top;
            r.w = lw * 3;
            r.h = SCREEN_HEIGHT - (int)l->y_top;
            SDL_SetRenderDrawColor(g_renderer, l->r / 3, l->g / 3, l->b / 3, 70);
            SDL_RenderFillRect(g_renderer, &r);

            /* 主光束 */
            r.x = lx;
            r.w = lw;
            SDL_SetRenderDrawColor(g_renderer, l->r, l->g, l->b, 220);
            SDL_RenderFillRect(g_renderer, &r);

            /* 白熱核心（1/3 寬） */
            r.x = lx + lw / 3;
            r.w = lw / 3;
            SDL_SetRenderDrawColor(g_renderer, 255, 255, 255, 255);
            SDL_RenderFillRect(g_renderer, &r);

            SDL_SetRenderDrawBlendMode(g_renderer, SDL_BLENDMODE_NONE);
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
            draw_sprite_fitted(g_tex_enemy_fast, e->rect, 255, 90, 90);
        } else if (e->type == ENEMY_TYPE_TANK) {
            draw_sprite_fitted(g_tex_enemy_tank, e->rect, 150, 60, 200);
        } else {
            draw_sprite_fitted(g_tex_enemy_basic, e->rect, 200, 60, 60);
        }
        /* 血條：顯示在敵機上方（always 顯示） */
        render_hp_bar(e->rect.x, e->rect.y - 8, e->rect.w, 5,
                      e->hp, e->max_hp);
    }
}

/* --- 道具渲染 --- */
/* ---------- 道具寶珠繪製 helper ---------- */
/* 填實圓：圓心 (cx,cy)、半徑 radius、alpha 透明度 */
static void draw_filled_circle(int cx, int cy, int radius, int alpha,
                               Uint8 r, Uint8 g, Uint8 b)
{
    int dy, dx;
    if (radius < 0) return;
    SDL_SetRenderDrawColor(g_renderer, r, g, b, (Uint8)alpha);
    for (dy = -radius; dy <= radius; dy++) {
        dx = (int)sqrtf((float)(radius * radius - dy * dy));
        SDL_RenderDrawLine(g_renderer, cx - dx, cy + dy, cx + dx, cy + dy);
    }
}

/* 圓環（邊框）：半徑 radius、粗 thickness */
static void draw_circle_ring(int cx, int cy, int radius, int thickness,
                             Uint8 r, Uint8 g, Uint8 b)
{
    int t;
    SDL_SetRenderDrawColor(g_renderer, r, g, b, 255);
    for (t = 0; t < thickness; t++) {
        int dy, dx;
        int rad = radius - t;
        if (rad < 0) break;
        for (dy = -rad; dy <= rad; dy++) {
            dx = (int)sqrtf((float)(rad * rad - dy * dy));
            SDL_RenderDrawLine(g_renderer, cx - dx, cy + dy, cx + dx, cy + dy);
        }
    }
}

/* 粗線：沿 (x0,y0)->(x1,y1) 點綴 t×t 方塊，形成有粗細的線 */
static void draw_thick_line(int x0, int y0, int x1, int y1, int t,
                            Uint8 r, Uint8 g, Uint8 b)
{
    int dx = x1 - x0, dy = y1 - y0;
    int steps = (abs(dx) > abs(dy)) ? abs(dx) : abs(dy);
    int i;
    SDL_Rect dot;
    SDL_SetRenderDrawColor(g_renderer, r, g, b, 255);
    if (steps <= 0) {
        dot.x = x0 - t / 2; dot.y = y0 - t / 2; dot.w = t; dot.h = t;
        SDL_RenderFillRect(g_renderer, &dot);
        return;
    }
    for (i = 0; i <= steps; i++) {
        int x = x0 + dx * i / steps;
        int y = y0 + dy * i / steps;
        dot.x = x - t / 2;
        dot.y = y - t / 2;
        dot.w = t;
        dot.h = t;
        SDL_RenderFillRect(g_renderer, &dot);
    }
}

void render_powerups(const PowerUp powerups[], int count)
{
    int i;
    for (i = 0; i < count; i++) {
        const PowerUp *p = &powerups[i];
        int cx, cy, rad;
        Uint8 br, bg, bb;   /* 寶珠主色 */
        Uint8 rr, rg, rb;   /* 邊框亮色 */
        if (!p->active) {
            continue;
        }
        cx  = (int)(p->rect.x + p->rect.w / 2.0f);
        cy  = (int)(p->rect.y + p->rect.h / 2.0f);
        rad = (p->rect.w < p->rect.h ? p->rect.w : p->rect.h) / 2;
        if (rad > 15) rad = 15;

        /* 依類型決定寶珠配色（主色 + 亮邊） */
        switch (p->type) {
            case POWERUP_FIRE:       br=255; bg=140; bb=40;  rr=255; rg=210; rb=90;  break; /* 橘：火力 */
            case POWERUP_BOMB:       br=225; bg=50;  bb=50;  rr=255; rg=130; rb=130; break; /* 紅：炸彈 */
            case POWERUP_INVINCIBLE: br=55;  bg=150; bb=255; rr=150; rg=215; rb=255; break; /* 藍：無敵 */
            case POWERUP_HEAL:       br=45;  bg=195; bb=90;  rr=140; rg=240; rb=170; break; /* 綠：回血 */
            default:                 br=255; bg=255; bb=255; rr=255; rg=255; rb=255; break;
        }

        /* 1. 寶珠主體（填實圓） */
        draw_filled_circle(cx, cy, rad, 255, br, bg, bb);
        /* 2. 外圈亮色邊框 */
        draw_circle_ring(cx, cy, rad, 2, rr, rg, rb);
        /* 3. 左上方高光（半透明白，做出立體感） */
        SDL_SetRenderDrawBlendMode(g_renderer, SDL_BLENDMODE_BLEND);
        draw_filled_circle(cx - rad / 3, cy - rad / 3, rad / 3, 110, 255, 255, 255);
        SDL_SetRenderDrawBlendMode(g_renderer, SDL_BLENDMODE_NONE);

        /* 4. 中央符號（依類型） */
        switch (p->type) {
            case POWERUP_HEAL: {
                /* 白色十字（回血） */
                SDL_Rect v = { cx - 2, cy - 7, 4, 14 };
                SDL_Rect h = { cx - 7, cy - 2, 14, 4 };
                SDL_SetRenderDrawColor(g_renderer, 255, 255, 255, 255);
                SDL_RenderFillRect(g_renderer, &v);
                SDL_RenderFillRect(g_renderer, &h);
                break;
            }
            case POWERUP_BOMB: {
                /* 炸彈：深色彈體 + 引信 + 黃色火花 */
                draw_filled_circle(cx, cy + 1, 6, 255, 35, 35, 42);   /* 彈體 */
                draw_filled_circle(cx - 2, cy, 2, 255, 95, 95, 105);  /* 彈體高光 */
                draw_thick_line(cx + 2, cy - 4, cx + 5, cy - 8, 2, 200, 200, 200); /* 引信 */
                draw_filled_circle(cx + 5, cy - 8, 2, 255, 255, 220, 0);           /* 火花 */
                break;
            }
            case POWERUP_INVINCIBLE: {
                /* 白色盾牌（無敵）：逐列掃描，上寬下尖 */
                static const int shield_hw[16] = {
                    4, 6, 6, 6, 6, 6, 6, 6,   /* dy = -8 .. -1 */
                    5, 4, 3, 2, 1, 0, 0, 0    /* dy =  0 ..  7 */
                };
                int dy;
                SDL_SetRenderDrawColor(g_renderer, 255, 255, 255, 255);
                for (dy = -8; dy <= 7; dy++) {
                    int hw = shield_hw[dy + 8];
                    if (hw > 0) {
                        SDL_RenderDrawLine(g_renderer, cx - hw, cy + dy, cx + hw, cy + dy);
                    }
                }
                break;
            }
            case POWERUP_FIRE: {
                /* 黃色閃電（火力提升／加彈道）：粗線折線 */
                int t = 4;
                draw_thick_line(cx + 3, cy - 8, cx - 3, cy - 1, t, 255, 235, 80);
                draw_thick_line(cx - 3, cy - 1, cx + 2, cy - 1, t, 255, 235, 80);
                draw_thick_line(cx + 2, cy - 1, cx - 2, cy + 8, t, 255, 235, 80);
                break;
            }
            default:
                break;
        }
    }
}

/* --- Boss 渲染（依關卡使用對應圖片） --- */
void render_boss(const Boss *boss, int stage, BossMode mode)
{
    SDL_Texture *tex = NULL;
    SDL_Rect bg, fg;
    float ratio;
    int fw;

    if (!boss->active) {
        return;
    }

    if (stage >= 1 && stage <= TOTAL_STAGES) {
        tex = g_tex_boss[stage - 1];
    }

    /* Boss 模式光效：每個模式的 Boss 都有對應顏色的亮光
     * 憤怒 = 紅色亮光、激怒 = 黃色亮光、神怒 = 白色亮光 */
    {
        int aura_r = 0, aura_g = 0, aura_b = 0;        /* 光暈顏色 */
        int tint_r = 255, tint_g = 255, tint_b = 255; /* 圖案染色 */
        int white_glow = 0;                           /* 加亮白光（神怒） */

        switch (mode) {
            case BOSS_MODE_ANGRY:
                /* 憤怒模式：紅色亮光 */
                aura_r = 255; aura_g = 40; aura_b = 40;
                tint_r = 255; tint_g = 160; tint_b = 160;
                break;
            case BOSS_MODE_ENRAGED:
                /* 激怒模式：黃色亮光 */
                aura_r = 255; aura_g = 220; aura_b = 60;
                tint_r = 255; tint_g = 245; tint_b = 150;
                break;
            case BOSS_MODE_GOD_ANGER:
                /* 神怒模式：白色亮光（加亮混合） */
                aura_r = 255; aura_g = 255; aura_b = 255;
                white_glow = 1;
                break;
            case BOSS_MODE_NORMAL:
            default:
                /* 普通模式：無光效 */
                break;
        }

        /* 1. 放射光暈：Boss 周圍多層半透明圓形（畫在圖案後方形成光環） */
        if (aura_r > 0) {
            int cx = (int)(boss->rect.x + boss->rect.w / 2.0f);
            int cy = (int)(boss->rect.y + boss->rect.h / 2.0f);
            int max_rad = (boss->rect.w > boss->rect.h ? boss->rect.w : boss->rect.h) / 2 + 18;
            int i;
            SDL_SetRenderDrawBlendMode(g_renderer, SDL_BLENDMODE_BLEND);
            for (i = 5; i >= 0; i--) {
                int rad = max_rad - i * (max_rad / 7);
                int alpha = 10 + (5 - i) * 9;   /* 外圈淡、內圈亮 */
                if (rad < 1) rad = 1;
                draw_filled_circle(cx, cy, rad, alpha, aura_r, aura_g, aura_b);
            }
            SDL_SetRenderDrawBlendMode(g_renderer, SDL_BLENDMODE_NONE);
        }

        /* 2. 圖案本體：套用模式染色（保留原始圖案細節） */
        if (tex) {
            SDL_SetTextureColorMod(tex, (Uint8)tint_r, (Uint8)tint_g, (Uint8)tint_b);
        }
        draw_sprite_fitted(tex, boss->rect, 160, 30, 30);
        if (tex) {
            SDL_SetTextureColorMod(tex, 255, 255, 255);  /* 還原顏色，避免影響其他繪製 */
        }

        /* 3. 神怒模式：再用加亮混合（ADD）畫一次，讓全身發出白光 */
        if (white_glow && tex) {
            SDL_Rect dst;
            fit_sprite_dst(tex, boss->rect, &dst);
            SDL_SetRenderDrawBlendMode(g_renderer, SDL_BLENDMODE_ADD);
            SDL_RenderCopy(g_renderer, tex, NULL, &dst);
            SDL_SetRenderDrawBlendMode(g_renderer, SDL_BLENDMODE_NONE);
        }
    }

    /* Boss 血條：畫在視窗最頂端（街機風格）
     * 深紅底色 + 亮紅前景，寬度 = hp / max_hp */
    bg.x = 0;
    bg.y = 0;
    bg.w = SCREEN_WIDTH;
    bg.h = 12;
    SDL_SetRenderDrawColor(g_renderer, 70, 0, 0, 255);   /* 深紅底 */
    SDL_RenderFillRect(g_renderer, &bg);

    ratio = (float)boss->hp / (float)boss->max_hp;
    if (ratio < 0) ratio = 0;
    if (ratio > 1) ratio = 1;
    fw = (int)(SCREEN_WIDTH * ratio);
    fg.x = 0;
    fg.y = 0;
    fg.w = fw;
    fg.h = 12;
    SDL_SetRenderDrawColor(g_renderer, 255, 40, 40, 255); /* 亮紅前景 */
    SDL_RenderFillRect(g_renderer, &fg);

    /* 白色邊框 */
    SDL_SetRenderDrawColor(g_renderer, 255, 255, 255, 255);
    SDL_RenderDrawRect(g_renderer, &bg);
}

void render_explosions(const Explosion explosions[], int count)
{
    int i;
    for (i = 0; i < count; i++) {
        const Explosion *ex = &explosions[i];
        if (!ex->active) {
            continue;
        }
        draw_explosion_frame(g_tex_explosion, ex->rect, ex->frame);
    }
}

void render_hud(const Game *game)
{
    char buf[64];

    SDL_snprintf(buf, sizeof(buf), "SCORE %d", game->player.score);
    draw_text(buf, 10, 22, 20, 255, 255, 255, false);

    SDL_snprintf(buf, sizeof(buf), "HI %d", game->high_score);
    draw_text(buf, 10, 46, 16, 200, 200, 100, false);

    /* 火力等級 */
    SDL_snprintf(buf, sizeof(buf), "FIRE Lv%d", game->fire_level);
    draw_text(buf, SCREEN_WIDTH - 120, 46, 14, 255, 180, 80, false);

    /* 關卡編號（畫面上方中央） */
    SDL_snprintf(buf, sizeof(buf), "STAGE %d / %d", game->stage, TOTAL_STAGES);
    draw_text(buf, SCREEN_WIDTH / 2, 22, 18, 120, 220, 255, true);

    /* 無敵計時 */
    if (game->invincible_timer > 0) {
        SDL_snprintf(buf, sizeof(buf), "INVINCIBLE %d",
                     game->invincible_timer / 60 + 1);
        draw_text(buf, SCREEN_WIDTH / 2, 70, 16, 80, 200, 255, true);
    }

    /* 黃色警告圖示：Boss 出現前 10 秒顯示，提醒玩家準備
     * （最後 1.5 秒由紅色 WARNING 接管；過場動畫期間不顯示） */
    if (game->state != GAME_STATE_STAGE_CLEAR &&
        game->boss_spawn_timer >= BOSS_SPAWN_INTERVAL - BOSS_PREPARE_WARNING_TIME &&
        !game->boss.active && game->boss_warning_timer <= 0) {
        int cx = SCREEN_WIDTH / 2;
        int ty = 56;

        /* 閃爍的黃色警告三角形 + 驚嘆號 */
        if ((game->frame_count / 20) % 2 == 0) {
            SDL_SetRenderDrawColor(g_renderer, 255, 210, 0, 255);
            SDL_RenderDrawLine(g_renderer, cx, ty, cx - 22, ty + 36);
            SDL_RenderDrawLine(g_renderer, cx, ty, cx + 22, ty + 36);
            SDL_RenderDrawLine(g_renderer, cx - 22, ty + 36, cx + 22, ty + 36);
            draw_text("!", cx, ty + 8, 24, 255, 210, 0, true);
        }
        draw_text("BOSS INCOMING", cx, ty + 42, 16, 255, 210, 0, true);
    }

    /* Boss 警告：畫面最上方閃爍大字 + 深紅邊框 + 滿屏紅光（強化危機感） */
    if (game->boss_warning_timer > 0) {
        if ((game->boss_warning_timer / 15) % 2 == 0) {
            /* 深紅大字（帶陰影，更有壓迫感） */
            draw_text("WARNING!", SCREEN_WIDTH / 2 + 2, 92, 36, 100, 0, 0, true);
            draw_text("WARNING!", SCREEN_WIDTH / 2, 90, 36, 255, 0, 0, true);
            draw_text("BOSS APPROACHING", SCREEN_WIDTH / 2, 130, 20, 255, 80, 80, true);

            /* 深紅警示邊框（加粗：6 層 + 亮紅外框） */
            {
                SDL_Rect border = { 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT };
                SDL_SetRenderDrawColor(g_renderer, 180, 0, 0, 255);
                for (int t = 0; t < 6; t++) {
                    SDL_Rect r = border;
                    r.x += t; r.y += t;
                    r.w -= 2 * t; r.h -= 2 * t;
                    SDL_RenderDrawRect(g_renderer, &r);
                }
                SDL_SetRenderDrawColor(g_renderer, 255, 0, 0, 255);
                SDL_RenderDrawRect(g_renderer, &border);
            }

            /* 滿屏深紅閃光（危機感） */
            {
                SDL_Rect full = { 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT };
                SDL_SetRenderDrawBlendMode(g_renderer, SDL_BLENDMODE_BLEND);
                SDL_SetRenderDrawColor(g_renderer, 130, 0, 0, 55);
                SDL_RenderFillRect(g_renderer, &full);
                SDL_SetRenderDrawBlendMode(g_renderer, SDL_BLENDMODE_NONE);
            }
        }
    }

    if (game->state == GAME_STATE_PAUSED) {
        draw_text("PAUSED", SCREEN_WIDTH / 2, SCREEN_HEIGHT / 2, 32,
                  255, 255, 255, true);
    }
}

void render_menu(const Game *game)
{
    char buf[128];
    const char *mode_names[] = {"NORMAL", "ANGRY", "ENRAGED", "GOD ANGER"};
    const char *mode_desc[] = {
        "ATK 25, normal stats",
        "ATK 40, SPD x1.1, HP x2, SIZE x1.2, RED glow",
        "ATK 55, SPD x1.2, HP x3, SIZE x1.5, YELLOW glow",
        "ATK 70, SPD x1.3, HP x5, SIZE x2, WHITE glow"
    };
    int i, y;
    /* 用時間當動畫時鐘：選單狀態 frame_count 不會累加，SDL_GetTicks 任何狀態都前進 */
    unsigned int f = (unsigned int)(SDL_GetTicks() / 16);

    /* ===== 1. 背景：各模式專用背景圖（神怒/烈焰/冰霜/普通太空圖），否則深空漸層 ===== */
    if (game->boss_mode == BOSS_MODE_GOD_ANGER && g_bg_god_tex) {
        SDL_RenderClear(g_renderer);
        SDL_RenderCopy(g_renderer, g_bg_god_tex, NULL, NULL);
    } else if (game->boss_mode == BOSS_MODE_ENRAGED && g_bg_fire_tex) {
        SDL_RenderClear(g_renderer);
        SDL_RenderCopy(g_renderer, g_bg_fire_tex, NULL, NULL);
    } else if (game->boss_mode == BOSS_MODE_ANGRY && g_bg_ice_tex) {
        SDL_RenderClear(g_renderer);
        SDL_RenderCopy(g_renderer, g_bg_ice_tex, NULL, NULL);
    } else if (game->boss_mode == BOSS_MODE_NORMAL && g_bg_tex) {
        SDL_RenderClear(g_renderer);
        SDL_RenderCopy(g_renderer, g_bg_tex, NULL, NULL);
    } else {
        for (y = 0; y < SCREEN_HEIGHT; y += 8) {
            float t = (float)y / (float)SCREEN_HEIGHT;
            SDL_Rect band = { 0, y, SCREEN_WIDTH, 8 };
            SDL_SetRenderDrawColor(g_renderer,
                (Uint8)(12 - 10 * t),
                (Uint8)(16 - 14 * t),
                (Uint8)(48 - 40 * t), 255);
            SDL_RenderFillRect(g_renderer, &band);
        }

        /* ===== 2. 三層滾動星空（遠/中/近不同速度與亮度，營造飛行感） ===== */
        for (i = 0; i < 96; i++) {
            int layer = i % 3;                 /* 0=遠 1=中 2=近 */
            int speed = 1 + layer;             /* 遠星慢、近星快 */
            int size  = 1 + layer;
            int sx = (i * 97 + layer * 31) % SCREEN_WIDTH;
            int sy = ((i * 57 + layer * 13) + (int)f * speed) % SCREEN_HEIGHT;
            int bright = 80 + layer * 55 + (int)((i * 13 + f / 9) % 40);  /* 閃爍 */
            SDL_Rect star = { sx, sy, size, size };
            SDL_SetRenderDrawColor(g_renderer,
                (Uint8)bright, (Uint8)bright,
                (Uint8)(bright + 25 > 255 ? 255 : bright + 25), 255);
            SDL_RenderFillRect(g_renderer, &star);
        }
    }

    /* ===== 3. 兩架敵機在背景緩慢下墜（戰爭氛圍） ===== */
    if (g_tex_enemy_basic) {
        Rect e1 = { 52.0f,  (float)(((int)f * 2) % (SCREEN_HEIGHT + 60)) - 30.0f, 26, 26 };
        Rect e2 = { 402.0f, (float)((((int)f + 130) * 2) % (SCREEN_HEIGHT + 60)) - 30.0f, 26, 26 };
        draw_sprite_fitted(g_tex_enemy_basic, e1, 130, 70, 70);
        draw_sprite_fitted(g_tex_enemy_basic, e2, 130, 70, 70);
    }

    /* ===== 4. 標題：陰影 + 主體 + 副標題 ===== */
    draw_text("THUNDER FIGHTER", SCREEN_WIDTH / 2 + 2, 42, 40, 15, 35, 85, true);
    draw_text("THUNDER FIGHTER", SCREEN_WIDTH / 2, 40, 40, 130, 215, 255, true);
    draw_text("- SPACE BATTLE -", SCREEN_WIDTH / 2, 92, 16, 255, 205, 90, true);
    /* 副標題兩側裝飾線 */
    draw_rect(70, 100, 90, 2, 90, 120, 180);
    draw_rect(320, 100, 90, 2, 90, 120, 180);

    /* ===== 5. 玩家戰機：浮動動畫 + 引擎火焰 ===== */
    {
        float ship_y = 118.0f + sinf(f * 0.05f) * 6.0f;
        Rect ship = { SCREEN_WIDTH / 2 - 32.0f, ship_y, 64, 64 };

        /* 引擎火焰（閃爍，畫在戰機下方、由戰機圖遮住頂端） */
        int fl = 10 + (int)(f % 7);
        draw_rect(SCREEN_WIDTH / 2 - 5, ship_y + 60, 10, fl, 255, 150, 40);
        draw_rect(SCREEN_WIDTH / 2 - 3, ship_y + 60, 6, fl - 4, 255, 230, 130);
        draw_rect(SCREEN_WIDTH / 2 - 1, ship_y + 60, 2, fl - 8, 255, 255, 220);

        if (g_tex_player) {
            draw_sprite_fitted(g_tex_player, ship, 255, 255, 255);
        }
    }

    /* ===== 6. BOSS 模式選擇：卡片式 ===== */
    draw_text("--- BOSS MODE ---", SCREEN_WIDTH / 2, 212, 16, 140, 160, 200, true);

    for (i = 0; i < BOSS_MODE_COUNT; i++) {
        int card_y = 240 + i * 62;
        bool selected = (game->boss_mode == (BossMode)i);
        SDL_Rect card = { 50, card_y, 380, 54 };

        /* 卡片底色與邊框 */
        if (selected) {
            SDL_SetRenderDrawColor(g_renderer, 46, 38, 12, 255);
            SDL_RenderFillRect(g_renderer, &card);
            SDL_SetRenderDrawColor(g_renderer, 255, 210, 80, 255);
            SDL_RenderDrawRect(g_renderer, &card);
            /* 外圈光暈 */
            SDL_Rect glow = { card.x - 3, card.y - 3, card.w + 6, card.h + 6 };
            SDL_SetRenderDrawColor(g_renderer, 150, 110, 30, 255);
            SDL_RenderDrawRect(g_renderer, &glow);
        } else {
            SDL_SetRenderDrawColor(g_renderer, 14, 17, 34, 255);
            SDL_RenderFillRect(g_renderer, &card);
            SDL_SetRenderDrawColor(g_renderer, 70, 82, 115, 255);
            SDL_RenderDrawRect(g_renderer, &card);
        }

        /* 選取箭頭 */
        if (selected) {
            draw_text(">", 72, card_y + 14, 22, 255, 230, 80, false);
        }

        /* 模式名稱 + 說明 */
        SDL_Color name_col = selected ? (SDL_Color){255, 230, 80, 255}
                                      : (SDL_Color){185, 195, 220, 255};
        draw_text(mode_names[i], SCREEN_WIDTH / 2 + 10, card_y + 8, 20,
                  name_col.r, name_col.g, name_col.b, true);
        draw_text(mode_desc[i], SCREEN_WIDTH / 2 + 10, card_y + 33, 13,
                  selected ? 220 : 120,
                  selected ? 200 : 128,
                  selected ? 140 : 150, true);
    }

    /* ===== 7. 底部：操作說明、高分、開始提示 ===== */
    draw_text("[UP/DOWN] SELECT MODE", SCREEN_WIDTH / 2, 500, 14, 150, 160, 190, true);
    draw_text("[ENTER] START GAME", SCREEN_WIDTH / 2, 522, 16, 200, 210, 240, true);

    SDL_snprintf(buf, sizeof(buf), "HIGH SCORE: %d", game->high_score);
    draw_text(buf, SCREEN_WIDTH / 2, 548, 18, 255, 200, 80, true);

    /* 閃爍的開始提示 */
    if ((f / 30) % 2 == 0) {
        draw_text("PRESS ENTER TO START", SCREEN_WIDTH / 2, 584, 24, 255, 230, 80, true);
    } else {
        draw_text("PRESS ENTER TO START", SCREEN_WIDTH / 2, 584, 24, 120, 100, 40, true);
    }
}

void render_game_over(const Game *game)
{
    char buf[64];
    draw_text("GAME OVER", SCREEN_WIDTH / 2, 180, 40, 255, 90, 90, true);
    SDL_snprintf(buf, sizeof(buf), "FINAL SCORE %d", game->player.score);
    draw_text(buf, SCREEN_WIDTH / 2, 260, 24, 255, 255, 255, true);

    /* 高分顯示 */
    SDL_snprintf(buf, sizeof(buf), "HIGH SCORE %d", game->high_score);
    draw_text(buf, SCREEN_WIDTH / 2, 300, 20, 255, 200, 80, true);

    if (game->player.score >= game->high_score && game->player.score > 0) {
        draw_text("NEW RECORD!", SCREEN_WIDTH / 2, 340, 22, 255, 230, 80, true);
    }

    draw_text("PRESS ENTER FOR MENU", SCREEN_WIDTH / 2, 420, 22, 255, 230, 80, true);
}

/* --- 過場動畫：Boss 擊殺後、進入下一關前 --- */
void render_stage_clear(const Game *game)
{
    char buf[64];
    SDL_Rect mask;

    /* 極淡的黑色遮罩：讓擊殺爆炸特效清楚可見（不再是全黑等待畫面） */
    mask.x = 0;
    mask.y = 0;
    mask.w = SCREEN_WIDTH;
    mask.h = SCREEN_HEIGHT;
    SDL_SetRenderDrawBlendMode(g_renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 50);
    SDL_RenderFillRect(g_renderer, &mask);
    SDL_SetRenderDrawBlendMode(g_renderer, SDL_BLENDMODE_NONE);

    SDL_snprintf(buf, sizeof(buf), "STAGE %d CLEAR!", game->stage);
    draw_text(buf, SCREEN_WIDTH / 2, SCREEN_HEIGHT / 2 - 50, 36, 255, 230, 80, true);

    draw_text("NEXT STAGE...", SCREEN_WIDTH / 2, SCREEN_HEIGHT / 2 + 10, 22, 160, 220, 255, true);

    /* 倒數計時（剩餘秒數） */
    SDL_snprintf(buf, sizeof(buf), "%d", game->stage_clear_timer / 60 + 1);
    draw_text(buf, SCREEN_WIDTH / 2, SCREEN_HEIGHT / 2 + 50, 28, 255, 255, 255, true);
}

/* --- 破關畫面（第 5 關 Boss 擊殺） --- */
void render_victory(const Game *game)
{
    char buf[64];

    /* 最後 Boss 的爆炸動畫（文字下方播放） */
    render_explosions(game->explosions, MAX_EXPLOSIONS);

    draw_text("YOU WIN!", SCREEN_WIDTH / 2, 160, 44, 255, 230, 80, true);
    draw_text("ALL 5 STAGES CLEAR", SCREEN_WIDTH / 2, 230, 24, 160, 220, 255, true);

    SDL_snprintf(buf, sizeof(buf), "FINAL SCORE %d", game->player.score);
    draw_text(buf, SCREEN_WIDTH / 2, 300, 24, 255, 255, 255, true);

    SDL_snprintf(buf, sizeof(buf), "HIGH SCORE %d", game->high_score);
    draw_text(buf, SCREEN_WIDTH / 2, 340, 20, 255, 200, 80, true);

    if (game->player.score >= game->high_score && game->player.score > 0) {
        draw_text("NEW RECORD!", SCREEN_WIDTH / 2, 380, 22, 255, 230, 80, true);
    }

    draw_text("PRESS ENTER TO CONTINUE", SCREEN_WIDTH / 2, 460, 22, 255, 230, 80, true);
}