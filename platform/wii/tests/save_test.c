/* A save file: the same 8 KB on little- and big-endian hosts, and it reads back. */
#include "common.h"
#include <string.h>
#include "pe1/battle_modifiers.h"
#include "pe1/game_state.h"
#include "pe1/memcard.h"
#include "pe1/save.h"
#include "pe1/save_tail_state.h"
#include "check.h"

extern AyaBattleState g_AyaBattleStateInitial;
extern u32 g_ScriptVariableBank[512];

/* What the save flow calls in the menus. */
int g_FieldMoveLock, g_SceneDispatchToken;
void Battle_DispatchSpecialAction(int action) { (void)action; }
void MenuWidget_InitPool(void) {}
void MenuWidget_NavScrollTo(int base) { (void)base; }
void Menu_CreateNotificationDialog(int message, int suffix) { (void)message; (void)suffix; }
void Menu_CreateTwoLineDialog(int first, int second) { (void)first; (void)second; }
void Menu_DestroyMemCardProgressWidget(void) {}
int Menu_GetBattleEquipMode(void) { return 0; }
void Menu_SetDeferredCallback(void (*callback)(void)) { (void)callback; }
int Save_GetCurrentMapNumber(void) { return 0; }
void Save_RestoreHeader(void) {}
int Inv_ValidateSavedInventory(const SaveRuntimeState *state) { (void)state; return 1; }

static void Fill(void) {
    AyaSaveState *aya = &g_AyaSaveState;
    memset(&g_SaveRuntimeState, 0, sizeof(g_SaveRuntimeState));
    memcpy(g_SaveRuntimeState.windows.header.saveName, "WiiSave", 8);
    memcpy(g_SaveRuntimeState.windows.header.ayaName, "Aya", 4);
    g_SaveRuntimeState.windows.header.playTimeMinutes = 0x01020304;
    g_SaveRuntimeState.windows.header.gameTimeMinutes = 0x05060708;
    g_SaveRuntimeState.playTimeClass = 0x1234; g_SaveRuntimeState.currentMapNumber = 0x2345;
    aya->total_exp = 123456; aya->max_hp = 345; aya->current_hp = 299; aya->level = 12;
    aya->inventory_slot_count = 20; aya->bonus_points = 98765; aya->pe_bonus_pool = 777;
    aya->equipped_weapon_slot = 0; aya->equipped_armor_slot = -1; aya->parasite_spell_flags = 0x00012345;
    for (int i = 0; i < 9; ++i) aya->stats.transfer[i] = 0x300 + i;
    aya->menu_clamp_value = 0x3D; aya->blend_color = 0x00404142;
    aya->inventory_items[0] = 0x100; aya->inventory_items[1] = 0x12;
    InventoryRuntime *inv = &g_InventoryRuntime;
    inv->equipment[0] = (ItemDataRecord){.iconId = 3, .itemId = 7, .kind = 1, .ammo = 0x1234, .reserveAmmo = 300,
                                         .bonusStats = {-2, 5, 0x102}, .tailCount = 2, .tailData = {9, 8}};
    inv->storage[99] = 0x55; inv->specialStorage[0] = 515; inv->specialStorage[81] = 0x66;
    for (int i = 0; i < 6; ++i) g_SaveRuntimeState.categoryCounts[i] = 1000 + i;
    for (int i = 0; i < 512; ++i) g_ScriptVariableBank[i] = 0x01000203u * i;
    D_8009D2E8 = 0x10; g_SceneDispatchToken = 0xA80030C8; g_GameStateFlags = 0x00010001;
    g_GameState.saved_state_004 = 0x0A0B; g_GameState.room_type = 3; g_GameState.requested_entity_bank = 4;
    g_GameState.current_story_day = 2; g_GameState.story_day_flags = 1;
    g_AyaBattleState = g_AyaBattleStateInitial;
    g_AyaBattleState.action = &g_SavedBattleStateTail; g_AyaBattleState.attributes = &g_BattleEquipStateBlock;
    Combatant *combat = (Combatant *)&g_AyaBattleState;
    combat->curHP = 299; combat->statusTimer46 = 0x4647; combat->knockbackAngle = -300; combat->stateFlags = 0x00123456;
    combat->panelAux_y = 0x6465;
    memset(&g_SavedBattleStateTail, 0, sizeof(g_SavedBattleStateTail));
    g_SavedBattleStateTail.weapon = (WeaponListOutput){11, 22, 33, 44, 0x55667788, {0x99AABBCC}, {0xDDEEFF00}};
    g_BattleEquipStateBlock.parameterWord.raw = 0x0F1E2D3C; g_BattleEquipStateBlock.effectFlags = 0x4B5A6978;
}

