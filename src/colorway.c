// Custom: palette-swap colorways for the player (Brendan/May) and the rival.
//
// Every Brendan/May graphic (overworld, battle front, battle back) shares the
// same 16 color slots:
//   1-4   skin                 (never changed)
//   5-8   Brendan's navy clothes and hair / May's dark shorts (5-6) and hair (7-8)
//   9     light hat trim
//   10-11 bandana and bag
//   12-13 shirt and trim
// A colorway only lists the slots it replaces; everything else keeps the
// original color, so skin and May's hair always stay the same.
#include "global.h"
#include "colorway.h"
#include "constants/event_objects.h"
#include "constants/rgb.h"
#include "constants/trainers.h"
#include "field_weather.h"
#include "graphics.h"
#include "palette.h"
#include "sprite.h"
#include "string_util.h"

// 8-bit RGB, marked as "replace this slot"
#define SET         0x8000
#define C(r, g, b)  (SET | RGB((r) >> 3, (g) >> 3, (b) >> 3))

#define ACCENTS(c10, c11, c12, c13) [10] = c10, [11] = c11, [12] = c12, [13] = c13

#define GREEN_SLOTS ACCENTS(C(115, 222, 98), C(57, 164, 57),  C(32, 123, 74),   C(16, 82, 49))
#define RED_SLOTS   ACCENTS(C(238, 82, 74),  C(180, 41, 49),  C(255, 164, 82),  C(213, 106, 41))
#define BLUE_SLOTS  ACCENTS(C(98, 172, 246), C(49, 106, 205), C(115, 213, 238), C(57, 148, 197))
#define VICE_SLOTS  ACCENTS(C(65, 222, 205), C(24, 156, 148), C(255, 98, 189),  C(205, 41, 139))

// Noir: charcoal/grey bandana, white/black shirt. The shirt's shading slot
// (13) differs per graphic, as picked from the previews.
#define NOIR_LIGHT  C(180, 180, 180)
#define NOIR_MID    C(123, 123, 123)
#define NOIR_BLACK  C(41, 41, 41)
#define NOIR_BRENDAN(shade) ACCENTS(C(123, 123, 123), C(65, 65, 65), C(238, 238, 238), shade), \
    [5] = C(90, 90, 90), [6] = C(65, 65, 65), [7] = C(41, 41, 41), [8] = C(24, 24, 24)
#define NOIR_MAY(shade)     ACCENTS(C(123, 123, 123), C(65, 65, 65), C(238, 238, 238), shade), \
    [5] = C(98, 98, 98), [6] = C(41, 41, 41)

#define SAME_FOR_ALL_GFX(...) { [COLORWAY_GFX_OVERWORLD] = {__VA_ARGS__}, [COLORWAY_GFX_FRONT] = {__VA_ARGS__}, [COLORWAY_GFX_BACK] = {__VA_ARGS__} }

// [colorway][gender][gfx][slot]
static const u16 sColorwaySlots[COLORWAY_COUNT][GENDER_COUNT][COLORWAY_GFX_COUNT][16] =
{
    [COLORWAY_GREEN] = { [MALE] = SAME_FOR_ALL_GFX(GREEN_SLOTS), [FEMALE] = SAME_FOR_ALL_GFX(GREEN_SLOTS) },
    [COLORWAY_RED]   = { [MALE] = SAME_FOR_ALL_GFX(RED_SLOTS),   [FEMALE] = SAME_FOR_ALL_GFX(RED_SLOTS) },
    [COLORWAY_BLUE]  = { [MALE] = SAME_FOR_ALL_GFX(BLUE_SLOTS),  [FEMALE] = SAME_FOR_ALL_GFX(BLUE_SLOTS) },
    [COLORWAY_NOIR]  =
    {
        [MALE] =
        {
            [COLORWAY_GFX_OVERWORLD] = { NOIR_BRENDAN(NOIR_MID) },
            [COLORWAY_GFX_FRONT]     = { NOIR_BRENDAN(NOIR_LIGHT) },
            [COLORWAY_GFX_BACK]      = { NOIR_BRENDAN(NOIR_BLACK) },
        },
        [FEMALE] =
        {
            [COLORWAY_GFX_OVERWORLD] = { NOIR_MAY(NOIR_LIGHT) },
            [COLORWAY_GFX_FRONT]     = { NOIR_MAY(NOIR_BLACK) },
            [COLORWAY_GFX_BACK]      = { NOIR_MAY(NOIR_MID) },
        },
    },
    [COLORWAY_VICE]  = { [MALE] = SAME_FOR_ALL_GFX(VICE_SLOTS),  [FEMALE] = SAME_FOR_ALL_GFX(VICE_SLOTS) },
};

static const u8 *const sColorwayNames[COLORWAY_COUNT] =
{
    [COLORWAY_DEFAULT] = COMPOUND_STRING("DEFAULT"),
    [COLORWAY_GREEN]   = COMPOUND_STRING("GREEN"),
    [COLORWAY_RED]     = COMPOUND_STRING("RED"),
    [COLORWAY_BLUE]    = COMPOUND_STRING("BLUE"),
    [COLORWAY_NOIR]    = COMPOUND_STRING("NOIR"),
    [COLORWAY_VICE]    = COMPOUND_STRING("VICE"),
};

// Separate buffers so two recolored palettes can be in use at once
// (e.g. player and rival on screen together).
enum
{
    BUF_OW_BRENDAN,
    BUF_OW_MAY,
    BUF_OW_RIVAL_BRENDAN,
    BUF_OW_RIVAL_MAY,
    BUF_FRONT_PLAYER,
    BUF_FRONT_RIVAL,
    BUF_BACK_PLAYER,
    BUF_COUNT,
};
static EWRAM_DATA u16 sColorwayPalBuffers[BUF_COUNT][16] = {0};

