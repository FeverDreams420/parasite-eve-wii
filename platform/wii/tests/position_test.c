/* Numbers kept as one word with a fraction in the low part: 16.16 positions and
 * animation frames, and the 24.8 frame counter of animated backgrounds. */
#include "common.h"
#include <string.h>
#include "pe1/battle.h"
#include "pe1/field_actor.h"
#include "pe1/field_collision.h"
#include "pe1/fieldfx_calls.h"
#include "pe1/fieldfx_state.h"
#include "pe1/fixed_point.h"
#include "pe1/floor_polygon.h"
#include "pe1/game_state.h"
#include "pe1/geom_state.h"
#include "pe1/player_entity.h"
#include "pe1/room_homing_model.h"
#include "pe1/room_spark.h"
#include "pe1/room_window.h"
#include "pe1/scene_assets.h"
#include "room_lib.h"
#include "room_m273_boss.h"
#include "check.h"

int Akao_LoadVoiceBank(BattleEntity *actor);
void FieldFx_GetActorPosition(char *actor, int kind, s16 *out);
int FieldFx_IsPlayerInTriangleXZ(GteShortVector *triangle);
int Render_StepGroupAnimations(void);
int Render_ResetAllEntries(void);
int Render_SetEntryLimit(int index, int frame);
s16 Render_GetEntryField6(int index);
int Menu_SetSlotEntry(int index, unsigned int limit, unsigned int slot);
int Geo_PointInPoly(int x, int z, const PolygonVertex *vertices, unsigned short count);

FieldActor *g_PlayerEntity;
__typeof__(g_GameStateBlock) g_GameStateBlock;
static int s_Sound[4], s_Sounds;

/* -1234.75 and 56.5 */
enum { NEGATIVE = -1234 * 65536 - 0xC000, POSITIVE = 0x388000 };
#define CHECK_VIEW(type, word, low, high) do {                                   \
        type view = {.word = NEGATIVE};                                          \
        CHECK((u16)view.low, 0x4000); CHECK((s16)view.high, -1235);              \
        view.high = 56; view.low = (s16)0x8000; CHECK(view.word, POSITIVE);      \
    } while (0)

static void Views(void) {
    CHECK_VIEW(Pe1Fixed16_16, fixed, parts.frac, parts.integer);
    CHECK_VIEW(RampEdgeLength, fixed, parts.fraction, parts.integer);
    CHECK_VIEW(RoomHomingModelCoord, word, part.fraction, part.integer);
    CHECK_VIEW(RoomSparkCoord, word, part.fraction, part.integer);
    CHECK_VIEW(RoomWindowFixed, value, part.fraction, part.integer);
    CHECK_VIEW(RoomM273Fixed, value, parts.fraction, parts.integer);
    s32 word = NEGATIVE;
    CHECK(Pe1Fixed_Integer(&word), -1235);
    CHECK(Pe1Fixed_IntegerHalf((Pe1Fixed16_16 *)&word), -1235);

    GeomAnimationPosition position = {.packed = 0xFFFE8007}; /* frame -1.5, group 7 */
    CHECK(position.bits.group, 7); CHECK(position.bits.value, -0x180);
    CHECK(position.parts.frame, -2); CHECK((u8)position.parts.groupFraction, 7);
    GeomPackedFlags flags = {.packed = 0x00000516}; /* 5 frames */
    flags.b.flags |= 1; CHECK(flags.packed, 0x00000517);

    /* One actor through each of the layouts the game reads it with. */
    static FieldActor actor;
    actor.anim.fixed = 0x00128000; actor.anim_prev = 0x00114000;
    actor.pos_x = NEGATIVE; actor.pos_y = POSITIVE; actor.pos_z = 0x00070000;
    BattleEntity *entity = (BattleEntity *)&actor;
    CHECK(actor.anim.parts.integer, 0x12); CHECK(actor.anim.parts.fraction, 0x8000);
    CHECK(entity->animFrame, 0x00128000); CHECK(entity->animPrev.parts.integer, 0x11);
    CHECK(entity->posX.parts.integer, -1235); CHECK(entity->posZ.parts.integer, 7);
    CHECK(((RoomLink *)&actor)->winLo, 0x12); CHECK(((RoomLink *)&actor)->winHi, 0x11);
    CHECK(((RoomWindowAnchor *)&actor)->frame, 0x11);
}

static void Positions(void) {
    static BattleEntity player;
    s16 at[3];
    player.posX.fixed = NEGATIVE; player.posY.fixed = POSITIVE; player.posZ.fixed = 0x0064FFFF;
    FieldFx_GetActorPosition((char *)&player, 1, at);
    CHECK(at[0], -1235); CHECK(at[1], 56); CHECK(at[2], 100);
    g_PlayerEntity = (FieldActor *)&player;
    GteShortVector around[3] = {{-1300, 0, 50, 0}, {-1200, 0, 50, 0}, {-1235, 0, 200, 0}};
    int inside = FieldFx_IsPlayerInTriangleXZ(around);
    for (int i = 0; i < 3; ++i) { GteShortVector v = around[i]; around[i].x = v.z; around[i].z = v.x; }
    CHECK(FieldFx_IsPlayerInTriangleXZ(around) != inside, 1);
    PolygonVertex floor[4] = {{.x = -10, .xFraction = 1, .z = -20}, {.x = 30, .xFraction = 3, .z = -20},
        {.x = 30, .z = 40, .zFraction = 6}, {.x = -10, .z = 40, .zFraction = 8}};
    CHECK(Geo_PointInPoly(20 << 16, 35 << 16, floor, 4) != 0, 1);
    CHECK(Geo_PointInPoly(35 << 16, 20 << 16, floor, 4), 0);
}

