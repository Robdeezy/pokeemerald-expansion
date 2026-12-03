// Custom: list of items registered to SELECT.
// Credits: TheXaman. Ported from the 1.11 fork to expansion 1.18.
#include "global.h"
#include "event_object_lock.h"
#include "field_player_avatar.h"
#include "gpu_regs.h"
#include "item.h"
#include "item_icon.h"
#include "item_menu.h"
#include "list_menu.h"
#include "malloc.h"
#include "map_name_popup.h"
#include "menu.h"
#include "menu_helpers.h"
#include "overworld.h"
#include "script.h"
#include "sound.h"
#include "sprite.h"
#include "string_util.h"
#include "strings.h"
#include "task.h"
#include "text.h"
#include "window.h"
#include "tx_registered_items_menu.h"
#include "constants/items.h"
#include "constants/songs.h"

#define SWAP_LINE_LENGTH 5
#define MAX_SHOWN_ITEMS  3

#define TAG_ITEM_ICON              5110
#define TAG_INDICATOR_ARROWS       TAG_ITEM_ICON
#define TILE_TAG_INDICATOR_ARROWS  0x13f8

#define NOT_SWAPPING 0xFF

#define tListTaskId data[5]

struct TxRegItemsMenu_Struct
{
    struct ListMenuItem listItems[REGISTERED_ITEMS_MAX + 1];
    u8 itemNames[REGISTERED_ITEMS_MAX + 1][ITEM_NAME_LENGTH + 10];
    u8 windowId;
    u8 toSwapPos;
    u8 spriteId;
    u8 spriteId2;
    u8 swapLineSpriteIds[SWAP_LINE_LENGTH];
    u8 swapLineSpriteIds2[SWAP_LINE_LENGTH];
};

static void TxRegItemsMenu_InitMenu(u8 taskId);
static void TxRegItemsMenu_InitDataAndCreateListMenu(u8 taskId);
static void TxRegItemsMenu_ProcessInput(u8 taskId);
static void TxRegItemsMenu_DoItemAction(u8 taskId);
static void TxRegItemsMenu_CloseMenu(u8 taskId);
static void TxRegItemsMenu_ItemSwapChoosePrompt(u8 taskId);
static void TxRegItemsMenu_HandleSwapInput(u8 taskId);
static void TxRegItemsMenu_CalculateUsedSlots(void);
static void TxRegItemsMenu_AllocateStruct(void);
static u8 TxRegItemsMenu_InitWindow(void);
static void TxRegItemsMenu_RefreshListMenu(void);
static void TxRegItemsMenu_MoveCursor(s32 id, bool8 onInit, struct ListMenu *list);
static void TxRegItemsMenu_PrintFunc(u8 windowId, u32 id, u8 yOffset);
static void TxRegItemsMenu_PrintItemIcon(u16 itemId);
static void TxRegItemsMenu_DoItemSwap(u8 taskId, bool8 canceled);
static void TxRegItemsMenu_StartScrollIndicator(void);
static void TxRegItemsMenu_UpdateSwapLinePos(u8 y);
static void TxRegItemsMenu_PrintSwappingCursor(u8 y, bool8 erase, u8 speed);
static void TxRegItemsMenu_MoveItemSlotInList(struct RegisteredItemSlot *slots, u32 from, u32 to);
static void TxRegItemsMenu_RemoveItemIcon(void);
static void TxRegItemsMenu_RemoveWindow(void);
static void TxRegItemsMenu_RemoveScrollIndicator(void);

static const struct WindowTemplate sTxRegItemsMenu_WindowTemplate =
{
    .bg = 0,
    .tilemapLeft = 1,
    .tilemapTop = 13,
    .width = 14,
    .height = 6,
    .paletteNum = 15,
    .baseBlock = 0x0001
};

static const struct ListMenuTemplate sTxRegItemsMenu_List =
{
    .items = NULL,
    .moveCursorFunc = TxRegItemsMenu_MoveCursor,
    .itemPrintFunc = TxRegItemsMenu_PrintFunc,
    .totalItems = 0,
    .maxShowed = 0,
    .windowId = 0,
    .header_X = 0,
    .item_X = 48,
    .cursor_X = 40,
    .upText_Y = 1,
    .cursorPal = 2,
    .fillValue = 1,
    .cursorShadowPal = 3,
    .lettersSpacing = FALSE,
    .itemVerticalPadding = 0,
    .scrollMultiple = LIST_NO_MULTIPLE_SCROLL,
    .fontId = FONT_NARROW,
};

