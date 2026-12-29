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
// a frame number and WII_PAD_* bits in hex, held until the next line's frame. Two more
// numbers point at the screen, in thousandths from its left and top.
static struct {
    unsigned frame, buttons;
    int x, y; // negative: not pointing
} script[64];
static int script_lines;

int Wii_LoadPadScript(const char* path) {
    FILE* file = fopen(path, "r");
    if (!file) {
        return 0;
    }
    char line[80];
    while (script_lines < 64 && fgets(line, sizeof(line), file)) {
        int x, y;
        int count = sscanf(line, "%u %x %d %d", &script[script_lines].frame,
                           &script[script_lines].buttons, &x, &y);
        if (count < 2) {
            break;
        }
        script[script_lines].x = count == 4 ? x : -1;
        script[script_lines].y = count == 4 ? y : -1;
        script_lines++;
    }
    fclose(file);
    return script_lines;
}

static void ReadScript(WiiPad* out) {
    for (int i = 0; i < script_lines && script[i].frame <= Wii_VBlankCount(); i++) {
        out->buttons = script[i].buttons;
        out->pointing = script[i].x >= 0 && script[i].y >= 0;
        out->point_x = script[i].x / 1000.0f;
        out->point_y = script[i].y / 1000.0f;
    }
}

#define POINTER_KEEP 15      // retraces the pointer outlives the last request
#define POINTER_WAKE 0.04f   // how far it moves to come back after the D-pad or stick
static bool pointer_off, pointer_wanted, pointer_parked;
static unsigned pointer_wanted_at;
static float parked_x, parked_y;
static volatile bool pointing;
static volatile float point_x, point_y;
static volatile unsigned clicks;

void Wii_SetPointer(int enabled) { pointer_off = !enabled; }

void Wii_WantPointer(int wanted) {
    pointer_wanted = wanted != 0;
    pointer_wanted_at = Wii_VBlankCount();
}

int Wii_PointerWanted(void) {
    return !pointer_off && pointer_wanted &&
           Wii_VBlankCount() - pointer_wanted_at <= POINTER_KEEP;
}

int Wii_PointerShown(float* x, float* y) {
    *x = point_x;
    *y = point_y;
    return pointing && Wii_PointerWanted();
}

int Wii_ReadPointer(int* x, int* y, int* clicked) {
    static unsigned seen;
    float sx, sy;
    unsigned now = clicks;
    *clicked = now != seen;
    seen = now;
    return Wii_PointerShown(&sx, &sy) && Wii_ScreenToPicture(sx, sy, x, y);
}

// The D-pad and stick put the pointer away until it is moved on purpose, so that a
// shaking hand does not take the menu's cursor back.
static void UpdatePointer(WiiPad* pad) {
    bool steered = pad->buttons & (WII_PAD_UP | WII_PAD_DOWN | WII_PAD_LEFT | WII_PAD_RIGHT) ||
                   pad->stick_x * pad->stick_x + pad->stick_y * pad->stick_y > 60 * 60;
    if (pointer_off) {
        pad->pointing = 0;
    }
    if (pad->pointing) {
        float dx = pad->point_x - parked_x, dy = pad->point_y - parked_y;
        if (steered) {
            pointer_parked = true;
            parked_x = pad->point_x;
            parked_y = pad->point_y;
        } else if (dx * dx + dy * dy > POINTER_WAKE * POINTER_WAKE) {
            pointer_parked = false;
        }
        if (pointer_parked) {
            pad->pointing = 0;
        }
    }
    if (pad->pointing) {
        point_x = pad->point_x;
        point_y = pad->point_y;
    }
    pointing = pad->pointing != 0;
}

void Wii_ReadInput(WiiPad* out) {
    Wii_ReadPad(out);
    if (script_lines) {
        memset(out, 0, sizeof(*out));
        ReadScript(out);
    }
    UpdatePointer(out);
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

    // A press that began as a click stays one until it is released.
    static bool a_held, a_clicked;
    bool a = pad.buttons & WII_PAD_A;
    if (a && !a_held) {
        a_clicked = pad.pointing && Wii_PointerWanted();
        clicks += a_clicked;
    }
    a_held = a;
    if (a && a_clicked) {
        pad.buttons &= ~WII_PAD_A;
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