static void AnimationFrames(void) {
    /* A sound plays when the frame passes from 0x11 to 0x13, at the actor. */
    static BattleEntity enemy;
    static FieldActor player;
    g_PlayerEntity = &player;
    enemy.actionMode = 5; enemy.modelIndex = 3; enemy.teamId = 2; enemy.animLastFrame = 40;
    enemy.animPrev.fixed = 0x00118000; enemy.animFrame = 0x00138000; enemy.animStep = 0x20000;
    enemy.posX.fixed = NEGATIVE; enemy.posY.fixed = POSITIVE; enemy.posZ.fixed = 0x00070000;
    g_GameState.bank_state_11 = 1; g_GameState.bank_state_12 = 0;
    g_AkaoVoiceBankEntries[4].group = 3; g_AkaoVoiceBankEntries[4].set = 2;
    g_AkaoVoiceBankEntries[4].index = 5; g_AkaoVoiceBankEntries[4].ids[0] = 0x123;
    g_AkaoVoiceBankEntries[4].frame = 0x12;
    s_Sounds = 0; Akao_LoadVoiceBank(&enemy);
    CHECK(s_Sounds, 1); CHECK(s_Sound[0], 0x123);
    CHECK(s_Sound[1], -1235); CHECK(s_Sound[2], 56); CHECK(s_Sound[3], 7);
    enemy.animPrev.fixed = 0x00138000; enemy.animFrame = 0x00158000;
    s_Sounds = 0; Akao_LoadVoiceBank(&enemy); CHECK(s_Sounds, 0);
}

static void AnimatedBackground(void) {
    /* Three frames of two ticks each, in group 7. */
    static struct {
        GeomState state; GeomCtrlEntry control; GeomEntry entries[3]; GeomAnimationSlot slots[4];
    } room;
    g_GeomState = &room.state;
    room.state.entry_count = 1;
    room.state.ctrl_offset = (char *)&room.control - (char *)&room;
    room.state.entry_offset = (char *)room.entries - (char *)&room;
    room.control.slot_offset = (char *)room.slots - (char *)&room.control;
    room.control.head.packed = 3 << 8;
    room.control.position.packed = 0x00020007;
    for (int i = 0; i < 3; ++i) { room.slots[i].entry = i; room.slots[i].duration = 2; }
    g_GeomScroll.state.position.groupSelect = 7;
    g_GameStateFlags = 0; g_GameState.flags = 0;
    Render_ResetAllEntries();
    CHECK(room.control.position.packed, 7); CHECK(room.control.head.packed, 3 << 8 | 1);
    room.control.head.packed |= 2 | 4 | 0x20; /* shown, running, repeats */
    static const u8 frames[7] = {0, 1, 1, 2, 2, 0, 0};
    for (int tick = 0; tick < 5; ++tick) {
        Render_StepGroupAnimations();
        CHECK(Render_GetEntryField6(0), frames[tick]);
    }
    CHECK(room.control.position.packed, 0x00020007); CHECK(room.control.head.packed, 3 << 8 | 0x27);
    CHECK(room.entries[2].head.packed & 2, 2); CHECK(room.entries[0].head.packed & 2, 0);
    Render_StepGroupAnimations(); /* past the last frame: back to the first, stopped */
    CHECK(room.control.position.packed, 7); CHECK(room.control.head.packed, 3 << 8 | 0x23);
    Render_SetEntryLimit(0, 2);
    CHECK(Render_GetEntryField6(0), 2); CHECK(room.control.position.packed, 0x00020007);
    Menu_SetSlotEntry(0, 1, 2);
    CHECK(Render_GetEntryField6(0), 1); CHECK(room.control.position.bits.value, 0x100);
}

static void EffectCountdown(void) {
    /* An effect ends when the low byte of its owner's selected counter is 0. */
    static FieldFxObject effect;
    static FieldActor owner;
    static FieldActorState state;
    static FieldFxHandler none[1];
    effect.prefix.actor = &owner; owner.state = &state;
    state.core_flags = 2; /* counter 0 */
    state.control10.command_value = 1; /* alive */
    state.count_limit = 5; int running = FieldFx_UpdateSlots(&effect, none);
    state.count_limit = 0x500; int ended = FieldFx_UpdateSlots(&effect, none);
    CHECK(running, 0); CHECK(ended, -1);
}

int Asset_Find08w(int id, int kind, s16 x, s16 y, s16 z) {
    (void)kind; ++s_Sounds;
    s_Sound[0] = id; s_Sound[1] = x; s_Sound[2] = y; s_Sound[3] = z;
    return 0;
}

void Test_Positions(void) {
    Views(); Positions(); AnimationFrames(); AnimatedBackground(); EffectCountdown();
}