static const u8 sSwapArrowTextColors[] = {TEXT_COLOR_WHITE, TEXT_COLOR_LIGHT_GRAY, TEXT_COLOR_DARK_GRAY, TEXT_COLOR_TRANSPARENT};

static EWRAM_DATA struct TxRegItemsMenu_Struct *sTxRegItemsMenu = NULL;
static EWRAM_DATA struct TxRegItemsMenu_ItemPageStruct sTxRegItemsMenuPageInfo = {0};

// Opened from the field by SELECT when more than one item is registered.
void TxRegItemsMenu_OpenMenu(void)
{
    u8 taskId = CreateTask(TaskDummy, 0);

    LockPlayerFieldControls();
    FreezeObjects_WaitForPlayer();
    HideMapNamePopUpWindow();
    gTasks[taskId].func = TxRegItemsMenu_InitMenu;
}

static void TxRegItemsMenu_InitMenu(u8 taskId)
{
    u8 offset = 0;
    u8 cursorStart = gSaveBlock1Ptr->registeredItemLastSelected;
    u8 count = TxRegItemsMenu_CountUsedRegisteredItemSlots();

    // Put the last used item in the middle row when the list scrolls
    if (cursorStart > 1 && count > MAX_SHOWN_ITEMS)
    {
        if (cursorStart == count - 1)
        {
            offset = cursorStart - 2;
            cursorStart = 2;
        }
        else
        {
            offset = cursorStart - 1;
            cursorStart = 1;
        }
    }

    sTxRegItemsMenuPageInfo.cursorPos = cursorStart;
    sTxRegItemsMenuPageInfo.itemsAbove = offset;
    sTxRegItemsMenuPageInfo.scrollIndicatorTaskId = TASK_NONE;
    sTxRegItemsMenuPageInfo.pageItems = MAX_SHOWN_ITEMS;
    TxRegItemsMenu_AllocateStruct();
    LoadListMenuSwapLineGfx_RegisteredItemsMenu();
    CreateSwapLineSprites_RegisteredItemsMenu(sTxRegItemsMenu->swapLineSpriteIds, SWAP_LINE_LENGTH);
    if (GetFlashLevel() > 0)
    {
        u32 i;
        CreateSwapLineSprites_RegisteredItemsMenu(sTxRegItemsMenu->swapLineSpriteIds2, SWAP_LINE_LENGTH);
        for (i = 0; i < SWAP_LINE_LENGTH; i++)
            gSprites[sTxRegItemsMenu->swapLineSpriteIds2[i]].oam.objMode = ST_OAM_OBJ_WINDOW;
    }
    gTasks[taskId].func = TxRegItemsMenu_InitDataAndCreateListMenu;
}

static void TxRegItemsMenu_InitDataAndCreateListMenu(u8 taskId)
{
    s16 *data = gTasks[taskId].data;

    TxRegItemsMenu_CalculateUsedSlots();
    SetCursorWithinListBounds(&sTxRegItemsMenuPageInfo.itemsAbove, &sTxRegItemsMenuPageInfo.cursorPos,
                              sTxRegItemsMenuPageInfo.pageItems, sTxRegItemsMenuPageInfo.count);
    TxRegItemsMenu_RefreshListMenu();
    tListTaskId = ListMenuInit(&gMultiuseListMenuTemplate, sTxRegItemsMenuPageInfo.itemsAbove, sTxRegItemsMenuPageInfo.cursorPos);
    TxRegItemsMenu_StartScrollIndicator();
    ScheduleBgCopyTilemapToVram(0);
    gTasks[taskId].func = TxRegItemsMenu_ProcessInput;
}

