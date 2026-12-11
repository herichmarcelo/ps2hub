#define NEWLIB_PORT_AWARE
#include "irx/irx_modules.h"
#include "util/log.h"
#include "util/watchdog.h"

#include <tamtypes.h>
#include <kernel.h>
#include <sifrpc.h>
#include <iopcontrol.h>
#include <iopheap.h>
#include <loadfile.h>
#include <sbv_patches.h>
#include <ps2_fileXio_driver.h>
#include <ps2_dev9_driver.h>
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <fileXio_rpc.h>
#include <usbhdfsd-common.h>

extern char g_boot_path[256];

static int is_running_on_pcsx2(void)
{
    if (strncmp(g_boot_path, "host:", 5) == 0 || strncmp(g_boot_path, "host0:", 6) == 0)
        return 1;

    DIR *d = opendir("host:/");
    if (!d) d = opendir("host:");
    if (d) {
        closedir(d);
        return 1;
    }
    int fd = open("host:launcher.elf", O_RDONLY);
    if (fd >= 0) {
        close(fd);
        return 1;
    }
    return 0;
}

/* Semáforo global único para sincronização de cargas de IRX no IOP */
static int s_iop_mod_sema = -1;
static int s_dev9_loaded = 0;
static int s_mx4sio_loaded = 0;
static int s_mmce_loaded = 0;
static int s_mx4sio_tried = 0; /* driver recusou ficar residente: nao tenta de novo */
static int s_slot2_mc = 0;     /* a ultima conferencia achou um Memory Card de verdade no slot 2 */
static clock_t s_mx4sio_t0;    /* hora em que o driver entrou */
static unsigned int s_mx4sio_mask = 0;
static unsigned int s_mass_before = 0; /* unidades massN: que ja existiam antes do driver do MX4SIO */
static int s_noname[4];                /* quantas vezes a unidade abriu sem informar o nome do driver */

/* ─── Trava de acesso ao barramento SIO2 (MMCE, MX4SIO, Memory Card) ────────
 * Varredura de jogos (thread principal) e as threads de icones/capas acessavam o
 * MMCE e o Memory Card ao mesmo tempo; no console real isso trava o SIO2.
 * NAO e reentrante: use so em funcoes folha (opendir/readdir/closedir, open/read/close). */
static int s_sio2_sema = -1;

void sio2_lock(void)
{
    if (s_sio2_sema < 0) {
        ee_sema_t sema;
        memset(&sema, 0, sizeof(sema));
        sema.init_count = 1;
        sema.max_count = 1;
        s_sio2_sema = CreateSema(&sema);
    }
    if (s_sio2_sema >= 0)
        WaitSema(s_sio2_sema);
    watchdog_sio2_taken();
}

/* Igual a sio2_lock, mas sem esperar: 0 se outra tarefa esta usando o barramento */
static int sio2_trylock(void)
{
    if (s_sio2_sema < 0 || PollSema(s_sio2_sema) != s_sio2_sema)
        return 0;
    watchdog_sio2_taken();
    return 1;
}

int sio2_sema_id(void) { return s_sio2_sema; }

void sio2_unlock(void)
{
    watchdog_sio2_released();
    if (s_sio2_sema >= 0)
        SignalSema(s_sio2_sema);
}

/* 1 se o caminho fica num dispositivo do SIO2: mmceN:, mcN: ou unidade BDM do MX4SIO. */
int sio2_path_uses_bus(const char *path)
{
    if (!path)
        return 0;
    if (strncmp(path, "mmce", 4) == 0)
        return 1;
    if ((strncmp(path, "mc0:", 4) == 0) || (strncmp(path, "mc1:", 4) == 0))
        return 1;
    if (strncmp(path, "mass", 4) == 0) {
        if (path[4] == ':')
            return mx4sio_is_mass_unit(0);
        if (path[4] >= '0' && path[4] <= '3' && path[5] == ':')
            return mx4sio_is_mass_unit(path[4] - '0');
    }
    return 0;
}

void iop_mod_lock(void)
{
    if (s_iop_mod_sema >= 0) {
        WaitSema(s_iop_mod_sema);
    }
}