void Test_Save(void) {
    static u8 file[0x2000];
    char path[] = "bu00:BASLUS-006620000000A";
    Combatant *combat = (Combatant *)&g_AyaBattleState;
    const u8 *state = g_MemCardFileBuffer + 0x100, *tail = state + 0x12E4;
    CHECK(((Combatant *)&g_AyaBattleStateInitial)->maxHP, 45);
    CHECK(((Combatant *)&g_AyaBattleStateInitial)->stat1E, 20);
    CHECK(((Combatant *)&g_AyaBattleStateInitial)->stat20, 20);
    CHECK(((Combatant *)&g_AyaBattleStateInitial)->stat22, 25);
    CHECK(((Combatant *)&g_AyaBattleStateInitial)->field04.bytes.rank, 1);
    Fill();
    CHECK(Save_BuildCardFile(path), 0);
    unsigned sum = 2166136261u;
    for (int i = 0; i < 0x2000; ++i) sum = (sum ^ g_MemCardFileBuffer[i]) * 16777619u;
    CHECK(sum, 0xDB7CBDA0);
    CHECK(g_MemCardFileBuffer[0], 'S'); CHECK(g_MemCardFileBuffer[1], 'C');
    CHECK(state[0x20], 123456 & 255); CHECK(state[0x26], 345 & 255); CHECK(state[0x27], 1);
    CHECK(state[0xCC + 0x0A], 0x34); CHECK(tail[0x804], 0xC8); CHECK(tail[0x818 + 0x1C], 45);
    memcpy(file, g_MemCardFileBuffer, sizeof(file));

    memset(&g_SaveRuntimeState, 0x5A, sizeof(g_SaveRuntimeState));
    memset(g_ScriptVariableBank, 0x5A, sizeof(u32) * 512);
    memset(&g_AyaBattleState, 0x5A, sizeof(g_AyaBattleState));
    memset(&g_SavedBattleStateTail, 0, sizeof(g_SavedBattleStateTail));
    g_SceneDispatchToken = 0;
    Save_LoadCardFileIntoRuntime();
    CHECK(g_MemCardLoadSucceeded, 1);
    CHECK(g_AyaSaveState.total_exp, 123456); CHECK(g_AyaSaveState.max_hp, 345); CHECK(g_AyaSaveState.pe_bonus_pool, 777);
    CHECK(g_AyaSaveState.bonus_points, 98765); CHECK(g_AyaSaveState.stats.transfer[8], 0x308);
    CHECK(g_AyaSaveState.inventory_items[1], 0x12); CHECK(g_AyaSaveState.blend_color, 0x00404142);
    CHECK(g_InventoryRuntime.equipment[0].ammo, 0x1234); CHECK(g_InventoryRuntime.equipment[0].bonusStats[0], -2);
    CHECK(g_InventoryRuntime.equipment[0].bonusStats[2], 0x102); CHECK(g_InventoryRuntime.specialStorage[81], 0x66);
    CHECK(g_SaveRuntimeState.categoryCounts[5], 1005); CHECK(g_ScriptVariableBank[511], 0x01000203u * 511);
    CHECK(g_SceneDispatchToken, 0xA80030C8); CHECK(g_GameState.saved_state_004, 0x0A0B);
    CHECK(g_GameState.room_type, 3); CHECK(g_GameState.current_story_day, 2);
    CHECK(combat->curHP, 299); CHECK(combat->maxHP, 45); CHECK(combat->exp_or_acc, 0x500000);
    CHECK(combat->statusTimer46, 0x4647); CHECK(combat->knockbackAngle, -300); CHECK(combat->stateFlags, 0x00123456);
    CHECK(combat->panelAux_y, 0x6465); CHECK(g_SavedBattleStateTail.weapon.kind, 44);
    CHECK(g_SavedBattleStateTail.weapon.effects.word, 0xDDEEFF00); CHECK(g_BattleEquipStateBlock.effectFlags, 0x4B5A6978);

    memcpy(g_MemCardFileBuffer, file, sizeof(file)); /* one damaged byte is refused */
    g_MemCardFileBuffer[0x400] ^= 1;
    Save_LoadCardFileIntoRuntime();
    CHECK(g_MemCardLoadSucceeded, 0);
}