static void TxRegItemsMenu_ProcessInput(u8 taskId)
{
    s16 *data = gTasks[taskId].data;
    s32 id;

    if (JOY_NEW(SELECT_BUTTON))
    {
        ListMenuGetScrollAndRow(tListTaskId, &sTxRegItemsMenuPageInfo.itemsAbove, &sTxRegItemsMenuPageInfo.cursorPos);
        // SELECT on an item (not CANCEL) starts moving it
        if (sTxRegItemsMenuPageInfo.itemsAbove + sTxRegItemsMenuPageInfo.cursorPos != sTxRegItemsMenuPageInfo.count - 1)
        {
            PlaySE(SE_SELECT);
            TxRegItemsMenu_ItemSwapChoosePrompt(taskId);
        }
        return;
    }

    id = ListMenu_ProcessInput(tListTaskId);
    ListMenuGetScrollAndRow(tListTaskId, &sTxRegItemsMenuPageInfo.itemsAbove, &sTxRegItemsMenuPageInfo.cursorPos);
    switch (id)
    {
    case LIST_NOTHING_CHOSEN:
        break;
    case LIST_CANCEL:
        PlaySE(SE_SELECT);
        TxRegItemsMenu_CloseMenu(taskId);
        UnlockPlayerFieldControls();
        break;
    default:
        PlaySE(SE_SELECT);
        TxRegItemsMenu_DoItemAction(taskId);
        break;
    }
}

static void TxRegItemsMenu_DoItemAction(u8 taskId)
{
    u8 pos = sTxRegItemsMenuPageInfo.cursorPos + sTxRegItemsMenuPageInfo.itemsAbove;

    gSaveBlock1Ptr->registeredItemLastSelected = pos;
    TxRegItemsMenu_CloseMenu(taskId);
    // Locks the controls again itself and unlocks them once the item is done
    if (!UseRegisteredKeyItemOnField(pos))
        UnlockPlayerFieldControls();
}

static void TxRegItemsMenu_CloseMenu(u8 taskId)
{
    s16 *data = gTasks[taskId].data;

    TxRegItemsMenu_RemoveItemIcon();
    TxRegItemsMenu_RemoveScrollIndicator();
    DestroyListMenuTask(tListTaskId, NULL, NULL);
    DestroySwapLineSprites(sTxRegItemsMenu->swapLineSpriteIds, SWAP_LINE_LENGTH);
    if (GetFlashLevel() > 0)
        DestroySwapLineSprites(sTxRegItemsMenu->swapLineSpriteIds2, SWAP_LINE_LENGTH);
    TxRegItemsMenu_RemoveWindow();
    TRY_FREE_AND_SET_NULL(sTxRegItemsMenu);
    ScriptUnfreezeObjectEvents();
    DestroyTask(taskId);
}

static void TxRegItemsMenu_ItemSwapChoosePrompt(u8 taskId)
{
    s16 *data = gTasks[taskId].data;

    ListMenuSetTemplateField(tListTaskId, LISTFIELD_CURSORKIND, CURSOR_INVISIBLE);
    sTxRegItemsMenu->toSwapPos = sTxRegItemsMenuPageInfo.itemsAbove + sTxRegItemsMenuPageInfo.cursorPos;
    TxRegItemsMenu_PrintSwappingCursor(ListMenuGetYCoordForPrintingArrowCursor(tListTaskId), FALSE, 0);
    TxRegItemsMenu_UpdateSwapLinePos(sTxRegItemsMenu->toSwapPos);
    gTasks[taskId].func = TxRegItemsMenu_HandleSwapInput;
}