void iop_mod_unlock(void)
{
    if (s_iop_mod_sema >= 0) {
        SignalSema(s_iop_mod_sema);
    }
}

/* 1 se nenhuma tarefa esta carregando drivers agora. A rede segura a trava por mais de 1 s no console
 * (DEV9: 1128 ms no launcher.log da 1.0.86): a tela pergunta antes, para nao parar esperando. */
int iop_mod_is_free(void)
{
    if (s_iop_mod_sema < 0)
        return 1;
    if (PollSema(s_iop_mod_sema) != s_iop_mod_sema)
        return 0;
    SignalSema(s_iop_mod_sema);
    return 1;
}

int dev9_ensure_loaded(void)
{
    if (s_dev9_loaded)
        return 0;

    iop_mod_lock();
    if (!s_dev9_loaded) {
        clock_t t0 = clock();
        log_info("DEV9: Carregando driver via init_dev9_driver()...");
        enum DEV9_INIT_STATUS st = init_dev9_driver();
        clock_t t1 = clock();
        unsigned elapsed_ms = (unsigned)((t1 - t0) * 1000 / CLOCKS_PER_SEC);

        if (st == DEV9_INIT_STATUS_OK) {
            s_dev9_loaded = 1;
            log_info("DEV9: Inicializado com sucesso em %u ms (status=%d)", elapsed_ms, (int)st);
        } else {
            log_warn("DEV9: Falha ao carregar em %u ms (status=%d)", elapsed_ms, (int)st);
        }
    }
    iop_mod_unlock();

    return s_dev9_loaded ? 0 : -1;
}

/* Le o nome do driver BDM de uma unidade massN: ja montada ("usb", "sdc" = MX4SIO, "ata"...).
 * So e chamado depois de opendir ter funcionado: com o volume montado, o ioctl2 e seguro (OPL). */
static int mass_unit_driver(int unit, char *name, int len)
{
    char path[16];
    name[0] = 0;
    snprintf(path, sizeof(path), "mass%d:/", unit);
    int fd = fileXioDopen(path);
    if (fd < 0)
        return -1;
    int r = fileXioIoctl2(fd, USBMASS_IOCTL_GET_DRIVERNAME, NULL, 0, name, len - 1);
    fileXioDclose(fd);
    name[len - 1] = 0;
    return (r >= 0 && name[0]) ? 0 : -1;
}

static int mass_unit_mounted(int unit)
{
    char path[16];
    snprintf(path, sizeof(path), "mass%d:/", unit);
    DIR *d = opendir(path);
    if (d)
        closedir(d);
    return d != NULL;
}

int mx4sio_is_mass_unit(int unit)
{
    if (unit < 0 || unit > 3)
        return 0;
    return (s_mx4sio_mask & (1u << unit)) ? 1 : 0;
}

int mx4sio_get_unit(void)
{
    for (int i = 0; i < 4; i++) {
        if (s_mx4sio_mask & (1u << i))
            return i;
    }
    return -1;
}

int mx4sio_is_loaded(void)
{
    return s_mx4sio_loaded;
}

int mmce_is_loaded(void)
{
    return s_mmce_loaded;
}

/* 1 se o slot 2 pode ser lido como MMCE (mmce1:). Com o driver do MX4SIO carregado a porta do slot 2 e
 * do cartao SD, e o mmceman falaria com ele direto (modules/mx4sio_bd/src/sio2man_hook.c so bloqueia a
 * funcao de transferencia do sio2man, que o mmceman nao usa). */
int mmce1_allowed(void)
{
    return !s_mx4sio_loaded;
}

