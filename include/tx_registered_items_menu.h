#ifndef GUARD_TX_REGISTERED_ITEMS_MENU_H
#define GUARD_TX_REGISTERED_ITEMS_MENU_H

// Custom: a list of up to REGISTERED_ITEMS_MAX items registered to SELECT.
// Credits: TheXaman (menu), ghoulslash (bag registration).

struct TxRegItemsMenu_ItemPageStruct
{
    u16 cursorPos;
    u16 itemsAbove;
    u8 pageItems;
    u8 count;
    u8 scrollIndicatorTaskId;
};

void TxRegItemsMenu_RegisteredItemsMenuNewGame(void);
void TxRegItemsMenu_OpenMenu(void);
u8 TxRegItemsMenu_CountUsedRegisteredItemSlots(void);
void TxRegItemsMenu_RemoveRegisteredItem(u16 itemId);
void TxRegItemsMenu_CompactRegisteredItems(void);
bool8 TxRegItemsMenu_AddRegisteredItem(u16 itemId);
bool8 TxRegItemsMenu_CheckRegisteredHasItem(u16 itemId);
u8 TxRegItemsMenu_GetRegisteredItemIndex(u16 itemId);

#endif // GUARD_TX_REGISTERED_ITEMS_MENU_H