static void TxRegItemsMenu_HandleSwapInput(u8 taskId)
{
    s16 *data = gTasks[taskId].data;
    s32 id;

    if (JOY_NEW(SELECT_BUTTON))
    {
        ListMenuGetScrollAndRow(tListTaskId, &sTxRegItemsMenuPageInfo.itemsAbove, &sTxRegItemsMenuPageInfo.cursorPos);
        TxRegItemsMenu_DoItemSwap(taskId, FALSE);
        return;
    }

    id = ListMenu_ProcessInput(tListTaskId);
    ListMenuGetScrollAndRow(tListTaskId, &sTxRegItemsMenuPageInfo.itemsAbove, &sTxRegItemsMenuPageInfo.cursorPos);
    SetSwapLineSpritesInvisibility(sTxRegItemsMenu->swapLineSpriteIds, SWAP_LINE_LENGTH, FALSE);
    if (GetFlashLevel() > 0)
        SetSwapLineSpritesInvisibility(sTxRegItemsMenu->swapLineSpriteIds2, SWAP_LINE_LENGTH, FALSE);
    TxRegItemsMenu_UpdateSwapLinePos(sTxRegItemsMenuPageInfo.cursorPos);
    switch (id)
    {
    case LIST_NOTHING_CHOSEN:
        break;
    case LIST_CANCEL:
        // A on the CANCEL row drops the item at the end; B cancels the move
        TxRegItemsMenu_DoItemSwap(taskId, !JOY_NEW(A_BUTTON));
        break;
    default:
        TxRegItemsMenu_DoItemSwap(taskId, FALSE);
        break;
    }
}

static void TxRegItemsMenu_DoItemSwap(u8 taskId, bool8 canceled)
{
    s16 *data = gTasks[taskId].data;
    u16 to = sTxRegItemsMenuPageInfo.itemsAbove + sTxRegItemsMenuPageInfo.cursorPos;
    u16 lastSelectedItemId = gSaveBlock1Ptr->registeredItems[gSaveBlock1Ptr->registeredItemLastSelected].itemId;

    PlaySE(SE_SELECT);
    DestroyListMenuTask(tListTaskId, &sTxRegItemsMenuPageInfo.itemsAbove, &sTxRegItemsMenuPageInfo.cursorPos);
    if (!canceled && sTxRegItemsMenu->toSwapPos != to && sTxRegItemsMenu->toSwapPos != to - 1)
    {
        u8 lastSelected;

        TxRegItemsMenu_MoveItemSlotInList(gSaveBlock1Ptr->registeredItems, sTxRegItemsMenu->toSwapPos, to);
        lastSelected = TxRegItemsMenu_GetRegisteredItemIndex(lastSelectedItemId);
        gSaveBlock1Ptr->registeredItemLastSelected = (lastSelected == 0xFF) ? 0 : lastSelected;
        TxRegItemsMenu_RefreshListMenu();
    }
    if (sTxRegItemsMenu->toSwapPos < to)
        sTxRegItemsMenuPageInfo.cursorPos--;
    SetSwapLineSpritesInvisibility(sTxRegItemsMenu->swapLineSpriteIds, SWAP_LINE_LENGTH, TRUE);
    if (GetFlashLevel() > 0)
        SetSwapLineSpritesInvisibility(sTxRegItemsMenu->swapLineSpriteIds2, SWAP_LINE_LENGTH, TRUE);
    sTxRegItemsMenu->toSwapPos = NOT_SWAPPING;
    tListTaskId = ListMenuInit(&gMultiuseListMenuTemplate, sTxRegItemsMenuPageInfo.itemsAbove, sTxRegItemsMenuPageInfo.cursorPos);
    ScheduleBgCopyTilemapToVram(0);
    gTasks[taskId].func = TxRegItemsMenu_ProcessInput;
}

// Menu helpers
static void TxRegItemsMenu_AllocateStruct(void)
{
    sTxRegItemsMenu = AllocZeroed(sizeof(*sTxRegItemsMenu));
    sTxRegItemsMenu->windowId = WINDOW_NONE;
    sTxRegItemsMenu->toSwapPos = NOT_SWAPPING;
    sTxRegItemsMenu->spriteId = SPRITE_NONE;
    sTxRegItemsMenu->spriteId2 = SPRITE_NONE;
}

static u8 TxRegItemsMenu_InitWindow(void)
{
    if (sTxRegItemsMenu->windowId == WINDOW_NONE)
    {
        sTxRegItemsMenu->windowId = AddWindow(&sTxRegItemsMenu_WindowTemplate);
        DrawStdFrameWithCustomTileAndPalette(sTxRegItemsMenu->windowId, FALSE, 0x214, 0xE);
        ScheduleBgCopyTilemapToVram(0);
    }
    return sTxRegItemsMenu->windowId;
}