int mmce_ensure_loaded(void)
{
    if (s_mmce_loaded)
        return 0;

    if (is_running_on_pcsx2()) {
        log_info("MMCE: PCSX2 detectado - ignorando carga de mmceman");
        return -1;
    }

    /* Convive com o MX4SIO so se entrar primeiro: o mmceman poe as funcoes de trava dele no sio2man, e o driver do
     * MX4SIO guarda as que encontra ao entrar (modules/mx4sio_bd/src/sio2man_hook.c). Na ordem contraria cada um
     * teria a sua trava e os dois usariam o barramento ao mesmo tempo (docs/sources.md, "MX4SIO e MMCE"). A conta e
     * feita com a trava de carga na mao: o MX4SIO pode estar entrando agora, na tarefa de fundo. */
    int loaded_now = 0;
    iop_mod_lock();
    if (s_mx4sio_loaded) {
        log_warn("MMCE: o MX4SIO entrou primeiro nesta sessao; para usar os dois, abra o HUB pelo MMCE");
    } else if (!s_mmce_loaded) {
        clock_t t0 = clock();
        int ret = 0;
        int id = SifExecModuleBuffer(mmceman_irx, size_mmceman_irx, 0, NULL, &ret);
        clock_t t1 = clock();
        unsigned elapsed_ms = (unsigned)((t1 - t0) * 1000 / CLOCKS_PER_SEC);
        log_info("MMCEMAN carregado: id=%d ret=%d (%u ms)", id, ret, elapsed_ms);
        if (id >= 0 && ret != 1) {
            s_mmce_loaded = 1;
            loaded_now = 1;
        }
    }
    iop_mod_unlock();

    if (loaded_now) {
        for (int retry = 0; retry < 6; retry++) {
            DIR *d = opendir("mmce0:/");
            if (!d && mmce1_allowed()) d = opendir("mmce1:/");
            if (d) {
                closedir(d);
                log_info("MMCE: Montado na tentativa %d (%d ms)", retry + 1, (retry + 1) * 100);
                break;
            }
            usleep(100000);
        }
    }

    return s_mmce_loaded ? 0 : -1;
}

/* Slot 2 ocupado por um Memory Card de verdade (um MMCE tambem se apresenta como Memory Card)? Depois que o
 * driver do MX4SIO entra, toda transferencia da porta do slot 2 vira "nada" e mc1: so volta ao reiniciar. */
static int slot2_has_memory_card(void)
{
    if (strncmp(g_boot_path, "mc1", 3) == 0 || strncmp(g_boot_path, "mmce1", 5) == 0)
        return 1;
    sio2_lock();
    DIR *d = opendir("mc1:/");
    if (d)
        closedir(d);
    sio2_unlock();
    return d != NULL;
}

/* Vale a pena tentar? Nao toca no slot 2: quem chama grava antes a marca de tentativa (mx4sio_auto.c) */
int mx4sio_can_load(void)
{
    if (s_mx4sio_loaded)
        return 1;
    if (s_mx4sio_tried)
        return 0;
    if (is_running_on_pcsx2()) {
        log_info("MX4SIO: PCSX2 detectado - ignorando carga para evitar deadlock de SIO2 SPI");
        return 0;
    }
    return 1;
}

/* So carrega o driver; nao espera o cartao. Ele olha o cartao pela primeira vez 1 s depois de carregado
 * (modules/mx4sio_bd/src/mx4sio.c, sd_detect_thread): quem precisa do cartao usa mx4sio_poll ou
 * mx4sio_wait_card. Ate a 1.0.86 a espera aqui era de 0,8 s e nunca chegava a ver o cartao. */
int mx4sio_load(void)
{
    if (s_mx4sio_loaded)
        return 0;
    if (s_mx4sio_tried)
        return -1;

    log_info("MX4SIO: conferindo se o slot 2 tem Memory Card...");
    s_slot2_mc = slot2_has_memory_card();
    if (s_slot2_mc) {
        log_warn("MX4SIO: slot 2 tem um Memory Card (mc1:) - driver nao carregado");
        return -1;
    }

    s_mass_before = 0;
    for (int i = 0; i < 4; i++) {
        if (mass_unit_mounted(i))
            s_mass_before |= (1u << i);
    }
    log_info("MX4SIO: carregando o driver (MMCE ativo=%d, unidades mass antes=0x%x)", s_mmce_loaded, s_mass_before);

    iop_mod_lock();
    if (!s_mx4sio_loaded) {
        clock_t t0 = clock();
        int ret = 0;
        int id = SifExecModuleBuffer(mx4sio_bd_irx, size_mx4sio_bd_irx, 0, NULL, &ret);
        clock_t t1 = clock();
        unsigned elapsed_ms = (unsigned)((t1 - t0) * 1000 / CLOCKS_PER_SEC);
        log_info("MX4SIO-BD carregado: id=%d ret=%d (%u ms)", id, ret, elapsed_ms);
        if (id >= 0 && ret != 1) { /* ret 1 = NO_RESIDENT_END: o modulo se descarregou */
            s_mx4sio_loaded = 1;
            s_mx4sio_t0 = t1;
        } else {
            s_mx4sio_tried = 1;
            log_warn("MX4SIO: driver nao ficou residente (id=%d ret=%d)", id, ret);
        }
    }
    iop_mod_unlock();

    return s_mx4sio_loaded ? 0 : -1;
}

