// Shared by the libogc side (wii_os.c) and the PsyZ side of the Wii backend.
// Plain C types only: the two sides define u32/s32 differently.
#ifndef PSYZ_WII_H
#define PSYZ_WII_H

// libogc PAD_BUTTON_* bits
enum {
    WII_PAD_LEFT = 0x0001,
    WII_PAD_RIGHT = 0x0002,
    WII_PAD_DOWN = 0x0004,
    WII_PAD_UP = 0x0008,
    WII_PAD_Z = 0x0010,
    WII_PAD_R = 0x0020,
    WII_PAD_L = 0x0040,
    WII_PAD_A = 0x0100,
    WII_PAD_B = 0x0200,
    WII_PAD_X = 0x0400,
    WII_PAD_Y = 0x0800,
    WII_PAD_START = 0x1000,
    WII_PAD_HOME = 0x2000, // not a PAD_BUTTON_*; Z and START on a GameCube pad
};

typedef struct {
    unsigned buttons;
    int stick_x, stick_y, c_x, c_y; // about -127..127, up and right positive
    int pointing;         // a Wii Remote points at the screen, at
    float point_x, point_y; // 0..1 from the left and top
} WiiPad;

// Video, pads, console and storage. Nonzero when an SD card or USB drive mounted.
int Wii_PlatformInit(void);
void Wii_Halt(void);
unsigned Wii_VBlankCount(void);
void Wii_WaitVBlank(void);
// Puts part of PS1 video memory on the screen at the next retrace, 4:3. A NULL
// picture is black. The text console stays hidden from then on.
void Wii_ShowPicture(const unsigned char* vram, int x, int y, int w, int h, int rgb24);
void Wii_ShowConsole(void);
void Wii_VideoInit(void* video_mode, void* console); // from Wii_PlatformInit
void Wii_ReadPad(WiiPad* out);
void Wii_ReadInput(WiiPad* out); // Wii_ReadPad, or the pad script when there is one
// Pointer. The game asks for it on every frame of a screen that can use it; it goes
// away by itself soon after the last call. While it is shown, A is a click there
// instead of a button.
void Wii_SetPointer(int enabled); // the setting
void Wii_WantPointer(int wanted);
int Wii_PointerWanted(void);
int Wii_PointerShown(float* x, float* y); // 0..1 on the screen
// The point in pixels of the picture shown last. Returns 0 when there is no pointer.
int Wii_ReadPointer(int* x, int* y, int* clicked);
int Wii_ScreenToPicture(float sx, float sy, int* x, int* y);
// HOME runs this between two frames, with sound and the PS1 clock stopped.
void Wii_SetMenu(void (*menu)(void));
int Wii_RunMenu(void); // if HOME was pressed; returns the retraces it lasted
void Wii_SetPicture(int smooth, int narrow); // narrow: 4:3 on a 16:9 screen
int Wii_LoadPadScript(const char* path); // lines read; see wii_input.c

// log.txt, see wii_play_log.c
void Wii_LogOpen(const char* folder);
void Wii_LogText(const char* text, int size);
void Wii_LogPlace(unsigned scene);
void Wii_LogFrame(unsigned work_us); // once per wait for the retrace
void Wii_LogClose(void);

// Sound output. fill makes interleaved stereo at 48 kHz, on its own thread.
int Wii_AudioStart(void (*fill)(short* out, int frames));
void Wii_AudioStop(void);
void Wii_AudioLock(void);
void Wii_AudioUnlock(void);

typedef struct {
    unsigned blocks;      // of 256 frames
    unsigned late_blocks; // played as silence, as none was ready
    unsigned busy_us, longest_us; // time to make them
} WiiAudioStats;
void Wii_AudioStats(WiiAudioStats* out);

#endif
