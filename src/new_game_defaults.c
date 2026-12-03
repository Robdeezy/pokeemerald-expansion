// Custom: QUICKSTART on the main menu. Sets the name, character and colorways
// that SELECT on the title screen starts a new game with. They are kept in the
// flash sector the Battle Frontier used for its recorded battle (recording is
// turned off), so they survive starting over or deleting the save file.
#include "global.h"
#include "new_game_defaults.h"
#include "bg.h"
#include "colorway.h"
#include "data.h"
#include "gpu_regs.h"
#include "main.h"
#include "main_menu.h"
#include "malloc.h"
#include "menu.h"
#include "naming_screen.h"
#include "palette.h"
#include "random.h"
#include "save.h"
#include "scanline_effect.h"
#include "sound.h"
#include "sprite.h"
#include "string_util.h"
#include "task.h"
#include "text.h"
#include "text_window.h"
#include "trainer_pokemon_sprites.h"
#include "window.h"
#include "constants/rgb.h"
#include "constants/songs.h"
#include "constants/trainers.h"

// What's written to the sector, after the save code's own sentinel
#define DEFAULTS_MAGIC 0x51534454 // "QSDT"

struct NewGameDefaultsSave
{
    u32 magic;
    struct NewGameDefaults defaults;
};

enum
{
    ROW_NAME,
    ROW_CHARACTER,
    ROW_COLORWAY,
    ROW_RIVAL,
    ROW_DONE,
    ROW_COUNT,
};

enum
{
    WIN_HEADER,
    WIN_ROWS,
};

#define VALUE_X        72
#define PIC_X          192
#define PIC_Y          80
#define TAG_PREVIEW    0x7A21
#define RANDOM_CYCLE_FRAMES 40

#define tRow       data[0]
#define tTimer     data[1]
#define tSpriteId  data[2]
#define tShownPic  data[3] // TRAINER_PIC_* currently on screen
#define tCycle     data[4] // counts up while a random setting is previewed

static EWRAM_DATA struct NewGameDefaults sWorking = {0};
static EWRAM_DATA struct NewGameDefaults sLoaded = {0};
static EWRAM_DATA bool8 sReturningFromNaming = FALSE;
static EWRAM_DATA u8 sReturnRow = 0;

static void Task_DefaultsFadeIn(u8 taskId);
static void Task_DefaultsInput(u8 taskId);
static void Task_DefaultsFadeOut(u8 taskId);
static void CB2_ReturnFromNaming(void);

static const u8 *const sRowNames[ROW_COUNT] =
{
    [ROW_NAME]      = COMPOUND_STRING("NAME"),
    [ROW_CHARACTER] = COMPOUND_STRING("CHARACTER"),
    [ROW_COLORWAY]  = COMPOUND_STRING("COLORS"),
    [ROW_RIVAL]     = COMPOUND_STRING("RIVAL"),
    [ROW_DONE]      = COMPOUND_STRING("DONE"),
};

static const u8 sText_Header[] = _("QUICKSTART");
static const u8 sText_Hint[] = _("Press SELECT on the title screen\nto start a new game like this.");

static const u8 sTextColor_Value[] = {TEXT_COLOR_WHITE, TEXT_COLOR_RED, TEXT_COLOR_LIGHT_RED};
static const u8 sTextColor_Label[] = {TEXT_COLOR_WHITE, TEXT_COLOR_DARK_GRAY, TEXT_COLOR_LIGHT_GRAY};
static const u8 sTextColor_Hint[]  = {TEXT_COLOR_WHITE, TEXT_COLOR_GREEN, TEXT_COLOR_LIGHT_GREEN};

static const u16 sDefaultsMenuText_Pal[] = INCGFX_U16("graphics/interface/option_menu_text.pal", ".gbapal");
static const u16 sDefaultsMenuBg_Pal[] = {RGB(17, 18, 31)};

// The order LEFT/RIGHT step through each setting
static const u8 sCharacterOrder[] = {DEFAULTS_CHARACTER_BRENDAN, DEFAULTS_CHARACTER_MAY, DEFAULTS_CHARACTER_RANDOM};
static const u8 sColorwayOrder[] =
{
    COLORWAY_DEFAULT, COLORWAY_GREEN, COLORWAY_RED, COLORWAY_BLUE, COLORWAY_NOIR, COLORWAY_VICE,
    DEFAULTS_COLORWAY_RANDOM,
};
static const u8 sRivalOrder[] =
{
    DEFAULTS_RIVAL_MATCH, DEFAULTS_COLORWAY_RANDOM,
    COLORWAY_DEFAULT, COLORWAY_GREEN, COLORWAY_RED, COLORWAY_BLUE, COLORWAY_NOIR, COLORWAY_VICE,
};

