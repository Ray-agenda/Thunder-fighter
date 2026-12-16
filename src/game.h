#ifndef GAME_H
#define GAME_H

#include <stdbool.h>

/* =========================
 * 基本設定
 * ========================= */
#define GAME_TITLE      "Thunder Fighter"
#define SCREEN_WIDTH    480
#define SCREEN_HEIGHT   640
#define FPS             60
#define FRAME_DELAY_MS  (1000 / FPS)

#define MAX_BULLETS     64
#define MAX_ENEMIES     32
#define MAX_EXPLOSIONS  32
#define MAX_LASERS      16
#define MAX_POWERUPS    8
#define MAX_STARS       100

#define PLAYER_SPEED    5
#define PLAYER_MAX_HP   100
#define PLAYER_FIRE_INTERVAL 10
#define PLAYER_BULLET_DAMAGE 10

#define BULLET_SPEED    10
#define ENEMY_SPEED_MIN 2
#define ENEMY_SPEED_MAX 5

/* 小怪數值（一般小兵 20 血、神怒召喚的干擾小怪 10 血） */
#define ENEMY_HP            20
#define MINION_HP           10
#define ENEMY_SHOOT_INTERVAL 90
#define ENEMY_BULLET_DAMAGE 10
#define ENEMY_COLLIDE_DAMAGE 10

/* 火力系統（最高 5 級，撿到火力道具升級） */
#define MAX_FIRE_LEVEL 5

/* 道具 */
#define POWERUP_FALL_SPEED  2.0f
#define POWERUP_DROP_CHANCE 30
#define INVINCIBLE_DURATION 300   /* 5 秒無敵 */
#define HIT_INVINCIBLE      60    /* 被擊中後 1 秒無敵 */

/* 關卡系統（共 5 關，每關一個 Boss） */
#define TOTAL_STAGES    5
#define STAGE_CLEAR_TIME 180      /* Boss 擊殺後過場動畫 3 秒 */

/* Boss 數值（血量每關翻倍：BOSS_HP << (stage-1)） */
#define BOSS_HP                 500
#define BOSS_SPAWN_INTERVAL     1800   /* 30 秒一隻 */
#define BOSS_WARNING_TIME       90     /* 紅色 WARNING 閃爍 1.5 秒 */
#define BOSS_PREPARE_WARNING_TIME 600  /* 黃色 BOSS INCOMING 警告 10 秒 */
#define BOSS_SHOOT_INTERVAL     45
#define BOSS_MOVE_SPEED         3

/* Boss 模式倍率（整數運算，基準 10）
 * 普通：無加成；憤怒：速度×1.1、血量×2、體型×1.2；
 * 激怒：速度×1.2、血量×3、體型×1.5；神怒：速度×1.3、血量×5、體型×2 */
#define BOSS_MODE_NORMAL_ATK      25
#define BOSS_MODE_ANGRY_ATK       30
#define BOSS_MODE_ENRAGED_ATK     35
#define BOSS_MODE_GOD_ANGER_ATK   40

#define BOSS_MODE_NORMAL_SIZE_MULT 10
#define BOSS_MODE_NORMAL_HP_MULT   1
#define BOSS_MODE_NORMAL_SPD_MULT  10

#define BOSS_MODE_ANGRY_SIZE_MULT 12
#define BOSS_MODE_ANGRY_HP_MULT   2
#define BOSS_MODE_ANGRY_SPD_MULT  11

#define BOSS_MODE_ENRAGED_SIZE_MULT 15
#define BOSS_MODE_ENRAGED_HP_MULT   3
#define BOSS_MODE_ENRAGED_SPD_MULT  12

#define BOSS_MODE_GOD_SIZE_MULT 20
#define BOSS_MODE_GOD_HP_MULT   5
#define BOSS_MODE_GOD_SPD_MULT  13

/* =========================
 * 遊戲狀態
 * ========================= */
typedef enum {
    GAME_STATE_MENU = 0,
    GAME_STATE_PLAYING,
    GAME_STATE_PAUSED,
    GAME_STATE_GAME_OVER,
    GAME_STATE_STAGE_CLEAR,   /* Boss 擊殺後的過場動畫 */
    GAME_STATE_VICTORY,       /* 第 5 關 Boss 擊殺 → 破關 */
    GAME_STATE_QUIT
} GameState;

/* =========================
 * 物件設計
 * ========================= */
typedef struct {
    float x, y;
    int w, h;
} Rect;

typedef struct {
    Rect rect;
    int speed;
    int hp;
    int lives;
    int score;
    bool alive;
    int fire_cooldown;   /* 距離下次可射擊的剩餘幀數 */
} Player;

typedef enum {
    BULLET_OWNER_PLAYER = 0,
    BULLET_OWNER_ENEMY
} BulletOwner;

