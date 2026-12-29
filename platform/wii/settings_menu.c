/* Settings menu, opened with HOME (GameCube: Z and START) while the game is paused.
 * Text on the console screen. Saved beside the disc image. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pe1/boot.h"
#include "../../third_party/psyz/psyz/src/wii/wii.h"

int Psyz_AudioSetOutputVolume(unsigned percent);

static const char *const pictures[] = {"Sharp", "Smooth"};
static const char *const shapes[] = {"Fill the screen", "4:3 on a widescreen TV"};
static const char *const switches[] = {"Off", "On"};
static struct {
    const char *key, *title;
    int value, low, high, step;
    const char *const *names; /* of the values, NULL for a percentage */
} settings[] = {
    {"volume", "Volume", 100, 0, 100, 10, NULL},
    {"picture", "Picture", 0, 0, 1, 1, pictures},
    {"shape", "Picture shape", 0, 0, 1, 1, shapes},
    {"run", "Stick push needed to run", 85, 50, 100, 5, NULL},
    {"pointer", "Wii Remote pointer", 1, 0, 1, 1, switches},
};
enum { VOLUME, PICTURE, SHAPE, RUN, POINTER, SETTINGS, RESUME = SETTINGS, QUIT, ROWS };

static char settings_path[128];

static void Apply(void) {
    Psyz_AudioSetOutputVolume((unsigned)settings[VOLUME].value);
    Wii_SetPicture(settings[PICTURE].value, settings[SHAPE].value);
    g_FieldAnalogRunThreshold = (unsigned)settings[RUN].value;
    Wii_SetPointer(settings[POINTER].value);
}

static void Save(void) {
    FILE *file = fopen(settings_path, "w");
    if (!file) return;
    for (int i = 0; i < SETTINGS; ++i) fprintf(file, "%s %d\n", settings[i].key, settings[i].value);
    fclose(file);
}

static int Line(int row) { return 6 + row * 2 + (row >= SETTINGS); }

static void Draw(int row, int quitting) {
    printf("\x1b[2J\x1b[3;4HPARASITE EVE - SETTINGS");
    for (int i = 0; i < ROWS; ++i) {
        printf("\x1b[%d;4H%c ", Line(i), i == row ? '>' : ' ');
        if (i == RESUME) printf("Back to the game");
        else if (i == QUIT) printf(quitting ? "Quit: press again. Unsaved progress is lost!" : "Quit");
        else if (settings[i].names) printf("%-26s< %s >", settings[i].title, settings[i].names[settings[i].value]);
        else printf("%-26s< %d%% >", settings[i].title, settings[i].value);
    }
    printf("\x1b[21;4HUp/Down: choose    Left/Right: change    HOME: back to the game");
}

/* The row pointed at, or -1. The console's text starts at line 20 of 480, 16 to a row. */
static int PointedRow(const WiiPad *pad) {
    int y = (int)(pad->point_y * 480) - 20;
    for (int i = 0; pad->pointing && i < ROWS; ++i) {
        if (abs(y - Line(i) * 16) < 16) return i;
    }
    return -1;
}

static void Run(void) {
    WiiPad pad;
    int row = 0, quitting = 0, changed = 0, open = 1;
    unsigned held = ~0u; /* what opened the menu does nothing until released */
    Draw(row, quitting);
    Wii_ShowConsole();
    while (open) {
        Wii_WaitVBlank();
        Wii_WantPointer(1);
        Wii_ReadInput(&pad);
        int pointed = PointedRow(&pad);
        if (pointed >= 0 && pointed != row) {
            row = pointed;
            quitting = 0;
            Draw(row, quitting);
        }
        if (pad.stick_y > 60) pad.buttons |= WII_PAD_UP;
        if (pad.stick_y < -60) pad.buttons |= WII_PAD_DOWN;
        if (pad.stick_x > 60) pad.buttons |= WII_PAD_RIGHT;
        if (pad.stick_x < -60) pad.buttons |= WII_PAD_LEFT;
        unsigned pressed = pad.buttons & ~held;
        held = pad.buttons;
        if (!pressed) continue;
        int confirm = (pressed & WII_PAD_A) != 0, change = 0;
        if (pressed & (WII_PAD_HOME | WII_PAD_B)) open = 0;
        if (pressed & WII_PAD_UP) row = (row + ROWS - 1) % ROWS;
        if (pressed & WII_PAD_DOWN) row = (row + 1) % ROWS;
        if (pressed & WII_PAD_LEFT) change = -1;
        if (pressed & WII_PAD_RIGHT) change = 1;
        if (row < SETTINGS && (change || confirm)) {
            int value = settings[row].value + (change ? change : 1) * settings[row].step;
            if (settings[row].names || !change) { /* round again */
                if (value > settings[row].high) value = settings[row].low;
                if (value < settings[row].low) value = settings[row].high;
            }
            if (value >= settings[row].low && value <= settings[row].high) {
                changed |= value != settings[row].value;
                settings[row].value = value;
            }
        }
        if (row == RESUME && confirm) open = 0;
        if (row == QUIT && confirm && quitting) {
            if (changed) Save();
            Wii_LogClose();
            exit(0);
        }
        quitting = row == QUIT && confirm;
        Draw(row, quitting);
    }
    Apply();
    if (changed) Save();
    do { /* so that the game does not see the button that closed the menu */
        Wii_WaitVBlank();
        Wii_ReadInput(&pad);
    } while (pad.buttons);
}

void Settings_Init(const char *folder) {
    char key[16];
    int value;
    snprintf(settings_path, sizeof(settings_path), "%s/settings.txt", folder);
    FILE *file = fopen(settings_path, "r");
    if (file) {
        while (fscanf(file, "%15s %d", key, &value) == 2) {
            for (int i = 0; i < SETTINGS; ++i) {
                if (!strcmp(key, settings[i].key) && value >= settings[i].low && value <= settings[i].high)
                    settings[i].value = value;
            }
        }
        fclose(file);
    }
    Apply();
    Wii_SetMenu(Run);
}