static const struct WindowTemplate sDefaultsWinTemplates[] =
{
    [WIN_HEADER] = {
        .bg = 1,
        .tilemapLeft = 2,
        .tilemapTop = 1,
        .width = 26,
        .height = 2,
        .paletteNum = 1,
        .baseBlock = 2
    },
    [WIN_ROWS] = {
        .bg = 0,
        .tilemapLeft = 2,
        .tilemapTop = 5,
        .width = 26,
        .height = 14,
        .paletteNum = 1,
        .baseBlock = 0x36
    },
    DUMMY_WIN_TEMPLATE
};

static const struct BgTemplate sDefaultsBgTemplates[] =
{
    {
        .bg = 1,
        .charBaseIndex = 1,
        .mapBaseIndex = 30,
        .screenSize = 0,
        .paletteMode = 0,
        .priority = 0,
        .baseTile = 0
    },
    {
        .bg = 0,
        .charBaseIndex = 1,
        .mapBaseIndex = 31,
        .screenSize = 0,
        .paletteMode = 0,
        .priority = 1,
        .baseTile = 0
    }
};

// --- Saving and loading ---------------------------------------------------

static void SetFallbackDefaults(struct NewGameDefaults *defaults)
{
    defaults->name[0] = EOS;
    defaults->character = DEFAULTS_CHARACTER_RANDOM;
    defaults->colorway = COLORWAY_DEFAULT;
    defaults->rivalColorway = DEFAULTS_RIVAL_MATCH;
}

void LoadNewGameDefaults(struct NewGameDefaults *defaults)
{
    struct NewGameDefaultsSave *save = AllocZeroed(SECTOR_SIZE);
    bool32 ok = FALSE;

    if (save != NULL && TryReadSpecialSaveSector(SECTOR_ID_RECORDED_BATTLE, (u8 *)save) == SAVE_STATUS_OK)
    {
        ok = save->magic == DEFAULTS_MAGIC
          && save->defaults.character < DEFAULTS_CHARACTER_COUNT
          && save->defaults.colorway <= DEFAULTS_COLORWAY_RANDOM
          && save->defaults.rivalColorway <= DEFAULTS_RIVAL_MATCH;
    }

    if (ok)
    {
        *defaults = save->defaults;
        defaults->name[PLAYER_NAME_LENGTH] = EOS;
    }
    else
    {
        SetFallbackDefaults(defaults);
    }
    Free(save);
}

static void SaveNewGameDefaults(const struct NewGameDefaults *defaults)
{
    struct NewGameDefaultsSave *save = AllocZeroed(SECTOR_SIZE);

    if (save == NULL)
        return;
    save->magic = DEFAULTS_MAGIC;
    save->defaults = *defaults;
    TryWriteSpecialSaveSector(SECTOR_ID_RECORDED_BATTLE, (u8 *)save);
    Free(save);
}

// Used by SELECT on the title screen, before CB2_NewGame (NewGameInitData
// keeps the colorways when it clears SaveBlock1).
void ApplyNewGameDefaults(void)
{
    struct NewGameDefaults defaults;
    u32 colorway;

    LoadNewGameDefaults(&defaults);

    if (defaults.character == DEFAULTS_CHARACTER_RANDOM)
        gSaveBlock2Ptr->playerGender = (Random() % 2) ? FEMALE : MALE;
    else
        gSaveBlock2Ptr->playerGender = (defaults.character == DEFAULTS_CHARACTER_MAY) ? FEMALE : MALE;

    if (defaults.name[0] != EOS)
        StringCopy_PlayerName(gSaveBlock2Ptr->playerName, defaults.name);
    else
        StringCopy_PlayerName(gSaveBlock2Ptr->playerName, gSaveBlock2Ptr->playerGender == FEMALE ? COMPOUND_STRING("MAY") : COMPOUND_STRING("BRENDAN"));

    colorway = (defaults.colorway == DEFAULTS_COLORWAY_RANDOM) ? Random() % COLORWAY_COUNT : defaults.colorway;
    SetPlayerColorway(colorway);

    if (defaults.rivalColorway == DEFAULTS_RIVAL_MATCH)
        SetRivalColorway(colorway);
    else if (defaults.rivalColorway == DEFAULTS_COLORWAY_RANDOM)
        SetRivalColorway(Random() % COLORWAY_COUNT);
    else
        SetRivalColorway(defaults.rivalColorway);
}

