#ifndef INTERNAL_H
#define INTERNAL_H

#include <SDL.h>
#include "game.h"

/* 由 art_sound.c 實作：處理 SDL 事件（視窗關閉等）。
 * 回傳 false 代表應該結束程式。 */
bool art_events_pump(Game *game);

/* 除錯記錄（寫到 build\input.log） */
void dbg_log(const char *fmt, ...);

#endif /* INTERNAL_H */