static void TxRegItemsMenu_CalculateUsedSlots(void)
{
    // The list holds every registered item plus CANCEL
    TxRegItemsMenu_CompactRegisteredItems();
    sTxRegItemsMenuPageInfo.count = gSaveBlock1Ptr->registeredItemListCount + 1;
    sTxRegItemsMenuPageInfo.pageItems = min(sTxRegItemsMenuPageInfo.count, MAX_SHOWN_ITEMS);
}

static void TxRegItemsMenu_RefreshListMenu(void)
{
    u32 i;
    u8 windowId = TxRegItemsMenu_InitWindow();

    LoadMessageBoxAndBorderGfx();
    SetStandardWindowBorderStyle(windowId, FALSE);

    for (i = 0; i < sTxRegItemsMenuPageInfo.count - 1; i++)
    {
        CopyItemName(gSaveBlock1Ptr->registeredItems[i].itemId, sTxRegItemsMenu->itemNames[i]);
        sTxRegItemsMenu->listItems[i].name = sTxRegItemsMenu->itemNames[i];
        sTxRegItemsMenu->listItems[i].id = i;
    }
    StringCopy(sTxRegItemsMenu->itemNames[i], gText_Cancel2);
    sTxRegItemsMenu->listItems[i].name = sTxRegItemsMenu->itemNames[i];
    sTxRegItemsMenu->listItems[i].id = LIST_CANCEL;

    gMultiuseListMenuTemplate = sTxRegItemsMenu_List;
    gMultiuseListMenuTemplate.windowId = windowId;
    gMultiuseListMenuTemplate.totalItems = sTxRegItemsMenuPageInfo.count;
    gMultiuseListMenuTemplate.items = sTxRegItemsMenu->listItems;
    gMultiuseListMenuTemplate.maxShowed = MAX_SHOWN_ITEMS;
}

static void TxRegItemsMenu_MoveCursor(s32 id, bool8 onInit, struct ListMenu *list)
{
    if (onInit != TRUE)
        PlaySE(SE_SELECT);
    if (sTxRegItemsMenu->toSwapPos == NOT_SWAPPING)
    {
        TxRegItemsMenu_RemoveItemIcon();
        if (id != LIST_CANCEL)
            TxRegItemsMenu_PrintItemIcon(gSaveBlock1Ptr->registeredItems[id].itemId);
        else
            TxRegItemsMenu_PrintItemIcon(ITEM_LIST_END); // "Return" arrow
    }
}

static void TxRegItemsMenu_PrintFunc(u8 windowId, u32 id, u8 yOffset)
{
    if ((s32)id != LIST_CANCEL && sTxRegItemsMenu->toSwapPos != NOT_SWAPPING)
        TxRegItemsMenu_PrintSwappingCursor(yOffset, sTxRegItemsMenu->toSwapPos != (u8)id, TEXT_SKIP_DRAW);
}

static void TxRegItemsMenu_PrintItemIcon(u16 itemId)
{
    u8 spriteId;
    bool8 handleFlash = FALSE;

    // In dark caves the icon also cuts a hole in the darkness, through the object window
    if (GetFlashLevel() > 0)
    {
        handleFlash = TRUE;
        SetGpuRegBits(REG_OFFSET_DISPCNT, DISPCNT_OBJWIN_ON);
        SetGpuRegBits(REG_OFFSET_WINOUT, WINOUT_WINOBJ_OBJ);
    }

    if (sTxRegItemsMenu->spriteId == SPRITE_NONE)
    {
        FreeSpriteTilesByTag(TAG_ITEM_ICON);
        FreeSpritePaletteByTag(TAG_ITEM_ICON);
        spriteId = AddItemIconSprite(TAG_ITEM_ICON, TAG_ITEM_ICON, itemId);
        if (spriteId != MAX_SPRITES)
        {
            sTxRegItemsMenu->spriteId = spriteId;
            gSprites[spriteId].oam.priority = 0;
            gSprites[spriteId].x2 = 32;
            gSprites[spriteId].y2 = 132;
        }
    }

    if (handleFlash && sTxRegItemsMenu->spriteId2 == SPRITE_NONE)
    {
        spriteId = AddItemIconSprite(TAG_ITEM_ICON, TAG_ITEM_ICON, itemId);
        if (spriteId != MAX_SPRITES)
        {
            sTxRegItemsMenu->spriteId2 = spriteId;
            gSprites[spriteId].oam.priority = 0;
            gSprites[spriteId].x2 = 32;
            gSprites[spriteId].y2 = 132;
            gSprites[spriteId].oam.objMode = ST_OAM_OBJ_WINDOW;
        }
    }
}