// --- Drawing ---------------------------------------------------------------

static const u8 *GetCharacterName(u32 character)
{
    switch (character)
    {
    case DEFAULTS_CHARACTER_BRENDAN: return COMPOUND_STRING("BRENDAN");
    case DEFAULTS_CHARACTER_MAY:     return COMPOUND_STRING("MAY");
    default:                         return COMPOUND_STRING("RANDOM");
    }
}

static const u8 *GetColorwaySettingName(u32 setting)
{
    if (setting == DEFAULTS_RIVAL_MATCH)
        return COMPOUND_STRING("MATCH MINE");
    if (setting == DEFAULTS_COLORWAY_RANDOM)
        return COMPOUND_STRING("RANDOM");
    return GetColorwayName(setting);
}

static void DrawRowValue(u32 row)
{
    u8 *str = gStringVar4;
    const u8 *value;
    u32 y = row * 16 + 1;

    switch (row)
    {
    case ROW_NAME:
        if (sWorking.name[0] != EOS)
            value = sWorking.name;
        else if (sWorking.character == DEFAULTS_CHARACTER_RANDOM)
            value = COMPOUND_STRING("BRENDAN/MAY");
        else
            value = GetCharacterName(sWorking.character);
        break;
    case ROW_CHARACTER:
        value = GetCharacterName(sWorking.character);
        break;
    case ROW_COLORWAY:
        value = GetColorwaySettingName(sWorking.colorway);
        break;
    case ROW_RIVAL:
        value = GetColorwaySettingName(sWorking.rivalColorway);
        break;
    default:
        return;
    }

    // The name is changed with A; the others with LEFT/RIGHT
    if (row == ROW_NAME)
    {
        StringCopy(str, value);
    }
    else
    {
        str = StringCopy(str, COMPOUND_STRING("{LEFT_ARROW}"));
        str = StringCopy(str, value);
        StringCopy(str, COMPOUND_STRING("{RIGHT_ARROW}"));
    }

    FillWindowPixelRect(WIN_ROWS, PIXEL_FILL(1), VALUE_X, y - 1, PIC_X - 16 - 32 - VALUE_X, 16);
    AddTextPrinterParameterized3(WIN_ROWS, FONT_NORMAL, VALUE_X, y, sTextColor_Value, TEXT_SKIP_DRAW, gStringVar4);
}

static void DrawAllRows(void)
{
    u32 i;

    FillWindowPixelBuffer(WIN_ROWS, PIXEL_FILL(1));
    for (i = 0; i < ROW_COUNT; i++)
    {
        AddTextPrinterParameterized3(WIN_ROWS, FONT_NORMAL, 8, i * 16 + 1, sTextColor_Label, TEXT_SKIP_DRAW, sRowNames[i]);
        DrawRowValue(i);
    }
    AddTextPrinterParameterized3(WIN_ROWS, FONT_NORMAL, 8, ROW_COUNT * 16 + 2, sTextColor_Hint, TEXT_SKIP_DRAW, sText_Hint);
    CopyWindowToVram(WIN_ROWS, COPYWIN_FULL);
}

static void DrawHeader(void)
{
    FillWindowPixelBuffer(WIN_HEADER, PIXEL_FILL(1));
    AddTextPrinterParameterized(WIN_HEADER, FONT_NORMAL, sText_Header, 8, 1, TEXT_SKIP_DRAW, NULL);
    CopyWindowToVram(WIN_HEADER, COPYWIN_FULL);
}

#define TILE_TOP_CORNER_L 0x1A2
#define TILE_TOP_EDGE     0x1A3
#define TILE_TOP_CORNER_R 0x1A4
#define TILE_LEFT_EDGE    0x1A5
#define TILE_RIGHT_EDGE   0x1A7
#define TILE_BOT_CORNER_L 0x1A8
#define TILE_BOT_EDGE     0x1A9
#define TILE_BOT_CORNER_R 0x1AA

