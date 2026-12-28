#pragma once

// The game of a project, as its main() starts it: on every platform and in every language the one
// thing an entry point has to call. A header of C.

#ifdef __cplusplus
extern "C" {
#endif

// Plays the game with the folder Data next to it until the player leaves. The answer is the exit
// code of the process.
int pandaRunGame(int argc, char **argv);

#ifdef __cplusplus
}
#endif
