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

#define PLAYER_SPEED    5
#define PLAYER_MAX_HP   3
#define PLAYER_FIRE_INTERVAL 10

#define BULLET_SPEED    10
#define ENEMY_SPEED_MIN 2
#define ENEMY_SPEED_MAX 5

/* =========================
 * 遊戲狀態
 * ========================= */
typedef enum {
    GAME_STATE_MENU = 0,
    GAME_STATE_PLAYING,
    GAME_STATE_PAUSED,
    GAME_STATE_GAME_OVER,
    GAME_STATE_QUIT
} GameState;

/* =========================
 * 物件設計（feature/object-design）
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
    int damage;
    bool active;
    BulletOwner owner;
} Bullet;

typedef enum {
    ENEMY_TYPE_BASIC = 0,
    ENEMY_TYPE_FAST
} EnemyType;

typedef struct {
    Rect rect;
    int speed;
    int hp;
    int score_value;
    bool active;
    EnemyType type;
} Enemy;

typedef struct {
    Rect rect;
    int frame;
    int max_frame;
    int timer;           /* 動畫計時 */
    bool active;
} Explosion;

/* =========================
 * 遊戲主體
 * ========================= */
typedef struct {
    GameState state;
    Player player;
    Bullet bullets[MAX_BULLETS];
    Enemy enemies[MAX_ENEMIES];
    Explosion explosions[MAX_EXPLOSIONS];

    int enemy_spawn_timer;
    int enemy_spawn_interval;
    unsigned int frame_count;
    bool running;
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
 * 遊戲邏輯 / 物件行為（object-design / game-logic）
 * ========================= */
void player_init(Player *player);
void player_move(Player *player, int dx, int dy);
void player_fire(Game *game);

void bullets_init(Bullet bullets[], int count);
void bullet_spawn(Game *game, float x, float y, int vy, BulletOwner owner);
void bullets_update(Game *game);

void enemies_init(Enemy enemies[], int count);
void enemy_spawn(Game *game);
void enemies_update(Game *game);

void explosions_init(Explosion explosions[], int count);
void explosion_spawn(Game *game, float x, float y);
void explosions_update(Game *game);

bool rect_intersect(Rect a, Rect b);
void game_check_collisions(Game *game);
void game_reset(Game *game);

/* =========================
 * 美術與音效（feature/art-sound）
 * ========================= */
bool assets_init(void);
void assets_cleanup(void);

void render_clear(void);
void render_present(void);
void render_player(const Player *player);
void render_bullets(const Bullet bullets[], int count);
void render_enemies(const Enemy enemies[], int count);
void render_explosions(const Explosion explosions[], int count);
void render_hud(const Game *game);
void render_menu(const Game *game);
void render_game_over(const Game *game);

bool audio_init(void);
void audio_cleanup(void);
void audio_play_shoot(void);
void audio_play_explosion(void);
void audio_play_bgm(void);
void audio_stop_bgm(void);

#endif /* GAME_H */