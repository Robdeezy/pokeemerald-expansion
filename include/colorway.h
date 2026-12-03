#ifndef GUARD_COLORWAY_H
#define GUARD_COLORWAY_H

#include "constants/colorway.h"

// Custom: palette-swap colorways for the player and rival.

enum ColorwayGfx
{
    COLORWAY_GFX_OVERWORLD,
    COLORWAY_GFX_FRONT,     // Battle front pic (trainer card, Hall of Fame, rival battles...)
    COLORWAY_GFX_BACK,      // Battle back pic
    COLORWAY_GFX_COUNT,
};

u32 GetPlayerColorway(void);
u32 GetRivalColorway(void);
void SetPlayerColorway(u32 colorway);
void SetRivalColorway(u32 colorway);
const u8 *GetColorwayName(u32 colorway);

// Returns base itself for Default, otherwise a recolored copy.
const u16 *GetColorwayObjectEventPalette(u16 paletteTag, const u16 *base);
const u16 *GetColorwayTrainerPicPalette(u32 trainerPic, const u16 *base, bool32 isBackPic, bool32 isRival);

// Reloads the player/rival overworld palettes in place after a colorway change.
const u16 *GetColorwayPreviewPalette(u32 trainerPic, const u16 *base, u32 colorway);
void RefreshColorwayObjectEventPalettes(void);

#endif // GUARD_COLORWAY_H