typedef struct {
    Rect rect;
    int vy;              /* 垂直速度（玩家子彈通常為負值） */
    int vx;              /* 水平速度（敵機朝玩家方向射擊用） */
    float fvx, fvy;      /* 浮點速度（Boss 螺旋彈道用） */
    int damage;
    bool active;
    BulletOwner owner;
} Bullet;

typedef enum {
    ENEMY_TYPE_BASIC = 0,
    ENEMY_TYPE_FAST,
    ENEMY_TYPE_TANK      /* 重型：體型大、速度慢、血量 2 倍 */
} EnemyType;

typedef struct {
    Rect rect;
    int speed;
    int hp;
    int max_hp;          /* 初始血量（血條顯示用） */
    int score_value;
    bool active;
    EnemyType type;
    int shoot_timer;     /* 射擊倒數（<=0 時開火後重設） */
} Enemy;

typedef struct {
    Rect rect;
    int frame;
    int max_frame;
    int timer;           /* 動畫計時 */
    bool active;
} Explosion;

/* 雷射（Boss 模式攻擊）：type 決定行為，state 0=警告階段、1=發射階段 */
typedef enum {
    LASER_VERTICAL = 0,  /* 垂直光束（ANGRY 機翼雷射，可跟隨 Boss） */
    LASER_SWEEP         /* 掃射光束（水平移動，可設停止點） */
} LaserType;

typedef struct {
    Rect rect;
    bool active;
    LaserType type;
    float x, y_top;
    int width;
    int state;           /* 0=警告（細線閃爍）、1=發射（全寬傷害） */
    int timer;           /* 目前階段剩餘幀數 */
    int fire_frames;     /* 發射階段總幀數 */
    int damage;
    bool follow_boss;    /* 警告階段 X 座標跟隨 Boss */
    float follow_off;    /* 跟隨時的 X 偏移（機翼左右兩側） */
    float sweep_vx;      /* 掃射水平速度 */
    float sweep_stop;    /* 掃到這個 X 就停住（0=不停） */
    int r, g, b;         /* 光束顏色 */
} Laser;

/* 道具：Fire=火力升級、Bomb=清場、Heal=回血、Invincible=無敵 */
typedef enum {
    POWERUP_FIRE = 0,
    POWERUP_BOMB,
    POWERUP_HEAL,
    POWERUP_INVINCIBLE
} PowerUpType;

typedef struct {
    Rect rect;
    float vy;            /* 下落速度 */
    bool active;
    PowerUpType type;
} PowerUp;

/* 星空背景（視差滾動） */
typedef struct {
    float x, y;
    float speed;         /* 視差速度（越大越近） */
    int brightness;      /* 100~255 */
    int size;            /* 1~3 像素 */
} Star;

/* Boss 模式（選單用上下鍵切換，NORMAL 必須為 0） */
typedef enum {
    BOSS_MODE_NORMAL = 0,
    BOSS_MODE_ANGRY,
    BOSS_MODE_ENRAGED,
    BOSS_MODE_GOD_ANGER,
    BOSS_MODE_COUNT
} BossMode;

typedef struct {
    Rect rect;
    int hp, max_hp;
    bool active, entering;   /* entering：從畫面上方降落到 y=70 */
    int entry_timer;
    int move_dir;            /* 水平移動方向（1/-1） */
    int shoot_timer;
    int attack_timer;        /* 特殊攻擊倒數 */
    int attack_phase;        /* 目前攻擊階段 */
    int phase_timer;
    int phase_sub;
    float spiral_angle;      /* 螺旋彈道角度 */
    int spiral_timer;
} Boss;

/* =========================
 * 遊戲主體
 * ========================= */
typedef struct {
    GameState state;
    Player player;
    Bullet bullets[MAX_BULLETS];
    Enemy enemies[MAX_ENEMIES];
    Explosion explosions[MAX_EXPLOSIONS];
    Laser lasers[MAX_LASERS];
    PowerUp powerups[MAX_POWERUPS];
    Star stars[MAX_STARS];
    Boss boss;

    int enemy_spawn_timer;
    int enemy_spawn_interval;
    unsigned int frame_count;
    bool running;

    /* 關卡系統 */
    int stage;               /* 目前關卡（1~TOTAL_STAGES） */
    int stage_clear_timer;   /* 過場動畫倒數 */
    int victory_sfx_timer;   /* 破關畫面：等爆炸音效播完再放 fanfare 的倒數 */
    int game_over_timer;     /* 遊戲結束自動回選單倒數 */
    int high_score;          /* 歷史高分 */

    /* 火力與狀態計時 */
    int fire_level;          /* 火力等級（1~MAX_FIRE_LEVEL） */
    int invincible_timer;    /* 道具無敵倒數 */
    int hit_timer;           /* 被擊中後無敵倒數 */
    int bomb_flash;          /* 炸彈清場閃爍倒數 */

    /* Boss 系統 */
    BossMode boss_mode;      /* 選單選擇的模式（game_reset 不重設） */
    int boss_spawn_timer;    /* Boss 生成倒數（到 BOSS_SPAWN_INTERVAL 出現） */
    int boss_warning_timer;  /* 紅色 WARNING 倒數 */

    /* Boss 擊殺多段爆炸特效 */
    int boss_fx_wave;        /* 目前波次（0=無特效） */
    int boss_fx_timer;       /* 波次間隔倒數 */
    float boss_fx_cx, boss_fx_cy;  /* 特效中心 */

    /* 畫面震動 */
    int shake_timer;
    int shake_magnitude;
} Game;

