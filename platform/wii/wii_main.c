/* Wii entry point. Mounts the disc images from the SD card or USB drive, then runs the same
 * start-up and scene loop as src/main/boot/main.c, without that file's desktop settings. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "pe1/boot.h"
#include "pe1/boot_display.h"
#include "pe1/boot_disc_check.h"
#include "pe1/boot_services.h"
#include "pe1/cdrom.h"
#include "pe1/game_state.h"
#include "pe1/scene_dispatch.h"
#include "pe1/field_bg_load.h"
#include "pe1/game_state_types.h"
#include "pe1/game_timers.h"
#include "pe1/pe_image.h"
#include "pe1/psyq_gpu.h"

int Wii_PlatformInit(void);
void Wii_Halt(void);
int Wii_LoadPadScript(const char *path);
void Settings_Init(const char *folder);
void Wii_LogOpen(const char *folder);
void Wii_LogPlace(unsigned scene);

#define STATE_FLAG_IMAGE_BUSY 0x00100000U
#define STATE_FLAG_READY 0x00000100U

#define PE_WII_ROOT "/apps/parasite-eve"

static PeDisc images[2];
static const char *folder = "sd:" PE_WII_ROOT; /* where the discs are */

/* Mounts what it finds and prints the result, the first check that disc data reads
 * correctly on this CPU. Returns how many discs are usable. */
static int Wii_MountDiscs(void) {
    static const char *const roots[] = {"sd:", "usb:"};
    static const char *const names[2][3] = {{"disc1.cue", "disc1.bin", "disc1.chd"},
                                            {"disc2.cue", "disc2.bin", "disc2.chd"}};
    unsigned region = ~0u;
    int mounted_count = 0;
    for (unsigned slot = 0; slot < 2; ++slot) {
        int open = 0;
        for (unsigned root = 0; root < 2 && !open; ++root) {
            for (unsigned name = 0; name < 3 && !open; ++name) {
                char path[128];
                snprintf(path, sizeof(path), "%s" PE_WII_ROOT "/%s", roots[root], names[slot][name]);
                FILE *probe = fopen(path, "rb");
                if (!probe) continue;
                fclose(probe);
                printf("Opening %s\n", path);
                if (!pe_disc_open(&images[slot], path)) {
                    printf("  %s\n", images[slot].error);
                    continue;
                }
                open = 1;
                if (root) folder = "usb:" PE_WII_ROOT;
            }
        }
        if (!open) continue;
        CdRom_BindImage(&images[slot], NULL);
        int status = Asset_OpenPeImage();
        unsigned identity = g_PeImageMountFlags;
        printf("  PE.IMG status %d, disc %u, region %u\n", status, identity, (unsigned)g_GameRegion);
        if (status || (identity != 1 && identity != 2) || g_CdImageVolumes[identity - 1] ||
            (region != ~0u && region != g_GameRegion)) {
            printf("  Not a usable Parasite Eve disc image\n");
            CdRom_BindImage(NULL, NULL);
            pe_disc_close(&images[slot]);
            continue;
        }
        region = g_GameRegion;
        g_CdImageVolumes[identity - 1] = &images[slot];
        ++mounted_count;
    }
    if (mounted_count) CdRom_BindImage(g_CdImageVolumes[0] ? g_CdImageVolumes[0] : g_CdImageVolumes[1], NULL);
    return mounted_count;
}

static const char *Wii_RunGame(void) {
    int mode = 0;
    for (;;) {
        Boot_SyncShutdown();
        if (Asset_OpenPeImage() != 0) return "Game image mount failed";
        Boot_InitGameState();
        Boot_InitSubsystems();
        int startup = Scene_LoadSceneData();
        printf("Scene_LoadSceneData: %d\n", startup);
        if (startup < 0) return "Scene startup failed";
        g_SceneDispatchToken = 0xA9400048;

        do {
            if (g_GameState.flags & STATE_FLAG_IMAGE_BUSY) {
                if (Render_InitDisplayLists(mode) < 0) {
                    return mode == 2 ? "This part of the game is on disc 2: copy disc2.bin beside disc1.bin"
                                     : "This part of the game is on disc 1: copy disc1.bin beside disc2.bin";
                }
                g_GameState.flags &= ~STATE_FLAG_IMAGE_BUSY;
            }
            Scene_LoadFieldBg();
            u32 token = g_SceneDispatchToken;
            g_SceneDispatchCur = token;
            Wii_LogPlace(token);
            switch (token) {
            case 0xA8000048:
                if (Boot_LoadOverlayTables() < 0) return "Boot assets failed";
                if (FxCommon_RunFrameLoop() < 0) return "Effect scene startup failed";
                g_GameState.flags |= 1;
                break;
            case 0xAA108448:
                if ((g_GameState.display_list_modes & 2) == 0) {
                    mode = 2;
                    g_GameState.flags |= STATE_FLAG_IMAGE_BUSY;
                    break;
                }
                if (CdRom_LoadBootAudio() < 0) return "Boot display assets failed";
                if (BootDisplay_RunDisplay() < 0) return "Boot display failed";
                g_SceneDispatchToken = 0xA80830C8;
                g_GameState.flags |= 1;
                break;
            case 0xA9400048: {
                int title = CdRom_LoadInitialImage();
                printf("CdRom_LoadInitialImage: %d\n", title);
                if (title < 0) return "Title assets failed";
                Draw_InitDisplay(MenuCard_RunListScreen());
                g_GameState.flags |= 3;
                break;
            }
            default:
                if (Boot_RunFrame() < 0) return "Scene frame startup failed";
                break;
            }

            if (g_SceneDispatchToken != 0xA80651C8 && g_SceneDispatchToken != 0xA8065248 &&
                g_SceneDispatchToken != 0xA80652C8 && g_SceneDispatchToken != 0xA80660C8 &&
                g_SceneDispatchToken != 0xA8066148 && g_SceneDispatchToken != 0xA80661C8 &&
                g_SceneDispatchToken != 0xA8066348) {
                if (g_PlayTimeFrameCounter < 600) {
                    if ((g_GameState.display_list_modes & 1) == 0) {
                        mode = 1;
                        g_GameState.flags |= STATE_FLAG_IMAGE_BUSY;
                    }
                } else if ((g_GameState.display_list_modes & 2) == 0) {
                    mode = 2;
                    g_GameState.flags |= STATE_FLAG_IMAGE_BUSY;
                }
            }
        } while ((g_GameState.flags & STATE_FLAG_READY) == 0);

        VSync(0);
        SetDispMask(0);
        g_GameState.flags &= ~STATE_FLAG_READY;
    }
}

int main(void) {
    int storage = Wii_PlatformInit();
    printf("Parasite Eve, Wii build %s\n\n", PE_BUILD_ID);
    if (!storage) {
        printf("No FAT-formatted SD card or USB drive found\n");
    } else if (!Wii_MountDiscs()) {
        printf("No disc image mounted. Put disc1.bin/.cue (and disc2) in " PE_WII_ROOT "\n");
    } else {
        g_BootHostActive = 1;
        int script = Wii_LoadPadScript("sd:" PE_WII_ROOT "/pad.txt");
        if (script) printf("Playing %d lines of pad.txt\n", script);
        Wii_LogOpen(folder);
        printf("Parasite Eve, Wii build %s\n", PE_BUILD_ID);
        chdir(folder); /* the memory cards are folders in the current one */
        Settings_Init(folder);
        Boot_InitSystem();
        printf("%s\n", Wii_RunGame());
    }
    Wii_Halt();
    return 0;
}
