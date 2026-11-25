#include "sound/sound.h"
#include "util/log.h"

#include <audsrv.h>
#include <kernel.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <malloc.h>
#include <string.h>

#define SND(n) extern unsigned char sfx_##n[]; extern unsigned int size_sfx_##n
SND(splash);
SND(move);
SND(edge);
SND(confirm);
SND(panel);

extern unsigned char libsd_irx[];
extern unsigned int size_libsd_irx;
extern unsigned char audsrv_irx[];
extern unsigned int size_audsrv_irx;

static audsrv_adpcm_t s_snd[SFX_COUNT];
static volatile int s_sound_ready = 0;

int sound_init(void)
{
    if (s_sound_ready == 1)
        return 0;

    int ret = 0;
    /* 1. Carrega libsd.irx e audsrv.irx no IOP */
    int id1 = SifExecModuleBuffer(libsd_irx, size_libsd_irx, 0, NULL, &ret);
    log_info("Sound: libsd_irx carregado id=%d ret=%d", id1, ret);

    int id2 = SifExecModuleBuffer(audsrv_irx, size_audsrv_irx, 0, NULL, &ret);
    log_info("Sound: audsrv_irx carregado id=%d ret=%d", id2, ret);

    /* 2. Inicializa o cliente RPC do audsrv no EE */
    if (audsrv_init() != 0) {
        log_warn("Sound: audsrv_init falhou: %s", audsrv_get_error_string());
        s_sound_ready = -1;
        return -1;
    }

    audsrv_adpcm_init();
    audsrv_set_volume(MAX_VOLUME);

    struct {
        unsigned char *d;
        unsigned int  *n;
    } samples[SFX_COUNT] = {
        { sfx_splash,  &size_sfx_splash },
        { sfx_move,    &size_sfx_move },
        { sfx_edge,    &size_sfx_edge },
        { sfx_confirm, &size_sfx_confirm },
        { sfx_panel,   &size_sfx_panel }
    };

    /* 3. Faz upload dos samples ADPCM para a memória RAM da SPU2 via DMA */
    for (int i = 0; i < SFX_COUNT; i++) {
        void *b = memalign(64, *samples[i].n);
        if (!b) {
            log_error("Sound: sem memoria para transferir sample %d", i);
            s_sound_ready = -1;
            return -1;
        }
        memcpy(b, samples[i].d, *samples[i].n);
        SyncDCache(b, (u8 *)b + *samples[i].n);

        int r = audsrv_load_adpcm(&s_snd[i], b, *samples[i].n);
        free(b);

        if (r < 0) {
            log_error("Sound: audsrv_load_adpcm falhou para sample %d: %s", i, audsrv_get_error_string());
            s_sound_ready = -1;
            return -1;
        }
    }

    s_sound_ready = 1;
    log_info("Sound: subsistema SPU2 e 5 efeitos sonoros carregados com sucesso!");
    return 0;
}

void sound_play(SoundEffect id, int vol)
{
    if (s_sound_ready != 1 || id < 0 || id >= SFX_COUNT)
        return;

    int ch = audsrv_ch_play_adpcm(-1, &s_snd[id]);
    if (ch >= 0) {
        audsrv_adpcm_set_volume_and_pan(ch, vol, 0);
    }
}

void sound_shutdown(void)
{
    if (s_sound_ready == 1) {
        audsrv_stop_audio();
        audsrv_quit();
        s_sound_ready = 0;
        log_info("Sound: audsrv finalizado para liberacao da SPU2");
    }
}