u32 GetPlayerColorway(void)
{
    u32 colorway = gSaveBlock1Ptr->playerColorway;
    return colorway < COLORWAY_COUNT ? colorway : COLORWAY_DEFAULT;
}

u32 GetRivalColorway(void)
{
    u32 colorway = gSaveBlock1Ptr->rivalColorway;
    return colorway < COLORWAY_COUNT ? colorway : COLORWAY_DEFAULT;
}

void SetPlayerColorway(u32 colorway)
{
    gSaveBlock1Ptr->playerColorway = colorway < COLORWAY_COUNT ? colorway : COLORWAY_DEFAULT;
}

void SetRivalColorway(u32 colorway)
{
    gSaveBlock1Ptr->rivalColorway = colorway < COLORWAY_COUNT ? colorway : COLORWAY_DEFAULT;
}

const u8 *GetColorwayName(u32 colorway)
{
    return sColorwayNames[colorway < COLORWAY_COUNT ? colorway : COLORWAY_DEFAULT];
}

static const u16 *ApplyColorway(const u16 *base, u32 gender, u32 colorway, enum ColorwayGfx gfx, u32 bufferId)
{
    const u16 *slots;
    u16 *buffer = sColorwayPalBuffers[bufferId];
    u32 i;

    if (colorway == COLORWAY_DEFAULT || colorway >= COLORWAY_COUNT)
        return base;

    slots = sColorwaySlots[colorway][gender][gfx];
    for (i = 0; i < 16; i++)
        buffer[i] = (slots[i] & SET) ? (slots[i] & ~SET) : base[i];
    return buffer;
}

const u16 *GetColorwayObjectEventPalette(u16 paletteTag, const u16 *base)
{
    switch (paletteTag)
    {
    case OBJ_EVENT_PAL_TAG_BRENDAN:
        return ApplyColorway(base, MALE, GetPlayerColorway(), COLORWAY_GFX_OVERWORLD, BUF_OW_BRENDAN);
    case OBJ_EVENT_PAL_TAG_MAY:
        return ApplyColorway(base, FEMALE, GetPlayerColorway(), COLORWAY_GFX_OVERWORLD, BUF_OW_MAY);
    case OBJ_EVENT_PAL_TAG_RIVAL_BRENDAN:
        return ApplyColorway(base, MALE, GetRivalColorway(), COLORWAY_GFX_OVERWORLD, BUF_OW_RIVAL_BRENDAN);
    case OBJ_EVENT_PAL_TAG_RIVAL_MAY:
        return ApplyColorway(base, FEMALE, GetRivalColorway(), COLORWAY_GFX_OVERWORLD, BUF_OW_RIVAL_MAY);
    default:
        return base;
    }
}

const u16 *GetColorwayTrainerPicPalette(u32 trainerPic, const u16 *base, bool32 isBackPic, bool32 isRival)
{
    u32 gender;

    if (trainerPic == TRAINER_PIC_BRENDAN)
        gender = MALE;
    else if (trainerPic == TRAINER_PIC_MAY)
        gender = FEMALE;
    else
        return base;

    if (isBackPic)
        return ApplyColorway(base, gender, GetPlayerColorway(), COLORWAY_GFX_BACK, BUF_BACK_PLAYER);
    if (isRival)
        return ApplyColorway(base, gender, GetRivalColorway(), COLORWAY_GFX_FRONT, BUF_FRONT_RIVAL);
    return ApplyColorway(base, gender, GetPlayerColorway(), COLORWAY_GFX_FRONT, BUF_FRONT_PLAYER);
}

// Battle front picture palette for any colorway, without looking at the save
// (used by the quickstart setup screen's preview).
const u16 *GetColorwayPreviewPalette(u32 trainerPic, const u16 *base, u32 colorway)
{
    u32 gender = (trainerPic == TRAINER_PIC_MAY) ? FEMALE : MALE;
    return ApplyColorway(base, gender, colorway, COLORWAY_GFX_FRONT, BUF_FRONT_RIVAL);
}

void RefreshColorwayObjectEventPalettes(void)
{
    static const u16 sTags[] = {
        OBJ_EVENT_PAL_TAG_BRENDAN, OBJ_EVENT_PAL_TAG_MAY,
        OBJ_EVENT_PAL_TAG_RIVAL_BRENDAN, OBJ_EVENT_PAL_TAG_RIVAL_MAY,
    };
    static const u16 *const sBases[] = {
        gObjectEventPal_Brendan, gObjectEventPal_May,
        gObjectEventPal_Brendan, gObjectEventPal_May,
    };
    u32 i;

    for (i = 0; i < ARRAY_COUNT(sTags); i++)
    {
        u32 slot = IndexOfSpritePaletteTag(sTags[i]);
        if (slot == 0xFF)
            continue;
        LoadPalette(GetColorwayObjectEventPalette(sTags[i], sBases[i]), OBJ_PLTT_ID(slot), PLTT_SIZE_4BPP);
        UpdateSpritePaletteWithWeather(slot, FALSE);
    }
}

// Debug menu helpers (Utilities -> Player/Rival colorway): cycle to the next colorway.
void Debug_CyclePlayerColorway(void)
{
    SetPlayerColorway((GetPlayerColorway() + 1) % COLORWAY_COUNT);
    RefreshColorwayObjectEventPalettes();
    StringCopy(gStringVar1, GetColorwayName(GetPlayerColorway()));
}

void Debug_CycleRivalColorway(void)
{
    SetRivalColorway((GetRivalColorway() + 1) % COLORWAY_COUNT);
    RefreshColorwayObjectEventPalettes();
    StringCopy(gStringVar1, GetColorwayName(GetRivalColorway()));
}