static void DrawFrames(void)
{
    FillBgTilemapBufferRect(1, TILE_TOP_CORNER_L,  1,  0,  1,  1,  7);
    FillBgTilemapBufferRect(1, TILE_TOP_EDGE,      2,  0, 27,  1,  7);
    FillBgTilemapBufferRect(1, TILE_TOP_CORNER_R, 28,  0,  1,  1,  7);
    FillBgTilemapBufferRect(1, TILE_LEFT_EDGE,     1,  1,  1,  2,  7);
    FillBgTilemapBufferRect(1, TILE_RIGHT_EDGE,   28,  1,  1,  2,  7);
    FillBgTilemapBufferRect(1, TILE_BOT_CORNER_L,  1,  3,  1,  1,  7);
    FillBgTilemapBufferRect(1, TILE_BOT_EDGE,      2,  3, 27,  1,  7);
    FillBgTilemapBufferRect(1, TILE_BOT_CORNER_R, 28,  3,  1,  1,  7);

    FillBgTilemapBufferRect(1, TILE_TOP_CORNER_L,  1,  4,  1,  1,  7);
    FillBgTilemapBufferRect(1, TILE_TOP_EDGE,      2,  4, 26,  1,  7);
    FillBgTilemapBufferRect(1, TILE_TOP_CORNER_R, 28,  4,  1,  1,  7);
    FillBgTilemapBufferRect(1, TILE_LEFT_EDGE,     1,  5,  1, 18,  7);
    FillBgTilemapBufferRect(1, TILE_RIGHT_EDGE,   28,  5,  1, 18,  7);
    FillBgTilemapBufferRect(1, TILE_BOT_CORNER_L,  1, 19,  1,  1,  7);
    FillBgTilemapBufferRect(1, TILE_BOT_EDGE,      2, 19, 26,  1,  7);
    FillBgTilemapBufferRect(1, TILE_BOT_CORNER_R, 28, 19,  1,  1,  7);
    CopyBgTilemapBufferToVram(1);
}

static void HighlightRow(u32 row)
{
    SetGpuReg(REG_OFFSET_WIN0H, WIN_RANGE(16, DISPLAY_WIDTH - 16));
    SetGpuReg(REG_OFFSET_WIN0V, WIN_RANGE(row * 16 + 40, row * 16 + 56));
}

// --- Preview picture --------------------------------------------------------
// Shows the chosen character in the chosen colors. A RANDOM setting cycles
// through the possibilities.

static void UpdatePreview(u8 taskId)
{
    s16 *data = gTasks[taskId].data;
    u32 pic, colorway;

    if (sWorking.character == DEFAULTS_CHARACTER_RANDOM)
        pic = (tCycle & 1) ? TRAINER_PIC_MAY : TRAINER_PIC_BRENDAN;
    else
        pic = (sWorking.character == DEFAULTS_CHARACTER_MAY) ? TRAINER_PIC_MAY : TRAINER_PIC_BRENDAN;

    if (sWorking.colorway == DEFAULTS_COLORWAY_RANDOM)
        colorway = tCycle % COLORWAY_COUNT;
    else
        colorway = sWorking.colorway;

    if (tSpriteId == SPRITE_NONE || tShownPic != pic)
    {
        if (tSpriteId != SPRITE_NONE)
            FreeAndDestroyTrainerPicSprite(tSpriteId);
        tSpriteId = CreateTrainerPicSprite(pic, TRUE, PIC_X, PIC_Y, 0, TAG_PREVIEW);
        gSprites[tSpriteId].oam.priority = 0;
        tShownPic = pic;
    }
    LoadPalette(GetColorwayPreviewPalette(pic, gTrainerPicInfo[pic].frontPic->paletteData, colorway),
                OBJ_PLTT_ID(gSprites[tSpriteId].oam.paletteNum), PLTT_SIZE_4BPP);
}

static void UpdateRandomCycle(u8 taskId)
{
    s16 *data = gTasks[taskId].data;

    if (sWorking.character != DEFAULTS_CHARACTER_RANDOM && sWorking.colorway != DEFAULTS_COLORWAY_RANDOM)
        return;
    if (++tTimer < RANDOM_CYCLE_FRAMES)
        return;
    tTimer = 0;
    tCycle++;
    UpdatePreview(taskId);
}