int mx4sio_ensure_loaded(void)
{
    return mx4sio_can_load() ? mx4sio_load() : -1;
}

/* Procura o cartao SD entre mass0:..mass3:, sem esperar. Devolve 1 quando ele aparece (uma vez so).
 * Reconhece pelo nome do driver ("sdc"/"mx4sio"): a ordem das unidades muda conforme o que esta ligado.
 * Cada acesso pega a trava do barramento, porque a unidade pode ser o proprio cartao do slot 2; com a trava
 * ocupada (capas sendo lidas do MMCE) fica para a proxima vez. */
int mx4sio_poll(void)
{
    static unsigned int s_logged = 0;
    if (!s_mx4sio_loaded || s_mx4sio_mask)
        return 0;
    for (int i = 0; i < 4; i++) {
        char drv[16];
        if (!sio2_trylock())
            return 0;
        int mounted = mass_unit_mounted(i);
        int named = mounted ? mass_unit_driver(i, drv, sizeof(drv)) : -1;
        sio2_unlock();
        if (!mounted)
            continue;
        int is_mx = (named == 0) && (strcmp(drv, "sdc") == 0 || strcmp(drv, "mx4sio") == 0);
        if (named != 0) {
            /* Sem nome: so vale como MX4SIO se a unidade surgiu depois do driver e continua sem nome */
            if (++s_noname[i] < 3 || (s_mass_before & (1u << i)))
                continue;
            snprintf(drv, sizeof(drv), "sem nome");
            is_mx = 1;
        }
        if (is_mx) {
            s_mx4sio_mask |= (1u << i);
            log_info("MX4SIO: cartao SD encontrado em mass%d: (driver '%s', %d ms depois da carga)", i, drv,
                     (int)(((long long)(clock() - s_mx4sio_t0) * 1000) / CLOCKS_PER_SEC));
            return 1;
        }
        if (!(s_logged & (1u << i))) {
            s_logged |= (1u << i);
            log_info("MX4SIO: mass%d: nao e o cartao SD (driver '%s')", i, drv);
        }
    }
    return 0;
}

/* Espera o cartao ate max_ms depois da carga do driver (nao depois da chamada: quem chama de novo sem cartao
 * nao espera outra vez). Devolve a unidade ou -1. */
int mx4sio_wait_card(int max_ms)
{
    if (!s_mx4sio_loaded)
        return -1;
    while (!s_mx4sio_mask && !mx4sio_poll()) {
        int ms = (int)(((long long)(clock() - s_mx4sio_t0) * 1000) / CLOCKS_PER_SEC);
        if (ms >= max_ms)
            break;
        usleep(100000);
    }
    return mx4sio_get_unit();
}

/* Frase curta para a tela quando nao ha cartao do MX4SIO para mostrar */
const char *mx4sio_status_text(void)
{
    if (s_mx4sio_loaded)
        return "Procurando o cartao SD do MX4SIO no slot 2...";
    if (s_slot2_mc)
        return "Slot 2 com Memory Card: retire-o para usar o MX4SIO";
    if (s_mx4sio_tried)
        return "O driver do MX4SIO nao carregou (veja launcher.log)";
    return "Preparando o MX4SIO...";
}

