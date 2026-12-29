/* Battle flags: words the game reads both whole, with masks, and by named bits;
 * and the identity halfwords scripts write a byte at a time. */
#include "common.h"
#include <string.h>
#include "pe1/battle.h"
#include "pe1/battle_ailment.h"
#include "pe1/battle_runtime.h"
#include "pe1/field_actor.h"
#include "pe1/game_state.h"
#include "pe1/aya.h"
#include "pe1/battle_modifiers.h"
#include "pe1/inventory.h"
#include "pe1/inventory_state.h"
#include "pe1/room_floor.h"
#include "pe1/save.h"
#include "pe1/save_blob.h"
#include "pe1/textbox.h"
#include "pe1/player_entity.h"
#include "pe1/save_slot_metadata.h"
#include "pe1/weapon_list_output.h"
#include "check.h"

void Battle_CopyPadStateToRecord(void);
void Battle_SyncEnemyAttributes(void);
void Inv_BuildArmorList(BattleAttributes *out);
void Entity_WriteFieldByCmd(FieldActor *actor, s32 command, s32 value);
s32 Battle_GetEnemyContextField(FieldActor *actor, s32 field);
int Battle_GetContextField(int field);
void Battle_SetContextField(int field, int value);
int Entity_TriggerAnimEvent(BattleEntity *entity, u8 slot);
void Save_DrawSlotMetadata(void);

static ItemDataRecord s_Item;

/* Setting only `field` of a zero word must set exactly `mask`. */
#define CHECK_BITS(type, field, mask) do {                                       \
        union { u32 word; type bits; } view = {0};                               \
        view.bits.field = -1; CHECK(view.word, mask);                            \
        view.word = ~(u32)(mask); CHECK(view.bits.field, 0);                     \
    } while (0)
#define CHECK_VIEW_BITS(type, view_name, raw_name, field, mask) do {             \
        type view = {0};                                                         \
        view.view_name.field = -1; CHECK(view.raw_name, mask);                   \
    } while (0)

static void Layouts(void) {
    CHECK_BITS(BattleAttackBits, count, 0x3FF); CHECK_BITS(BattleAttackBits, power, 0xFFC00);
    CHECK_BITS(BattleAttackBits, category, 0x300000);
    CHECK_BITS(BattleTurnBits, actions, 0xF); CHECK_BITS(BattleTurnBits, slot, 0x30);
    CHECK_BITS(BattleTurnBits, mode, 0xC0); CHECK_BITS(BattleTurnBits, element8, 0x100);
    CHECK_BITS(BattleTurnBits, element9, 0x200); CHECK_BITS(BattleTurnBits, element10, 0x400);
    CHECK_BITS(BattleTurnBits, element11, 0x800); CHECK_BITS(BattleTurnBits, element12, 0x1000);
    CHECK_BITS(BattleTurnBits, hitState, 0x6000); CHECK_BITS(BattleTurnBits, flag15, 0x8000);
    CHECK_BITS(BattleTurnBits, flag16, 0x10000); CHECK_BITS(BattleTurnBits, flag17, 0x20000);
    CHECK_BITS(BattleEffectBits, resistPoison, EFFECT_RESIST_POISON);
    CHECK_BITS(BattleEffectBits, resistConfusion, EFFECT_RESIST_CONFUSION);
    CHECK_BITS(BattleEffectBits, resistDarkness, EFFECT_RESIST_DARKNESS);
    CHECK_BITS(BattleEffectBits, resistStiffness, EFFECT_RESIST_STIFFNESS);
    CHECK_BITS(BattleEffectBits, resistSteal, EFFECT_RESIST_STEAL);
    CHECK_BITS(BattleEffectBits, armorMode, 0x1E0); CHECK_BITS(BattleEffectBits, mod14, 0x200);
    CHECK_BITS(BattleEffectBits, mod16, 0x400); CHECK_BITS(BattleEffectBits, mod11, 0x800);
    CHECK_BITS(BattleEffectBits, mod17, 0x1000); CHECK_BITS(BattleEffectBits, mod12, 0x2000);
    CHECK_BITS(BattleEffectBits, autoMedicine, EFFECT_AUTO_MEDICINE);
    CHECK_BITS(BattleEffectBits, autoCure, EFFECT_AUTO_CURE);
    CHECK_BITS(BattleEffectBits, mod13, 0x10000); CHECK_BITS(BattleEffectBits, mod15, 0x20000);
    CHECK_BITS(EnemyCoreFlagBits, hitState, 0x6000); CHECK_BITS(EnemyCoreFlagBits, reaction, 0x38000);
    CHECK_BITS(EnemyCoreFlagBits, category, 0xC0000);
    CHECK_BITS(CombatantStateBits, poison, AYA_POISON_MASK);
    CHECK_BITS(CombatantStateBits, confusion, AYA_CONFUSION_MASK);
    CHECK_BITS(CombatantStateBits, darkness, AYA_DARKNESS_MASK);
    CHECK_BITS(CombatantStateBits, stiffness, AYA_STIFFNESS_MASK);
    CHECK_BITS(CombatantStateBits, haste, AYA_HASTE); CHECK_BITS(CombatantStateBits, barrier, AYA_BARRIER);
    CHECK_BITS(CombatantStateBits, geneHeal, AYA_GENE_HEAL);
    CHECK_BITS(CombatantStateBits, preraise, AYA_PRERAISE);
    /* What the scan command writes, as the scan panel tests it. */
    CHECK_VIEW_BITS(BattleResultFlags, bits, flags, messageId, 0xFF);
    CHECK_VIEW_BITS(BattleResultFlags, bits, flags, infoPanel, 0x300);
    CHECK_VIEW_BITS(BattleResultFlags, bits, flags, scanPairC0, 0xC00);
    CHECK_VIEW_BITS(BattleResultFlags, bits, flags, scanPair3, 0x1000);
    CHECK_VIEW_BITS(BattleResultFlags, bits, flags, scanPairC, 0x2000);
    CHECK_VIEW_BITS(BattleResultFlags, bits, flags, scanPair30, 0x4000);
    CHECK_VIEW_BITS(BattleResultFlags, bits, flags, scanPairC000, 0x8000);
    CHECK_VIEW_BITS(BattleResultFlags, bits, flags, scanPair30000, 0x10000);
    CHECK_VIEW_BITS(BattleResultFlags, bits, flags, scanPair3000, 0x20000);
    CHECK_VIEW_BITS(BattleResultFlags, bits, flags, scanPairC00, 0x40000);
}