// --- Screen setup ------------------------------------------------------------

static void MainCB2(void)
{
    RunTasks();
    AnimateSprites();
    BuildOamBuffer();
    UpdatePaletteFade();
}

static void VBlankCB(void)
{
    LoadOam();
    ProcessSpriteCopyRequests();
    TransferPlttBuffer();
}

void CB2_InitNewGameDefaultsMenu(void)
{
    switch (gMain.state)
    {
    default:
    case 0:
        SetVBlankCallback(NULL);
        gMain.state++;
        break;
    case 1:
        DmaClearLarge16(3, (void *)(VRAM), VRAM_SIZE, 0x1000);
        DmaClear32(3, OAM, OAM_SIZE);
        DmaClear16(3, PLTT, PLTT_SIZE);
        SetGpuReg(REG_OFFSET_DISPCNT, 0);
        ResetBgsAndClearDma3BusyFlags(0);
        InitBgsFromTemplates(0, sDefaultsBgTemplates, ARRAY_COUNT(sDefaultsBgTemplates));
        ChangeBgX(0, 0, BG_COORD_SET);
        ChangeBgY(0, 0, BG_COORD_SET);
        ChangeBgX(1, 0, BG_COORD_SET);
        ChangeBgY(1, 0, BG_COORD_SET);
        InitWindows(sDefaultsWinTemplates);
        DeactivateAllTextPrinters();
        SetGpuReg(REG_OFFSET_WIN0H, 0);
        SetGpuReg(REG_OFFSET_WIN0V, 0);
        // As on the OPTION screen, rows other than the selected one are dimmed.
        // The preview picture is never dimmed.
        SetGpuReg(REG_OFFSET_WININ, WININ_WIN0_BG0 | WININ_WIN0_OBJ);
        SetGpuReg(REG_OFFSET_WINOUT, WINOUT_WIN01_BG0 | WINOUT_WIN01_BG1 | WINOUT_WIN01_OBJ | WINOUT_WIN01_CLR);
        SetGpuReg(REG_OFFSET_BLDCNT, BLDCNT_TGT1_BG0 | BLDCNT_EFFECT_DARKEN);
        SetGpuReg(REG_OFFSET_BLDALPHA, 0);
        SetGpuReg(REG_OFFSET_BLDY, 4);
        SetGpuReg(REG_OFFSET_DISPCNT, DISPCNT_WIN0_ON | DISPCNT_OBJ_ON | DISPCNT_OBJ_1D_MAP);
        ShowBg(0);
        ShowBg(1);
        gMain.state++;
        break;
    case 2:
        ResetPaletteFade();
        ScanlineEffect_Stop();
        ResetTasks();
        ResetSpriteData();
        FreeAllSpritePalettes();
        gMain.state++;
        break;
    case 3:
        LoadBgTiles(1, GetWindowFrameTilesPal(gSaveBlock2Ptr->optionsWindowFrameType)->tiles, 0x120, TILE_TOP_CORNER_L);
        LoadPalette(sDefaultsMenuBg_Pal, BG_PLTT_ID(0), sizeof(sDefaultsMenuBg_Pal));
        LoadPalette(GetWindowFrameTilesPal(gSaveBlock2Ptr->optionsWindowFrameType)->pal, BG_PLTT_ID(7), PLTT_SIZE_4BPP);
        LoadPalette(sDefaultsMenuText_Pal, BG_PLTT_ID(1), sizeof(sDefaultsMenuText_Pal));
        gMain.state++;
        break;
    case 4:
        if (!sReturningFromNaming)
        {
            LoadNewGameDefaults(&sWorking);
            sLoaded = sWorking;
            sReturnRow = ROW_NAME;
        }
        sReturningFromNaming = FALSE;
        PutWindowTilemap(WIN_HEADER);
        DrawHeader();
        PutWindowTilemap(WIN_ROWS);
        DrawAllRows();
        DrawFrames();
        gMain.state++;
        break;
    case 5:
    {
        u8 taskId = CreateTask(Task_DefaultsFadeIn, 0);
        s16 *data = gTasks[taskId].data;

        tRow = sReturnRow;
        tSpriteId = SPRITE_NONE;
        UpdatePreview(taskId);
        HighlightRow(tRow);
        BeginNormalPaletteFade(PALETTES_ALL, 0, 16, 0, RGB_BLACK);
        SetVBlankCallback(VBlankCB);
        SetMainCallback2(MainCB2);
        break;
    }
    }
}