/* O USBD entra antes dos outros modulos embutidos porque desliga o controlador de USB. Depois do reinicio do IOP ele
 * ainda roda com as listas do programa anterior e grava um contador na memoria a cada 1 ms: no PCSX2 essa gravacao
 * caiu no codigo do bdmfs_fatfs e travou o IOP (docs/sources.md, "USB ligado no reinicio do IOP"). */
static void usbd_load(void)
{
    static int s_loaded = 0;
    if (s_loaded) return;
    s_loaded = 1;
    int ret = 0;
    clock_t t0 = clock();
    int id = SifExecModuleBuffer(usbd_irx, size_usbd_irx, 0, NULL, &ret);
    log_info("USBD carregado: id=%d ret=%d (%u ms)", id, ret, (unsigned)((clock() - t0) * 1000 / CLOCKS_PER_SEC));
}

void init_ps2_hardware_pre(void)
{
    clock_t t_start = clock();

    /* 1. Inicializa o SIF RPC */
    sceSifInitRpc(0);

    /* Em hardware real (fora de host:/PCSX2), reseta o IOP para limpar IRXs antigos do loader
     * (ex.: rom0:SIO2MAN do wLaunchELF/Fortuna) e permitir carregar freesio2 (sio2man_irx) para MX4SIO. */
    int did_iop_reset = 0;
    if (strncmp(g_boot_path, "host", 4) != 0) {
        while (!SifIopReset("", 0)) {}
        while (!SifIopSync()) {}
        sceSifInitRpc(0);
        did_iop_reset = 1;
    }

    /* 2. Inicializa o Heap do IOP (alocação de buffers para SifExecModuleBuffer) */
    SifInitIopHeap();

    /* 3. Inicializa o RPC de carregamento de módulos */
    SifLoadFileInit();

    /* 4. Patches SBV para permitir carregar módulos IRX da memória (LMB) */
    sbv_patch_enable_lmb();
    sbv_patch_disable_prefix_check();

    /* 5. Cria semáforo único do EE para serializar chamadas de carga no IOP */
    if (s_iop_mod_sema < 0) {
        ee_sema_t sema;
        memset(&sema, 0, sizeof(sema));
        sema.init_count = 1;
        sema.max_count = 1;
        s_iop_mod_sema = CreateSema(&sema);
        log_info("IOP: Semaforo de modulos criado (id=%d)", s_iop_mod_sema);
    }
    /* Trava do SIO2 criada aqui, antes de qualquer thread existir */
    sio2_lock();
    sio2_unlock();

    /* 6. Módulos SIO2, Memory Card e PADMAN */
    if (did_iop_reset) {
        usbd_load();
        /* Depois do reset nada da ROM esta carregado: se o sio2man embutido falhar, usa os modulos
         * X* da BIOS (mesmo protocolo da libpad usada aqui), senao ficariamos sem controle e sem MC. */
        int ret = 0;
        int id = SifExecModuleBuffer(sio2man_irx, size_sio2man_irx, 0, NULL, &ret);
        if (id < 0 || ret == 1) {
            printf("IOP: sio2man embutido falhou (id=%d ret=%d) - usando rom0:X*\n", id, ret);
            SifLoadModule("rom0:XSIO2MAN", 0, NULL);
            SifLoadModule("rom0:XMCMAN", 0, NULL);
            SifLoadModule("rom0:XMCSERV", 0, NULL);
            SifLoadModule("rom0:XPADMAN", 0, NULL);
        } else {
            id = SifExecModuleBuffer(mcman_irx, size_mcman_irx, 0, NULL, &ret);
            if (id < 0 || ret == 1) printf("IOP: mcman falhou (id=%d ret=%d)\n", id, ret);
            id = SifExecModuleBuffer(mcserv_irx, size_mcserv_irx, 0, NULL, &ret);
            if (id < 0 || ret == 1) printf("IOP: mcserv falhou (id=%d ret=%d)\n", id, ret);
            id = SifExecModuleBuffer(padman_irx, size_padman_irx, 0, NULL, &ret);
            if (id < 0 || ret == 1) printf("IOP: padman falhou (id=%d ret=%d)\n", id, ret);
        }
    } else {
        SifLoadModule("rom0:SIO2MAN", 0, NULL);
        SifLoadModule("rom0:MCMAN", 0, NULL);
        SifLoadModule("rom0:MCSERV", 0, NULL);
        SifLoadModule("rom0:PADMAN", 0, NULL);
    }

    /* 7. Inicializa o fileXio / iomanX de forma limpa no boot */
    clock_t fx0 = clock();
    enum FILEXIO_INIT_STATUS fx_st = init_fileXio_driver();
    clock_t fx1 = clock();
    log_info("fileXio: init_fileXio_driver status=%d (%u ms)",
             (int)fx_st, (unsigned)((fx1 - fx0) * 1000 / CLOCKS_PER_SEC));

    clock_t t_end = clock();
    log_info("BOOT: init_ps2_hardware_pre concluido em %u ms",
             (unsigned)((t_end - t_start) * 1000 / CLOCKS_PER_SEC));
}