static void TxRegItemsMenu_StartScrollIndicator(void)
{
    if (sTxRegItemsMenuPageInfo.scrollIndicatorTaskId == TASK_NONE)
        sTxRegItemsMenuPageInfo.scrollIndicatorTaskId = AddScrollIndicatorArrowPairParameterized(SCROLL_ARROW_UP, 28, 110, 148,
                                                            sTxRegItemsMenuPageInfo.count - sTxRegItemsMenuPageInfo.pageItems,
                                                            TILE_TAG_INDICATOR_ARROWS, TAG_INDICATOR_ARROWS,
                                                            &sTxRegItemsMenuPageInfo.itemsAbove);
}

static void TxRegItemsMenu_UpdateSwapLinePos(u8 y)
{
    UpdateSwapLineSpritesPos(sTxRegItemsMenu->swapLineSpriteIds, SWAP_LINE_LENGTH, 48, (y + 1) * 16 + 90);
    if (GetFlashLevel() > 0)
        UpdateSwapLineSpritesPos(sTxRegItemsMenu->swapLineSpriteIds2, SWAP_LINE_LENGTH, 48, (y + 1) * 16 + 90);
}

static void TxRegItemsMenu_PrintSwappingCursor(u8 y, bool8 erase, u8 speed)
{
    u8 x = 40;
    u8 windowId = sTxRegItemsMenu->windowId;

    if (erase)
        FillWindowPixelRect(windowId, PIXEL_FILL(1), x, y, GetMenuCursorDimensionByFont(FONT_NORMAL, 0), GetMenuCursorDimensionByFont(FONT_NORMAL, 1));
    else
        AddTextPrinterParameterized4(windowId, FONT_NORMAL, x, y, 0, 0, sSwapArrowTextColors, speed, gText_SelectorArrow2);
}

static void TxRegItemsMenu_RemoveItemIcon(void)
{
    if (sTxRegItemsMenu->spriteId != SPRITE_NONE)
    {
        FreeSpriteTilesByTag(TAG_ITEM_ICON);
        FreeSpritePaletteByTag(TAG_ITEM_ICON);
        DestroySprite(&gSprites[sTxRegItemsMenu->spriteId]);
        sTxRegItemsMenu->spriteId = SPRITE_NONE;
    }

    if (sTxRegItemsMenu->spriteId2 != SPRITE_NONE)
    {
        FreeSpriteTilesByTag(TAG_ITEM_ICON);
        FreeSpritePaletteByTag(TAG_ITEM_ICON);
        DestroySprite(&gSprites[sTxRegItemsMenu->spriteId2]);
        sTxRegItemsMenu->spriteId2 = SPRITE_NONE;
    }
}

static void TxRegItemsMenu_RemoveWindow(void)
{
    if (sTxRegItemsMenu->windowId != WINDOW_NONE)
    {
        ClearStdWindowAndFrameToTransparent(sTxRegItemsMenu->windowId, FALSE);
        ClearWindowTilemap(sTxRegItemsMenu->windowId);
        ScheduleBgCopyTilemapToVram(0);
        RemoveWindow(sTxRegItemsMenu->windowId);
        sTxRegItemsMenu->windowId = WINDOW_NONE;
    }
}

static void TxRegItemsMenu_RemoveScrollIndicator(void)
{
    if (sTxRegItemsMenuPageInfo.scrollIndicatorTaskId != TASK_NONE)
    {
        RemoveScrollIndicatorArrowPair(sTxRegItemsMenuPageInfo.scrollIndicatorTaskId);
        sTxRegItemsMenuPageInfo.scrollIndicatorTaskId = TASK_NONE;
    }
}

