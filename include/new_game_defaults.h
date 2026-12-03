#ifndef GUARD_NEW_GAME_DEFAULTS_H
#define GUARD_NEW_GAME_DEFAULTS_H

#include "constants/colorway.h"

// Custom: the name, character and colorways that SELECT on the title screen
// (quickstart) starts a new game with. Set from QUICKSTART on the main menu and
// kept in the flash sector that used to hold the Battle Frontier's recorded
// battle, so they survive starting over or deleting the save file.

enum
{
    DEFAULTS_CHARACTER_BRENDAN,
    DEFAULTS_CHARACTER_MAY,
    DEFAULTS_CHARACTER_RANDOM,
    DEFAULTS_CHARACTER_COUNT,
};

#define DEFAULTS_COLORWAY_RANDOM  COLORWAY_COUNT        // colorway and rivalColorway
#define DEFAULTS_RIVAL_MATCH      (COLORWAY_COUNT + 1)  // rivalColorway only

struct NewGameDefaults
{
    u8 name[PLAYER_NAME_LENGTH + 1]; // empty: use BRENDAN or MAY
    u8 character;
    u8 colorway;
    u8 rivalColorway;
};

void LoadNewGameDefaults(struct NewGameDefaults *defaults);
void ApplyNewGameDefaults(void);
void CB2_InitNewGameDefaultsMenu(void);

#endif // GUARD_NEW_GAME_DEFAULTS_H
