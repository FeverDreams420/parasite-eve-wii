// GameCube controller in port 1 or first Wii Remote (see wii_os.c) as a PS1
// pad on port 0.
#include <stdio.h>
#include <stdbool.h>
#include <psyz.h>
#include <libetc.h>
#include <string.h>
#include <psyz/audio.h>
#include "wii.h"

void Psyz_KernelPauseHostClock(int paused); // kernel.c

void MyPadInit(int mode) { (void)mode; }

static u_long ReadButtons(unsigned keys) {
    static const struct {
        unsigned wii, psx;
    } map[] = {
        {WII_PAD_A, PADRdown},   {WII_PAD_B, PADRright}, {WII_PAD_X, PADRleft},
        {WII_PAD_Y, PADRup},     {WII_PAD_L, PADL1},     {WII_PAD_R, PADR1},
        {WII_PAD_Z, PADselect},  {WII_PAD_START, PADstart},
        {WII_PAD_UP, PADLup},    {WII_PAD_DOWN, PADLdown},
        {WII_PAD_LEFT, PADLleft}, {WII_PAD_RIGHT, PADLright},
    };
    u_long pressed = 0;
    for (unsigned i = 0; i < sizeof(map) / sizeof(map[0]); i++) {
        if (keys & map[i].wii) {
            pressed |= map[i].psx;
        }
    }
    return pressed;
}

static char Axis(int value) {
    value += 0x80;
    return (char)(value < 0 ? 0 : value > 0xFF ? 0xFF : value);
}

// Test aid: buttons held at given times instead of the controller's. Each line has
// a frame number and WII_PAD_* bits in hex, held until the next line's frame.
static struct {
    unsigned frame, buttons;
} script[64];
static int script_lines;

int Wii_LoadPadScript(const char* path) {
    FILE* file = fopen(path, "r");
    if (!file) {
        return 0;
    }
    while (script_lines < 64 && fscanf(file, "%u %x", &script[script_lines].frame,
                                       &script[script_lines].buttons) == 2) {
        script_lines++;
    }
    fclose(file);
    return script_lines;
}

static unsigned ScriptButtons(void) {
    unsigned buttons = 0;
    for (int i = 0; i < script_lines && script[i].frame <= Wii_VBlankCount(); i++) {
        buttons = script[i].buttons;
    }
    return buttons;
}

void Wii_ReadInput(WiiPad* out) {
    Wii_ReadPad(out);
    if (script_lines) {
        memset(out, 0, sizeof(*out));
        out->buttons = ScriptButtons();
    }
}

static void (*run_menu)(void);
static bool menu_requested;

void Wii_SetMenu(void (*menu)(void)) { run_menu = menu; }

int Wii_RunMenu(void) {
    if (!menu_requested || !run_menu) {
        return 0;
    }
    unsigned start = Wii_VBlankCount();
    Psyz_KernelPauseHostClock(1);
    Psyz_AudioPause();
    run_menu();
    menu_requested = false;
    Psyz_AudioUnpause();
    Psyz_KernelPauseHostClock(0);
    return (int)(Wii_VBlankCount() - start);
}

void Psyz_PadsPoll(void) {
    char frame[PSYZ_PAD_BUF_LEN];
    WiiPad pad;
    Wii_ReadInput(&pad);
    if (pad.buttons & WII_PAD_HOME) {
        menu_requested = true;
        pad.buttons = 0;
    }

    u_long pressed = ReadButtons(pad.buttons);
    PsyzControllerKind kind = Psyz_PadsSetKind(0, 0, PSYZ_CTRL_QUERY_KIND);
    memset(frame, 0, sizeof(frame));
    if (kind == PSYZ_CTRL_DISCONNECTED) {
        memset(frame, 0xFF, sizeof(frame));
    } else {
        // The game ignores the D-pad of an analog pad, so it is one only while
        // the stick is moved.
        bool analog =
            pad.stick_x * pad.stick_x + pad.stick_y * pad.stick_y > 30 * 30;
        frame[1] = (char)(analog ? PSYZ_CTRL_ANALOG_PAD : PSYZ_CTRL_DIGITAL_PAD);
        frame[2] = (char)(~(pressed >> 8) & 0xFF);
        frame[3] = (char)(~pressed & 0xFF);
        if (analog) {
            frame[4] = Axis(pad.c_x);
            frame[5] = Axis(-pad.c_y);
            frame[6] = Axis(pad.stick_x);
            frame[7] = Axis(-pad.stick_y);
        }
    }
    Psyz_PadsSet(0, frame, sizeof(frame));

    memset(frame, 0xFF, sizeof(frame));
    Psyz_PadsSet(1, frame, sizeof(frame));
}