void init_ps2_hardware_bdm(void)
{
    log_info("Inicializando subsistema BDM e armazenamento USB...");

    iop_mod_lock();

    clock_t t_total0 = clock();
    int ret = 0;
    int id;
    clock_t t0, t1;

    /* 1. BDM Core */
    t0 = clock();
    id = SifExecModuleBuffer(ps2_bdm_irx, size_ps2_bdm_irx, 0, NULL, &ret);
    t1 = clock();
    log_info("BDM Core carregado: id=%d ret=%d (%u ms)", id, ret, (unsigned)((t1 - t0) * 1000 / CLOCKS_PER_SEC));

    /* 2. FatFS */
    t0 = clock();
    id = SifExecModuleBuffer(bdmfs_fatfs_irx, size_bdmfs_fatfs_irx, 0, NULL, &ret);
    t1 = clock();
    log_info("BDM FatFS carregado: id=%d ret=%d (%u ms)", id, ret, (unsigned)((t1 - t0) * 1000 / CLOCKS_PER_SEC));

    /* 3. USBD Stack e Mass Driver */
    usbd_load();

    t0 = clock();
    id = SifExecModuleBuffer(usbmass_bd_irx, size_usbmass_bd_irx, 0, NULL, &ret);
    t1 = clock();
    log_info("USBMASS-BD carregado: id=%d ret=%d (%u ms)", id, ret, (unsigned)((t1 - t0) * 1000 / CLOCKS_PER_SEC));

    /* 3b. DS34USB Menu Pad Driver */
    t0 = clock();
    id = SifExecModuleBuffer(ds34usb_irx, size_ds34usb_irx, 0, NULL, &ret);
    t1 = clock();
    log_info("DS34USB carregado: id=%d ret=%d (%u ms)", id, ret, (unsigned)((t1 - t0) * 1000 / CLOCKS_PER_SEC));

    /* 4. MX4SIO: fora do boot. Entra depois que a tela abriu (games/mx4sio_auto.c) ou quando o usuario
     * abre MX4SIO no Gerenciador de Arquivos. */

    clock_t t_total1 = clock();
    log_info("BDM: Modulos de armazenamento USB carregados em %u ms",
             (unsigned)((t_total1 - t_total0) * 1000 / CLOCKS_PER_SEC));

    /* Libera o semáforo de módulos antes de aguardar a enumeração de disco */
    iop_mod_unlock();

    /* 4. Aguarda a enumeração e montagem assíncrona do USB no IOP */
    for (int retry = 0; retry < 20; retry++) {
        DIR *d = opendir("mass0:/");
        if (!d) d = opendir("mass:/");
        if (d) {
            closedir(d);
            log_info("BDM: Dispositivo USB detectado e montado com sucesso na tentativa %d (%d ms)",
                     retry + 1, (retry + 1) * 100);
            break;
        }
        usleep(100000); /* 100ms */
    }
    /* 5. Se o launcher iniciou a partir de mmce0:/mmce1:, carrega mmceman antes do launcher.ini */
    if (strncmp(g_boot_path, "mmce", 4) == 0) {
        mmce_ensure_loaded();
    }
}