// --- Input -------------------------------------------------------------------

static u32 StepSetting(u32 current, const u8 *order, u32 count, s32 delta)
{
    u32 i;

    for (i = 0; i < count; i++)
    {
        if (order[i] == current)
            break;
    }
    if (i == count)
        i = 0;
    return order[(i + count + delta) % count];
}

static void CloseScreen(u8 taskId)
{
    PlaySE(SE_SELECT);
    if (memcmp(&sWorking, &sLoaded, sizeof(sWorking)) != 0)
        SaveNewGameDefaults(&sWorking);
    BeginNormalPaletteFade(PALETTES_ALL, 0, 0, 16, RGB_BLACK);
    gTasks[taskId].func = Task_DefaultsFadeOut;
}

static void Task_DefaultsFadeIn(u8 taskId)
{
    if (!gPaletteFade.active)
        gTasks[taskId].func = Task_DefaultsInput;
}

static void Task_DefaultsInput(u8 taskId)
{
    s16 *data = gTasks[taskId].data;
    s32 delta = 0;

    UpdateRandomCycle(taskId);

    if (JOY_NEW(B_BUTTON))
    {
        CloseScreen(taskId);
        return;
    }
    if (JOY_NEW(A_BUTTON))
    {
        if (tRow == ROW_DONE)
        {
            CloseScreen(taskId);
        }
        else if (tRow == ROW_NAME)
        {
            PlaySE(SE_SELECT);
            BeginNormalPaletteFade(PALETTES_ALL, 0, 0, 16, RGB_BLACK);
            gTasks[taskId].func = Task_DefaultsFadeOut;
            sReturningFromNaming = TRUE;
        }
        return;
    }
    if (JOY_NEW(DPAD_UP))
    {
        tRow = (tRow == 0) ? ROW_COUNT - 1 : tRow - 1;
        HighlightRow(tRow);
        return;
    }
    if (JOY_NEW(DPAD_DOWN))
    {
        tRow = (tRow == ROW_COUNT - 1) ? 0 : tRow + 1;
        HighlightRow(tRow);
        return;
    }

    if (JOY_NEW(DPAD_LEFT))
        delta = -1;
    else if (JOY_NEW(DPAD_RIGHT))
        delta = 1;
    if (delta == 0)
        return;

    switch (tRow)
    {
    case ROW_CHARACTER:
        sWorking.character = StepSetting(sWorking.character, sCharacterOrder, ARRAY_COUNT(sCharacterOrder), delta);
        DrawRowValue(ROW_NAME); // the placeholder name follows the character
        break;
    case ROW_COLORWAY:
        sWorking.colorway = StepSetting(sWorking.colorway, sColorwayOrder, ARRAY_COUNT(sColorwayOrder), delta);
        break;
    case ROW_RIVAL:
        sWorking.rivalColorway = StepSetting(sWorking.rivalColorway, sRivalOrder, ARRAY_COUNT(sRivalOrder), delta);
        break;
    default:
        return;
    }
    PlaySE(SE_SELECT);
    DrawRowValue(tRow);
    CopyWindowToVram(WIN_ROWS, COPYWIN_GFX);
    tTimer = 0;
    UpdatePreview(taskId);
}

static void Task_DefaultsFadeOut(u8 taskId)
{
    s16 *data = gTasks[taskId].data;

    if (gPaletteFade.active)
        return;

    if (tSpriteId != SPRITE_NONE)
        FreeAndDestroyTrainerPicSprite(tSpriteId);
    sReturnRow = tRow;
    DestroyTask(taskId);
    FreeAllWindowBuffers();

    if (sReturningFromNaming)
    {
        u32 gender = (sWorking.character == DEFAULTS_CHARACTER_MAY) ? FEMALE : MALE;
        DoNamingScreen(NAMING_SCREEN_PLAYER, sWorking.name, gender, 0, 0, CB2_ReturnFromNaming);
    }
    else
    {
        SetMainCallback2(CB2_ReinitMainMenu);
    }
}

static void CB2_ReturnFromNaming(void)
{
    gMain.state = 0;
    SetMainCallback2(CB2_InitNewGameDefaultsMenu);
}