/* =========================
 * 核心流程（main.c / game.c）
 * ========================= */
bool game_init(Game *game);
void game_handle_input(Game *game);
void game_update(Game *game);
void game_render(const Game *game);
void game_cleanup(Game *game);
void game_run(Game *game);

/* =========================
 * 遊戲邏輯 / 物件行為
 * ========================= */
void player_init(Player *player);
void player_move(Player *player, int dx, int dy);
void player_fire(Game *game);

void bullets_init(Bullet bullets[], int count);
void bullet_spawn(Game *game, float x, float y, int vy, int vx,
                  BulletOwner owner, int damage);
void bullet_spawn_f(Game *game, float x, float y, float fvx, float fvy,
                    BulletOwner owner, int damage);
void bullets_update(Game *game);

void lasers_init(Laser lasers[], int count);
void laser_spawn_vertical(Game *game, float x, float y_top, int width,
                          int warn_frames, int fire_frames, int damage,
                          bool follow_boss, float follow_off,
                          int r, int g, int b);
void laser_spawn_sweep(Game *game, float x, float sweep_vx, int width,
                       int warn_frames, int fire_frames, int damage,
                       float sweep_stop, int r, int g, int b);
void lasers_update(Game *game);

void enemies_init(Enemy enemies[], int count);
void enemy_spawn_ex(Game *game, int hp);
void enemy_spawn(Game *game);
void enemy_spawn_minion(Game *game);
void enemies_update(Game *game);

void explosions_init(Explosion explosions[], int count);
void explosion_spawn(Game *game, float x, float y);
void explosion_spawn_ex(Game *game, float x, float y, int w, int h);
void explosions_update(Game *game);

void powerups_init(PowerUp powerups[], int count);
void powerup_spawn(Game *game, float x, float y);
void powerups_update(Game *game);
void powerup_apply(Game *game, PowerUpType type);

void stars_init(Star stars[], int count);
void stars_update(Game *game);

void boss_spawn(Game *game);
void boss_update(Game *game);
int boss_mode_attack(BossMode mode);

void boss_fx_start(Game *game, float cx, float cy);
void boss_fx_update(Game *game);

bool rect_intersect(Rect a, Rect b);
void game_check_collisions(Game *game);
void game_reset(Game *game);
void stage_next(Game *game);

void highscore_load(void);
void highscore_save(int score);

/* =========================
 * 美術與音效
 * ========================= */
bool assets_init(void);
void assets_cleanup(void);

void render_clear(int stage, BossMode mode);
void render_present(void);
bool render_shake_begin(void);
void render_shake_end(int dx, int dy);
void render_starfield(const Star stars[], int count);
void render_player(const Player *player, int hit_timer, int invincible_timer);
void render_bullets(const Bullet bullets[], int count);
void render_lasers(const Laser lasers[], int count);
void render_enemies(const Enemy enemies[], int count);
void render_powerups(const PowerUp powerups[], int count);
void render_boss(const Boss *boss, int stage, BossMode mode);
void render_explosions(const Explosion explosions[], int count);
void render_hud(const Game *game);
void render_menu(const Game *game);
void render_game_over(const Game *game);
void render_stage_clear(const Game *game);
void render_victory(const Game *game);

bool audio_init(void);
void audio_cleanup(void);
void audio_play_shoot(void);
void audio_play_explosion(void);
void audio_play_boss_explosion(void);
void audio_play_powerup(void);
void audio_play_stage_clear(void);
void audio_play_death(void);
void audio_play_bgm(void);
void audio_stop_bgm(void);

/* BGM 風格：選單（較快、較明亮）vs 遊戲中（較慢、較輕柔、不擾亂玩家） */
#define BGM_STYLE_MENU 0
#define BGM_STYLE_GAME 1
void audio_set_bgm_style(int style);

#endif /* GAME_H */