static void WeaponAndArmor(void) {
    /* The words built from an item, copied to the actor, and read with masks. */
    static BattleAction action;
    static BattleAttributes attributes;
    static Combatant aya;
    static const u8 weapon_mods[] = {3, 7, 9, 13, 14, 17, 18, 20};
    WeaponListOutput weapon = {0};
    BattleAttributes armor = {0};
    s_Item.kind = 5; s_Item.ammo = 37;
    s_Item.baseStats[0] = 120; s_Item.baseStats[1] = 80; s_Item.baseStats[2] = 6;
    s_Item.tailCount = sizeof(weapon_mods); memcpy(s_Item.tailData, weapon_mods, sizeof(weapon_mods));
    Inv_BuildWeaponList(0, &weapon);
    CHECK(weapon.packed.word, 37 | 6 << 10 | 1 << 20);
    CHECK(weapon.effects.word, 5 | 3 << 4 | 2 << 6 | 0x100 | 0x1000 | 2 << 13 | 0x8000 | 0x20000);

    g_ActiveActor = &aya; aya.action = &action; aya.attributes = &attributes;
    memcpy(&g_BattleMenuActionRecord, &weapon, sizeof(weapon));
    action.attackWord = 0xFFC00000; action.turnWord = 0xFFFC0000; /* bits outside the copy stay */
    Battle_CopyPadStateToRecord();
    CHECK(action.attackWord, 0xFFC00000 | weapon.packed.word);
    CHECK(action.turnWord, 0xFFFC0000 | weapon.effects.word);
    CHECK(action.actionCode.actionId, 5); CHECK(action.actionCode.bytes.actionIdByte, 5);

    static const u8 armor_mods[] = {2, 5, 7, 9, 13, 16};
    s_Item.tailCount = sizeof(armor_mods); memcpy(s_Item.tailData, armor_mods, sizeof(armor_mods));
    s_Item.baseStats[2] = 200; s_Item.bonusStats[2] = 100;
    Inv_BuildArmorList(&armor);
    CHECK(armor.parameterWord.raw, 120 | 80 << 10 | ((300 * 249 / 208 + 402) / 10) << 20);
    CHECK(armor.effectFlags, 0x2 | 0x10 | 0x8000 | 0x40 | 0x10000 | 0x400);
    memcpy(&g_BattleMenuActionRecord, &armor, sizeof(armor));
    attributes.effectFlags = 0xFFFC0000;
    Battle_SyncEnemyAttributes();
    CHECK(attributes.parameterWord.raw, armor.parameterWord.raw);
    CHECK(attributes.effectFlags, 0xFFFC0000 | armor.effectFlags);
}