// Registered item list helpers, also used by the bag and the field
static void TxRegItemsMenu_MoveItemSlotInList(struct RegisteredItemSlot *slots, u32 from, u32 to)
{
    s32 i;
    struct RegisteredItemSlot moved;

    if (from == to)
        return;

    moved = slots[from];
    if (to > from)
    {
        to--;
        for (i = from; i < (s32)to; i++)
            slots[i] = slots[i + 1];
    }
    else
    {
        for (i = from; i > (s32)to; i--)
            slots[i] = slots[i - 1];
    }
    slots[to] = moved;
}

u8 TxRegItemsMenu_CountUsedRegisteredItemSlots(void)
{
    u32 i;
    u8 usedSlots = 0;

    for (i = 0; i < REGISTERED_ITEMS_MAX; i++)
    {
        if (gSaveBlock1Ptr->registeredItems[i].itemId != ITEM_NONE)
            usedSlots++;
    }
    return usedSlots;
}

// Keeps registeredItemLastSelected on the same item after slot "index" is emptied
static void TxRegItemsMenu_ChangeLastSelectedItemIndex(u8 index)
{
    if (gSaveBlock1Ptr->registeredItemLastSelected == index)
        gSaveBlock1Ptr->registeredItemLastSelected = 0;
    else if (index < gSaveBlock1Ptr->registeredItemLastSelected)
        gSaveBlock1Ptr->registeredItemLastSelected--;
}

void TxRegItemsMenu_RemoveRegisteredItem(u16 itemId)
{
    u8 index = TxRegItemsMenu_GetRegisteredItemIndex(itemId);

    if (itemId == ITEM_NONE || index == 0xFF)
        return;

    gSaveBlock1Ptr->registeredItems[index].itemId = ITEM_NONE;
    TxRegItemsMenu_ChangeLastSelectedItemIndex(index);
    TxRegItemsMenu_CompactRegisteredItems();
}

// Moves the registered items to the front of the list, keeping their order
void TxRegItemsMenu_CompactRegisteredItems(void)
{
    u32 i;
    u32 count = 0;

    for (i = 0; i < REGISTERED_ITEMS_MAX; i++)
    {
        if (gSaveBlock1Ptr->registeredItems[i].itemId != ITEM_NONE)
            gSaveBlock1Ptr->registeredItems[count++] = gSaveBlock1Ptr->registeredItems[i];
    }
    for (i = count; i < REGISTERED_ITEMS_MAX; i++)
        gSaveBlock1Ptr->registeredItems[i].itemId = ITEM_NONE;

    gSaveBlock1Ptr->registeredItemListCount = count;
    if (gSaveBlock1Ptr->registeredItemLastSelected >= count)
        gSaveBlock1Ptr->registeredItemLastSelected = 0;
}

bool8 TxRegItemsMenu_CheckRegisteredHasItem(u16 itemId)
{
    return itemId != ITEM_NONE && TxRegItemsMenu_GetRegisteredItemIndex(itemId) != 0xFF;
}

u8 TxRegItemsMenu_GetRegisteredItemIndex(u16 itemId)
{
    u32 i;

    for (i = 0; i < REGISTERED_ITEMS_MAX; i++)
    {
        if (gSaveBlock1Ptr->registeredItems[i].itemId == itemId)
            return i;
    }
    return 0xFF;
}

// Returns FALSE when the list is full
bool8 TxRegItemsMenu_AddRegisteredItem(u16 itemId)
{
    u32 i;

    if (TxRegItemsMenu_CheckRegisteredHasItem(itemId))
        return TRUE;

    for (i = 0; i < REGISTERED_ITEMS_MAX; i++)
    {
        if (gSaveBlock1Ptr->registeredItems[i].itemId == ITEM_NONE)
        {
            gSaveBlock1Ptr->registeredItems[i].itemId = itemId;
            TxRegItemsMenu_CompactRegisteredItems();
            return TRUE;
        }
    }
    return FALSE;
}

void TxRegItemsMenu_RegisteredItemsMenuNewGame(void)
{
    u32 i;

    for (i = 0; i < REGISTERED_ITEMS_MAX; i++)
        gSaveBlock1Ptr->registeredItems[i].itemId = ITEM_NONE;
    gSaveBlock1Ptr->registeredItemLastSelected = 0;
    gSaveBlock1Ptr->registeredItemListCount = 0;
}
