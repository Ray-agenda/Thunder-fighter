#include <stdio.h>
#include "game.h"

int main(int argc, char *argv[])
{
    Game game;

    (void)argc;
    (void)argv;

    if (!game_init(&game)) {
        fprintf(stderr, "Thunder Fighter failed to initialize.\n");
        return 1;
    }

    game_run(&game);
    game_cleanup(&game);
    return 0;
}