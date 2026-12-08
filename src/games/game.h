#ifndef PS2L_GAME_H
#define PS2L_GAME_H

#include <tamtypes.h>

#define MAX_GAMES 256
#define GAME_TITLE_LEN 160
#define GAME_ID_LEN 32
#define GAME_PATH_LEN 512

typedef enum {
    PLATFORM_ALL = 0,
    PLATFORM_PS2 = 1,
    PLATFORM_PS1 = 2,
    PLATFORM_APPS = 3
} GamePlatform;

typedef enum {
    FORMAT_ISO = 0,
    FORMAT_VCD = 1,
    FORMAT_ELF = 2
} GameFormat;

typedef enum {
    RUNNER_NEUTRINO = 0,
    RUNNER_POPSTARTER = 1,
    RUNNER_ELF = 2,
    RUNNER_EMBER = 3
} GameRunner;

typedef enum {
    DEV_USB = 0,
    DEV_HDD = 1,
    DEV_HOST = 2,
    DEV_MX4SIO = 3,
    DEV_OTHER = 4,
    DEV_SMB = 5,
    DEV_MMCE = 6 /* SD2PSX / MemCard PRO 2 (mmce0:/mmce1:), sistema de arquivos no proprio cartao */
} GameDevice;

typedef struct {
    char title[GAME_TITLE_LEN];
    char game_id[GAME_ID_LEN];       /* Ex: SLUS_200.62 */
    char path[GAME_PATH_LEN];         /* Ex: mass:/DVD/Game.iso */
    char filename[GAME_TITLE_LEN];    /* Ex: Game.iso */
    GamePlatform platform;
    GameFormat format;
    GameRunner runner;
    GameDevice device;
    u32 size_mb;
} GameItem;

#endif