static void EnemyState(void) {
    /* Scripts write an enemy's rank, kind and ids by byte; battle reads both ways. */
    static FieldActor actor;
    static FieldActorState state;
    EnemyCombatant *enemy = (EnemyCombatant *)&state;
    EntityAnimEventCore *events = (EntityAnimEventCore *)&state;
    actor.state = &state;
    Entity_WriteFieldByCmd(&actor, 0x29, 12); Entity_WriteFieldByCmd(&actor, 0x2A, 3);
    Entity_WriteFieldByCmd(&actor, 0x2F, 6); Entity_WriteFieldByCmd(&actor, 0x2E, 9);
    CHECK(enemy->field04.fieldId04, 3 << 8 | 12); CHECK(enemy->lowAndEntityId.field06, 9 << 8 | 6);
    CHECK(enemy->field04.bytes.rank, 12); CHECK(enemy->field04.bytes.kind, 3);
    CHECK(enemy->lowAndEntityId.bytes.low, 6); CHECK(enemy->lowAndEntityId.bytes.entityId, 9);
    CHECK(events->rank, 12); CHECK(events->kind, 3); CHECK(events->baseMode, 6);
    CHECK(Battle_GetEnemyContextField(&actor, 0x29), 12);
    static const u32 pairs[] = {0x3, 0xC, 0x30, 0xC0, 0x300, 0xC00, 0x3000, 0xC000, 0x30000, 0x40000, 0xF80000};
    for (int i = 0; i < 11; ++i) {
        state.status_flags2.raw = 0;
        Entity_WriteFieldByCmd(&actor, 0x64 + i, -1);
        CHECK(enemy->statusFlags2, pairs[i]);
    }
    state.core_flags = 4 << 21 | 0x2000 | 0x1F; events->records[4].state = 7;
    CHECK(Battle_GetEnemyContextField(&actor, 0x29 + 7), 7);

    /* The level is set as a halfword and compared as the rank byte. */
    static Combatant aya;
    static BattleEntity player;
    player.core = (void *)&aya; g_PlayerEntity = (FieldActor *)&player;
    Battle_SetContextField(1, 15);
    CHECK(aya.field04.bytes.rank, 15); CHECK(aya.field04.bytes.kind, 0);
    CHECK(Battle_GetContextField(1), 15);
}

static void AttackEvent(void) {
    /* Starting attack 2 records its number in the core word. */
    static BattleEntity enemy;
    static EnemyCombatant core;
    EntityAnimEventCore *events = (EntityAnimEventCore *)&core;
    enemy.core = (void *)&core;
    enemy.actionMode = 2; core.coreFlags = 0xC0E02005;
    events->records[2].enterMode = 6; events->records[2].enterStep = 0x8000;
    g_GameStateFlags = 2;
    Entity_TriggerAnimEvent(&enemy, 2);
    CHECK(core.coreFlags, 0x00402005); CHECK(enemy.animStep, 0x8000);
    g_GameStateFlags = 0;
}

static void ScanPanel(void) {
    /* The low byte of the result word counts down between messages. */
    static BattleEntity enemy;
    static EnemyCombatant core;
    enemy.core = (void *)&core; core.hpAlive = 50; core.hpAliveCap = 80;
    g_BattleActiveEntity = &enemy;
    g_BattleResultFlags = 0x5202; /* message phase, two notes left, 2 frames */
    Save_DrawSlotMetadata(); CHECK(g_BattleResultFlags, 0x5201);
    Save_DrawSlotMetadata(); CHECK(g_BattleResultFlags, 0x5200);
    Save_DrawSlotMetadata(); CHECK(g_BattleResultFlags, 0x424A);
    CHECK(g_BattleScanPanel.prompt.timer, 0x4A);
}

/* What the tested code refers to elsewhere in the game. */
SavePromptBlock g_BattleScanPanel;
FieldActor *g_FieldActorListHead;
int g_InvBonusSlotCount, g_SaveMetadataWindowIndex;
unsigned char g_MenuActiveMode;
RoomFloorY g_RoomFloorY[1];
SaveRuntimeState g_SaveRuntimeState;
TextboxEntry g_TextboxEntries[4];
void Aya_StatQueryLevelAndSubLevel(int category, int value, int *level, int *sublevel) {
    (void)category; (void)value;
    if (level) *level = 1;
    if (sublevel) *sublevel = 0;
}
void Draw_ResetTextboxes(void) {}
int Inv_IsActiveListOverrideSelected(void) { return 0; }
void Inv_SelectActiveList(int override) { (void)override; }
void Inv_SetAyaSlotCount(int count) { (void)count; }
void Menu_SetTextCursorRect(int x, int y, int width, int height) {}
void Render_SetupColorTable(int index, int mode, short *colors) {}
int Save_GetMetadataWindowIndex(void) { return 0; }
ItemDataRecord *Inv_LookupActiveListData(int index) { (void)index; return &s_Item; }

void Test_Battle(void) {
    Layouts(); WeaponAndArmor(); EnemyState(); AttackEvent(); ScanPanel();
}
