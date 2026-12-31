#include "net/smb_manager.h"
#include "net/http_client.h"
#include "net/net_manager.h"
#include "irx/irx_modules.h"
#include "games/iso9660.h"
#include "util/log.h"
#include "util/ini.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdint.h>
#include <time.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>

#include <kernel.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <ps2smb.h>

#include <smb2/smb2.h>
#include <smb2/libsmb2.h>

extern void *_gp;

/* Declaração de devctl para módulos IOP sem conflitar tipos POSIX stat */
int fileXioDevctl(const char *name, int cmd, void *arg, unsigned int arglen, void *buf, unsigned int buflen);

/* Stub obrigatório para libsmb2 compilar no PlayStation 2 EE */
int gethostname(char *name, size_t len)
{
    if (name && len > 0) {
        strncpy(name, "PS2HUB", len - 1);
        name[len - 1] = '\0';
    }
    return 0;
}

static volatile SmbState s_smb_state = SMB_STATE_OFF;
static volatile int s_smb_running = 0;
static volatile int s_connect_req = 0;
static volatile int s_disconnect_req = 0;

static char s_smb_stack[16384] __attribute__((aligned(16)));
static int  s_smb_thread_id = -1;

static struct smb2_context *s_smb2_ctx = NULL;
static int s_smbman_loaded  = 0;
static int s_smb1_logged_on = 0;

/* A libsmb2 nao aceita duas tarefas na mesma conexao: cada uma leria a resposta do pedido da outra. Capas, player
 * e tela principal usam o SMB ao mesmo tempo, entao todo acesso passa por esta trava (a mesma tarefa pode repetir).
 * s_smb_gen muda quando a conexao e destruida: um arquivo aberto na anterior nao pode mais ser usado. */
static int s_smb_sema = -1;
static volatile int s_smb_owner = -1;
static int s_smb_depth = 0;
static volatile unsigned s_smb_gen = 1;

/* max_ms < 0: espera ate conseguir. Devolve 0 se o tempo acabou. */
static int smb_lock(int max_ms)
{
    int me = GetThreadId();
    if (s_smb_owner == me) {
        s_smb_depth++;
        return 1;
    }
    if (max_ms < 0) {
        WaitSema(s_smb_sema);
    } else {
        for (int ms = 0; PollSema(s_smb_sema) != s_smb_sema; ms += 10) {
            if (ms >= max_ms) return 0;
            usleep(10000);
        }
    }
    s_smb_owner = me;
    s_smb_depth = 1;
    return 1;
}

static void smb_unlock(void)
{
    if (--s_smb_depth > 0) return;
    s_smb_owner = -1;
    SignalSema(s_smb_sema);
}

/* Com a trava na mao */
static void smb2_drop(void)
{
    s_smb_gen++;
    if (s_smb2_ctx) {
        smb2_destroy_context(s_smb2_ctx);
        s_smb2_ctx = NULL;
    }
}

/* Trava e confere: so quem recebe 1 pode usar a conexao, e precisa chamar smb_unlock no fim */
static int smb_enter(void)
{
    if (s_smb_state != SMB_STATE_CONNECTED) return 0;
    smb_lock(-1);
    if (s_smb_state == SMB_STATE_CONNECTED) return 1; /* pode ter caido enquanto esperava */
    smb_unlock();
    return 0;
}

/* Com a trava na mao, depois de um erro: "arquivo nao existe" e resposta do servidor; sem resposta nem ao eco, a
 * conexao caiu. Antes o estado continuava "Conectado" e nada mais abria ate reiniciar o HUB. */
static void smb2_check_alive(const char *what, const char *path)
{
    if (!s_smb2_ctx) return;
    char err[128];
    snprintf(err, sizeof(err), "%s", smb2_get_error(s_smb2_ctx));
    if (strstr(err, "NOT_FOUND") || strstr(err, "NO_SUCH_FILE")) return;
    int alive = smb2_get_fd(s_smb2_ctx) >= 0 && smb2_echo(s_smb2_ctx) == 0;
    log_warn("SMB2: %s '%s' falhou: %s%s", what, path ? path : "", err, alive ? "" : "; a conexao caiu");
    if (!alive) {
        smb2_drop();
        s_smb_state = SMB_STATE_SERVER_DOWN;
    }
}

static void smb_worker_thread(void *arg)
{
    (void)arg;
    s_smb_running = 1;

    while (s_smb_running) {
        if (s_disconnect_req) {
            s_disconnect_req = 0;
            smb_lock(-1);
            smb2_drop();
            if (s_smb1_logged_on) {
                fileXioDevctl("smb:", SMB_DEVCTL_LOGOFF, NULL, 0, NULL, 0);
                s_smb1_logged_on = 0;
            }
            s_smb_state = SMB_STATE_OFF;
            smb_unlock();
            log_info("SMB: Desconectado com sucesso");
        }

        if (s_connect_req) {
            s_connect_req = 0;

            /* 1. Aguarda conectividade de rede (link físico e IP) */
            if (!net_manager_is_connected()) {
                s_smb_state = SMB_STATE_WAIT_NET;
                int wait_count = 0;
                while (s_smb_running && !net_manager_is_connected() && wait_count < 60) {
                    usleep(200000); /* 200ms */
                    wait_count++;
                }
                if (!s_smb_running) break; /* smb_manager_shutdown */
                if (!net_manager_is_connected()) {
                    log_warn("SMB: Pilha de rede nao conectada apos timeout. Conexao SMB suspensa.");
                    s_smb_state = SMB_STATE_WAIT_NET;
                    continue;
                }
            }

            LauncherConfig *cfg = ini_get();
            if (!cfg || cfg->smb_server[0] == '\0') {
                log_warn("SMB: Servidor nao definido nas configuracoes");
                s_smb_state = SMB_STATE_ERROR;
                continue;
            }

            if (cfg->smb_share[0] == '\0') {
                strncpy(cfg->smb_share, "ps2smb", sizeof(cfg->smb_share) - 1);
            }

            s_smb_state = SMB_STATE_CONNECTING;
            log_info("SMB: Conectando a '%s/%s' (Proto: %s, Porta: %d)...",
                     cfg->smb_server, cfg->smb_share,
                     (cfg->smb_proto == 0) ? "SMB2/3" : "SMB1", cfg->smb_port);

            if (cfg->smb_proto == 0) {
                /* ─── Modo Moderno: SMB2 / SMB3 via libsmb2 no EE ───────── */
                /* O estado ja e CONNECTING: ate terminar, ninguem mais pede nada por esta conexao */
                smb_lock(-1);
                smb2_drop();
                smb_unlock();

                s_smb2_ctx = smb2_init_context();
                if (!s_smb2_ctx) {
                    log_error("SMB2: Falha ao alocar contexto smb2");
                    s_smb_state = SMB_STATE_ERROR;
                    continue;
                }

                /* Habilita e suporta assinatura obrigatória para compatibilidade com Windows 11 */
                smb2_set_security_mode(s_smb2_ctx, SMB2_NEGOTIATE_SIGNING_ENABLED | SMB2_NEGOTIATE_SIGNING_REQUIRED);
                smb2_set_timeout(s_smb2_ctx, 5); /* 5s timeout max */

                const char *user = (cfg->smb_user[0] && strcasecmp(cfg->smb_user, "guest") != 0)
                                   ? cfg->smb_user : "GUEST";
                smb2_set_user(s_smb2_ctx, user);

                if (cfg->smb_password[0]) {
                    smb2_set_password(s_smb2_ctx, cfg->smb_password);
                }

                char server[80]; /* a libsmb2 usa a 445 se a porta nao vier junto do endereco; a 139 e do SMB1 */
                if (cfg->smb_port > 0 && cfg->smb_port != 445 && cfg->smb_port != 139)
                    snprintf(server, sizeof(server), "%s:%d", cfg->smb_server, cfg->smb_port);
                else
                    snprintf(server, sizeof(server), "%s", cfg->smb_server);
                int ret = smb2_connect_share(s_smb2_ctx, server, cfg->smb_share, user);
                if (ret < 0) {
                    const char *err = smb2_get_error(s_smb2_ctx);
                    log_warn("SMB2: Erro ao conectar share '%s/%s': %s (ret=%d)",
                             cfg->smb_server, cfg->smb_share, err ? err : "desconhecido", ret);

                    if (err && (strstr(err, "LOGON_FAILURE") || strstr(err, "ACCESS_DENIED"))) {
                        s_smb_state = SMB_STATE_AUTH_FAILED;
                    } else if (err && (strstr(err, "BAD_NETWORK_NAME") || strstr(err, "NOT_FOUND"))) {
                        s_smb_state = SMB_STATE_SHARE_NOT_FOUND;
                    } else {
                        s_smb_state = SMB_STATE_SERVER_DOWN;
                    }

                    smb2_destroy_context(s_smb2_ctx);
                    s_smb2_ctx = NULL;
                } else {
                    s_smb_state = SMB_STATE_CONNECTED;
                    log_info("SMB2: Conexao estabelecida com sucesso em '%s/%s'!",
                             cfg->smb_server, cfg->smb_share);
                }
            } else {
                /* ─── Modo Legado: SMB1 via smbman.irx no IOP ───────────── */
                if (!s_smbman_loaded) {
                    iop_mod_lock();
                    int ret = 0;
                    int id = SifExecModuleBuffer(smbman_irx, size_smbman_irx, 0, NULL, &ret);
                    iop_mod_unlock();
                    if (id < 0 || ret == 1) {
                        log_error("SMB1: Falha ao carregar smbman.irx (id=%d ret=%d)", id, ret);
                        s_smb_state = SMB_STATE_ERROR;
                        continue;
                    }
                    s_smbman_loaded = 1;
                    log_info("SMB1: smbman.irx carregado no IOP");
                }

                smbLogOn_in_t logon;
                memset(&logon, 0, sizeof(logon));
                snprintf(logon.serverIP, sizeof(logon.serverIP), "%.15s", cfg->smb_server);
                logon.serverPort = cfg->smb_port;
                snprintf(logon.User, sizeof(logon.User), "%.31s", cfg->smb_user[0] ? cfg->smb_user : "GUEST");
                snprintf(logon.Password, sizeof(logon.Password), "%.31s", cfg->smb_password);
                logon.PasswordType = PLAINTEXT_PASSWORD;

                int ret = fileXioDevctl("smb:", SMB_DEVCTL_LOGON, (void *)&logon, sizeof(logon), NULL, 0);
                if (ret != 0) {
                    log_warn("SMB1: Logon falhou com codigo 0x%X", ret);
                    if (ret == SMB_DEVCTL_LOGON_ERR_LOGON) {
                        s_smb_state = SMB_STATE_AUTH_FAILED;
                    } else {
                        s_smb_state = SMB_STATE_SERVER_DOWN;
                    }
                    continue;
                }

                smbOpenShare_in_t share;
                memset(&share, 0, sizeof(share));
                strncpy(share.ShareName, cfg->smb_share, sizeof(share.ShareName) - 1);
                strncpy(share.Password, cfg->smb_password, sizeof(share.Password) - 1);
                share.PasswordType = PLAINTEXT_PASSWORD;

                ret = fileXioDevctl("smb:", SMB_DEVCTL_OPENSHARE, (void *)&share, sizeof(share), NULL, 0);
                if (ret != 0) {
                    log_warn("SMB1: OpenShare '%s' falhou: 0x%X", cfg->smb_share, ret);
                    s_smb_state = SMB_STATE_SHARE_NOT_FOUND;
                    fileXioDevctl("smb:", SMB_DEVCTL_LOGOFF, NULL, 0, NULL, 0);
                    continue;
                }

                s_smb1_logged_on = 1;
                s_smb_state = SMB_STATE_CONNECTED;
                log_info("SMB1: Conectado e compartilhamento '%s' aberto!", cfg->smb_share);
            }
        }

        usleep(250000); /* 250ms */
    }
}

void smb_manager_init(void)
{
    s_smb_state = SMB_STATE_OFF;
    s_connect_req = 0;
    s_disconnect_req = 0;

    if (s_smb_sema < 0) {
        ee_sema_t sem = { .init_count = 1, .max_count = 1, .option = 0 };
        s_smb_sema = CreateSema(&sem);
    }

    if (s_smb_thread_id < 0) {
        ee_thread_t th;
        memset(&th, 0, sizeof(th));
        th.func = smb_worker_thread;
        th.stack = s_smb_stack;
        th.stack_size = sizeof(s_smb_stack);
        th.gp_reg = &_gp;
        th.initial_priority = 0x48;
        s_smb_thread_id = CreateThread(&th);
        if (s_smb_thread_id >= 0) {
            StartThread(s_smb_thread_id, NULL);
            log_info("SMB: Thread de suporte assincrono iniciada (id=%d)", s_smb_thread_id);
        } else {
            log_error("SMB: Falha ao criar thread de suporte (ret=%d)", s_smb_thread_id);
        }
    }
}

void smb_manager_connect(void)
{
    if (s_smb_thread_id < 0) {
        smb_manager_init();
    }
    s_connect_req = 1;
}

void smb_manager_disconnect(void)
{
    s_disconnect_req = 1;
}

SmbState smb_manager_get_state(void)
{
    return s_smb_state;
}

int smb_manager_is_connected(void)
{
    return (s_smb_state == SMB_STATE_CONNECTED);
}

const char *smb_manager_get_status_str(void)
{
    switch (s_smb_state) {
    case SMB_STATE_OFF:             return "Desativado";
    case SMB_STATE_WAIT_NET:        return "Aguardando Rede...";
    case SMB_STATE_CONNECTING:      return "Conectando ao Servidor...";
    case SMB_STATE_CONNECTED:       return "Conectado e Operacional";
    case SMB_STATE_AUTH_FAILED:     return "Erro: Usuario / Senha Invalidos";
    case SMB_STATE_SHARE_NOT_FOUND: return "Erro: Pasta Compartilhada Inexistente";
    case SMB_STATE_SERVER_DOWN:     return "Erro: Servidor Inacessivel / Timeout";
    case SMB_STATE_ERROR:           return "Erro de Comunicacao SMB";
    default:                        return "Desconhecido";
    }
}

const char *smb_manager_get_server(void)
{
    LauncherConfig *cfg = ini_get();
    return cfg ? cfg->smb_server : "";
}

const char *smb_manager_get_share(void)
{
    LauncherConfig *cfg = ini_get();
    return cfg ? cfg->smb_share : "";
}

static int list_dir(const char *subpath, SmbDirCallback cb, void *user_data)
{
    LauncherConfig *cfg = ini_get();
    if (!cfg) return -1;

    /* Remove prefixos redundantes ("smb:/", "smb:", "/") */
    char clean[256];
    const char *p = subpath ? subpath : "";
    if (strncmp(p, "smb:/", 5) == 0) p += 5;
    else if (strncmp(p, "smb:", 4) == 0) p += 4;
    while (*p == '/') p++;
    strncpy(clean, p, sizeof(clean) - 1);
    clean[sizeof(clean) - 1] = '\0';
    int clen = strlen(clean);
    if (clen > 0 && clean[clen - 1] == '/') clean[clen - 1] = '\0';

    if (cfg->smb_proto == 0) {
        /* SMB2 / SMB3 moderno via libsmb2 */
        if (!s_smb2_ctx) return -1;

        struct smb2dir *dir = smb2_opendir(s_smb2_ctx, clean);
        if (!dir) {
            log_info("SMB2: Pasta '%s' vazia ou inexistente no compartilhamento", clean);
            smb2_check_alive("pasta", clean);
            return 0;
        }

        int count = 0;
        struct smb2dirent *ent;
        while ((ent = smb2_readdir(s_smb2_ctx, dir)) != NULL) {
            if (!ent->name || strcmp(ent->name, ".") == 0 || strcmp(ent->name, "..") == 0)
                continue;

            int is_dir = (ent->st.smb2_type == SMB2_TYPE_DIRECTORY);
            if (cb) {
                cb(ent->name, (uint64_t)ent->st.smb2_size, is_dir, user_data);
            }
            count++;
        }
        smb2_closedir(s_smb2_ctx, dir);
        return count;
    } else {
        /* SMB1 legado via fileXio/libcglue */
        char smb_path[300];
        if (clean[0]) {
            snprintf(smb_path, sizeof(smb_path), "smb:/%s", clean);
        } else {
            snprintf(smb_path, sizeof(smb_path), "smb:/");
        }

        DIR *d = opendir(smb_path);
        if (!d) return 0;

        int count = 0;
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL) {
            if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0)
                continue;

            int is_dir = (ent->d_type == DT_DIR || !strchr(ent->d_name, '.'));
            if (cb) {
                cb(ent->d_name, 0, is_dir, user_data);
            }
            count++;
        }
        closedir(d);
        return count;
    }
}

int smb_manager_list_dir(const char *subpath, SmbDirCallback cb, void *user_data)
{
    if (!smb_enter()) return -1;
    int r = list_dir(subpath, cb, user_data);
    smb_unlock();
    return r;
}

static int download_file(const char *smb_rel_path, const char *dest_local_path, SmbProgressCallback progress_cb)
{
    if (!smb_rel_path || !dest_local_path)
        return -1;

    LauncherConfig *cfg = ini_get();
    if (!cfg) return -1;

    /* Remove prefixos redundantes ("smb:/", "smb:", "/") */
    char clean[256];
    const char *p = smb_rel_path;
    if (strncmp(p, "smb:/", 5) == 0) p += 5;
    else if (strncmp(p, "smb:", 4) == 0) p += 4;
    while (*p == '/') p++;
    strncpy(clean, p, sizeof(clean) - 1);
    clean[sizeof(clean) - 1] = '\0';
    int clen = strlen(clean);
    if (clen > 0 && clean[clen - 1] == '/') clean[clen - 1] = '\0';

    log_info("SMB: Baixando '%s' para '%s'...", clean, dest_local_path);

    /* Garante criacao do diretorio pai caso nao exista */
    char dir_buf[256];
    strncpy(dir_buf, dest_local_path, sizeof(dir_buf) - 1);
    dir_buf[sizeof(dir_buf) - 1] = '\0';
    char *last_slash = strrchr(dir_buf, '/');
    if (last_slash) {
        *last_slash = '\0';
        mkdir(dir_buf, 0777);
    }

    /* Aloca buffer de transferencia de 32 KB */
    uint8_t *chunk = (uint8_t *)malloc(32768);
    if (!chunk) {
        log_error("SMB: Falha de alocacao para buffer de 32KB");
        return -1;
    }

    FILE *fout = fopen(dest_local_path, "wb");
    if (!fout) {
        log_error("SMB: Falha ao abrir destino '%s' para escrita", dest_local_path);
        free(chunk);
        return -2;
    }

    int bad = 0;
    if (cfg->smb_proto == 0) {
        /* SMB2 / SMB3 moderno via libsmb2 */
        if (!s_smb2_ctx) {
            log_error("SMB2: Contexto libsmb2 nao conectado");
            fclose(fout);
            remove(dest_local_path);
            free(chunk);
            return -3;
        }

        struct smb2_stat_64 st;
        size_t total_size = 0;
        if (smb2_stat(s_smb2_ctx, clean, &st) == 0) {
            total_size = (size_t)st.smb2_size;
        }

        struct smb2fh *fh = smb2_open(s_smb2_ctx, clean, O_RDONLY);
        if (!fh) {
            log_error("SMB2: Arquivo '%s' nao encontrado no servidor", clean);
            fclose(fout);
            remove(dest_local_path);
            free(chunk);
            return -4;
        }

        size_t done = 0;
        int nread = 0;
        while ((nread = smb2_read(s_smb2_ctx, fh, chunk, 32768)) > 0) {
            if (fwrite(chunk, 1, nread, fout) != (size_t)nread) { bad = 1; break; }
            done += nread;
            if (progress_cb) {
                progress_cb(done, total_size);
            }
        }
        smb2_close(s_smb2_ctx, fh);
        if (nread < 0 || (total_size && done != total_size)) bad = 1;
    } else {
        /* SMB1 legado via fileXio/libcglue */
        char smb_path[300];
        snprintf(smb_path, sizeof(smb_path), "smb:/%s", clean);
        FILE *fin = fopen(smb_path, "rb");
        if (!fin) {
            log_error("SMB1: Falha ao abrir '%s'", smb_path);
            fclose(fout);
            remove(dest_local_path);
            free(chunk);
            return -4;
        }

        fseek(fin, 0, SEEK_END);
        size_t total_size = (size_t)ftell(fin);
        fseek(fin, 0, SEEK_SET);

        size_t done = 0;
        size_t nread = 0;
        while ((nread = fread(chunk, 1, 32768, fin)) > 0) {
            if (fwrite(chunk, 1, nread, fout) != nread) { bad = 1; break; }
            done += nread;
            if (progress_cb) {
                progress_cb(done, total_size);
            }
        }
        fclose(fin);
        if (done != total_size) bad = 1;
    }

    if (fclose(fout) != 0) bad = 1;
    free(chunk);
    if (bad) { /* disco cheio, ou a rede caiu no meio */
        log_error("SMB: copia incompleta de '%s' para '%s'", clean, dest_local_path);
        remove(dest_local_path);
        return -5;
    }
    log_info("SMB: Download de '%s' concluido com sucesso em '%s'", clean, dest_local_path);
    return 0;
}

int smb_manager_download_file(const char *smb_rel_path, const char *dest_local_path, SmbProgressCallback progress_cb)
{
    if (!smb_enter()) return -3;
    int r = download_file(smb_rel_path, dest_local_path, progress_cb);
    smb_unlock();
    return r;
}

struct smb_reader_ctx {
    struct smb2_context *smb2;
    struct smb2fh *fh;
};

static int smb_iso_read_cb(void *ctx, unsigned lba, void *buf, unsigned n)
{
    struct smb_reader_ctx *rc = (struct smb_reader_ctx *)ctx;
    if (!rc || !rc->smb2 || !rc->fh || !buf || n == 0) return 0;

    uint64_t offset = (uint64_t)lba * 2048ULL;

    /* Quando requisitado menos de um setor (ex: SYSTEM.CNF com ~60-120B),
       lê o setor de 2048 bytes completo alinhado para evitar rejeição por alinhamento no servidor */
    if (n < 2048) {
        static uint8_t s_sec_tmp[2048] __attribute__((aligned(64)));
        uint32_t rem = 2048;
        uint8_t *psec = s_sec_tmp;
        uint64_t off = offset;
        int retries = 0;
        while (rem > 0) {
            int res = smb2_pread(rc->smb2, rc->fh, psec, rem, off);
            if (res <= 0) {
                if (++retries <= 2) {
                    usleep(10000);
                    continue;
                }
                log_warn("SMB2: smb2_pread falhou no lba %u (res=%d, err=%s)",
                         lba, res, smb2_get_error(rc->smb2));
                return 0;
            }
            psec += res;
            off += (uint64_t)res;
            rem -= (uint32_t)res;
        }
        memcpy(buf, s_sec_tmp, n);
        return 1;
    }

    uint8_t *ptr = (uint8_t *)buf;
    unsigned remaining = n;
    int retries = 0;

    while (remaining > 0) {
        int res = smb2_pread(rc->smb2, rc->fh, ptr, remaining, offset);
        if (res <= 0) {
            if (++retries <= 2) {
                usleep(10000);
                continue;
            }
            log_warn("SMB2: smb2_pread falhou no lba %u (res=%d, err=%s)",
                     lba, res, smb2_get_error(rc->smb2));
            return 0;
        }
        ptr += res;
        offset += (uint64_t)res;
        remaining -= (unsigned)res;
    }
    return 1;
}

static int extract_iso_id(const char *subpath, char *out_id, size_t max_len)
{
    if (!subpath || !out_id || max_len == 0) return 0;
    out_id[0] = '\0';

    LauncherConfig *cfg = ini_get();
    if (!cfg) return 0;

    /* Limpa prefixos redundantes */
    char clean[256];
    const char *p = subpath;
    if (strncmp(p, "smb:/", 5) == 0) p += 5;
    else if (strncmp(p, "smb:", 4) == 0) p += 4;
    while (*p == '/' || *p == '\\') p++;
    strncpy(clean, p, sizeof(clean) - 1);
    clean[sizeof(clean) - 1] = '\0';

    if (cfg->smb_proto == 0) {
        /* SMB2 / SMB3 moderno via libsmb2 */
        if (!s_smb2_ctx) {
            log_warn("SMB2: Contexto libsmb2 nulo ao extrair serial");
            return 0;
        }

        /* 1. Tenta abrir com barra normal */
        struct smb2fh *fh = smb2_open(s_smb2_ctx, clean, O_RDONLY);
        if (!fh) {
            /* 2. Tenta com contrabarras (padrão nativo Windows SMB) */
            char win_path[256];
            strncpy(win_path, clean, sizeof(win_path) - 1);
            win_path[sizeof(win_path) - 1] = '\0';
            for (int i = 0; win_path[i]; i++) {
                if (win_path[i] == '/') win_path[i] = '\\';
            }
            fh = smb2_open(s_smb2_ctx, win_path, O_RDONLY);

            if (!fh) {
                /* 3. Tenta com contrabarra inicial (\DVD\jogo.iso) */
                char win_lead[260];
                snprintf(win_lead, sizeof(win_lead), "\\%s", win_path);
                fh = smb2_open(s_smb2_ctx, win_lead, O_RDONLY);
            }
            if (!fh) {
                /* 4. Tenta com barra inicial (/DVD/jogo.iso) */
                char slash_lead[260];
                snprintf(slash_lead, sizeof(slash_lead), "/%s", clean);
                fh = smb2_open(s_smb2_ctx, slash_lead, O_RDONLY);
            }
        }

        if (!fh) {
            log_warn("SMB2: Nao foi possivel abrir '%s' para ler serial: %s",
                     clean, smb2_get_error(s_smb2_ctx));
            return 0;
        }

        struct smb_reader_ctx rctx;
        rctx.smb2 = s_smb2_ctx;
        rctx.fh = fh;

        int res = iso9660_extract_from_reader(smb_iso_read_cb, &rctx, 0, out_id, (int)max_len);
        smb2_close(s_smb2_ctx, fh);

        if (res == 0 && out_id[0] != '\0') {
            log_info("SMB2: Serial extraido de '%s': %s", clean, out_id);
            return 1;
        } else {
            log_warn("SMB2: iso9660_extract_from_reader falhou para '%s' (res=%d)", clean, res);
            return 0;
        }
    } else {
        /* SMB1 legado via fileXio */
        char smb_path[300];
        snprintf(smb_path, sizeof(smb_path), "smb:/%s", clean);
        int ret = iso9660_extract_id(smb_path, out_id, (int)max_len);
        if (ret == 0 && out_id[0] != '\0') {
            log_info("SMB1: Serial extraido de '%s': %s", clean, out_id);
            return 1;
        }
        return 0;
    }
}

int smb_manager_extract_iso_id(const char *subpath, char *out_id, size_t max_len)
{
    if (out_id && max_len) out_id[0] = '\0';
    if (!smb_enter()) {
        log_warn("SMB: extract_iso_id ignorado: SMB nao esta conectado");
        return 0;
    }
    int r = extract_iso_id(subpath, out_id, max_len);
    smb_unlock();
    return r;
}

/* Limite de 5 s da libsmb2 (smb2_set_timeout) mais 1 s do poll interno dela */
#define SMB_CONNECT_WAIT_MS 6000

int smb_manager_server_answers(void)
{
    const LauncherConfig *cfg = ini_get();
    int a, b, c, d;
    char x;
    /* Login recusado: outro programa tentando de novo so gasta tentativas, e o Windows bloqueia a conta */
    if (s_smb_state == SMB_STATE_AUTH_FAILED) {
        log_warn("SMB: login recusado pelo PC; o jogo nao sera aberto");
        return 0;
    }
    if (s_smb_state == SMB_STATE_CONNECTED && s_smb2_ctx && smb_lock(2000)) {
        int alive = s_smb2_ctx && smb2_echo(s_smb2_ctx) == 0;
        smb_unlock();
        if (alive) {
            log_info("SMB: o servidor respondeu pela conexao do HUB");
            return 1;
        }
    }
    if (!cfg || sscanf(cfg->smb_server, "%d.%d.%d.%d%c", &a, &b, &c, &d, &x) != 4)
        return 1; /* por nome: quem abre o jogo resolve */
    clock_t t0 = clock();
    int port = cfg->smb_port > 0 ? cfg->smb_port : 445;
    int r = http_tcp_probe(cfg->smb_server, port, 4);
    log_info("SMB: servidor %s:%d %s (%d ms)", cfg->smb_server, port, r == 0 ? "responde" : "NAO responde",
             (int)(((long long)(clock() - t0) * 1000) / CLOCKS_PER_SEC));
    return r == 0;
}

void smb_manager_shutdown(void)
{
    s_smb_running = 0;

    /* Conectando, a thread do SMB esta usando o contexto: destruir agora seria usar memoria ja liberada. */
    if (s_smb_state == SMB_STATE_CONNECTING) {
        clock_t t0 = clock();
        int ms = 0;
        while (s_smb_state == SMB_STATE_CONNECTING && ms < SMB_CONNECT_WAIT_MS) {
            usleep(10000);
            ms = (int)(((long long)(clock() - t0) * 1000) / CLOCKS_PER_SEC);
        }
        if (s_smb_state == SMB_STATE_CONNECTING) {
            log_warn("SMB: ainda conectando depois de %d ms; a conexao fica como esta", ms);
            return;
        }
        log_info("SMB: tentativa de conexao terminou em %d ms", ms);
    }

    if (s_smb_sema < 0) return; /* nunca iniciado */
    if (!smb_lock(SMB_CONNECT_WAIT_MS)) {
        log_warn("SMB: outra tarefa ainda le da rede depois de %d ms; a conexao fica como esta", SMB_CONNECT_WAIT_MS);
        return;
    }
    smb2_drop();
    if (s_smb1_logged_on) {
        fileXioDevctl("smb:", SMB_DEVCTL_LOGOFF, NULL, 0, NULL, 0);
        s_smb1_logged_on = 0;
    }
    s_smb_state = SMB_STATE_OFF;
    smb_unlock();
}

struct SmbStreamFile {
    int            is_smb2;
    struct smb2fh *fh2;
    FILE          *fp1;
    uint64_t       size;
    uint64_t       pos;
    unsigned       gen; /* s_smb_gen de quando abriu */
};

/* Trava para usar um arquivo ja aberto: 0 se a conexao em que ele foi aberto nao existe mais */
static int stream_enter(SmbStreamFile *f)
{
    if (!f || f->gen != s_smb_gen || !smb_enter()) return 0;
    if (f->gen == s_smb_gen) return 1;
    smb_unlock();
    return 0;
}

static SmbStreamFile *stream_open(const char *smb_path)
{
    const char *rel = smb_path;
    if (strncmp(rel, "smb://", 6) == 0) rel += 6;
    else if (strncmp(rel, "smb:/", 5) == 0) rel += 5;
    else if (strncmp(rel, "smb:", 4) == 0) rel += 4;
    while (*rel == '/' || *rel == '\\') rel++;

    SmbStreamFile *f = (SmbStreamFile *)calloc(1, sizeof(SmbStreamFile));
    if (!f) return NULL;

    if (s_smb2_ctx) {
        struct smb2_stat_64 st;
        if (smb2_stat(s_smb2_ctx, rel, &st) == 0) {
            f->size = st.smb2_size;
        }
        f->fh2 = smb2_open(s_smb2_ctx, rel, O_RDONLY);
        if (!f->fh2) {
            smb2_check_alive("abrir", rel);
            free(f);
            return NULL;
        }
        f->is_smb2 = 1;
        f->pos = 0;
        return f;
    }

    char full1[512];
    snprintf(full1, sizeof(full1), "smb:/%s", rel);
    f->fp1 = fopen(full1, "rb");
    if (!f->fp1) {
        free(f);
        return NULL;
    }
    fseek(f->fp1, 0, SEEK_END);
    long sz = ftell(f->fp1);
    fseek(f->fp1, 0, SEEK_SET);
    f->size = sz > 0 ? (uint64_t)sz : 0;
    f->is_smb2 = 0;
    f->pos = 0;
    return f;
}

SmbStreamFile *smb_manager_stream_open(const char *smb_path)
{
    if (!smb_path || !smb_enter()) return NULL;
    SmbStreamFile *f = stream_open(smb_path);
    if (f) f->gen = s_smb_gen;
    smb_unlock();
    return f;
}

static int stream_read(SmbStreamFile *f, void *buf, size_t len)
{
    if (f->is_smb2) {
        if (!s_smb2_ctx || !f->fh2) return -1;
        int n = smb2_read(s_smb2_ctx, f->fh2, (uint8_t *)buf, (uint32_t)len);
        if (n > 0) f->pos += (uint64_t)n;
        if (n < 0) smb2_check_alive("ler", NULL);
        return n;
    }
    size_t rd = fread(buf, 1, len, f->fp1);
    f->pos += rd;
    return (int)rd;
}

int smb_manager_stream_read(SmbStreamFile *f, void *buf, size_t len)
{
    if (!f || !buf || len == 0) return 0;
    if (!stream_enter(f)) return -1;
    int n = stream_read(f, buf, len);
    smb_unlock();
    return n;
}

static int64_t stream_seek(SmbStreamFile *f, int64_t offset, int whence)
{
    if (f->is_smb2) {
        if (!s_smb2_ctx || !f->fh2) return -1;
        int64_t adj_off = offset;
        int adj_whence = whence;
        if (whence == SEEK_END) {
            adj_off = (int64_t)f->size + offset;
            if (adj_off < 0) adj_off = 0;
            adj_whence = SEEK_SET;
        }
        uint64_t cur = 0;
        int64_t res = smb2_lseek(s_smb2_ctx, f->fh2, adj_off, adj_whence, &cur);
        if (res >= 0) {
            f->pos = cur;
            return (int64_t)cur;
        }
        return res;
    }
    if (fseek(f->fp1, (long)offset, whence) != 0) return -1;
    long p = ftell(f->fp1);
    f->pos = p >= 0 ? (uint64_t)p : 0;
    return (int64_t)f->pos;
}

int64_t smb_manager_stream_seek(SmbStreamFile *f, int64_t offset, int whence)
{
    if (!stream_enter(f)) return -1;
    int64_t r = stream_seek(f, offset, whence);
    smb_unlock();
    return r;
}

uint64_t smb_manager_stream_size(SmbStreamFile *f)
{
    return f ? f->size : 0;
}

uint64_t smb_manager_stream_tell(SmbStreamFile *f)
{
    return f ? f->pos : 0;
}

void smb_manager_stream_close(SmbStreamFile *f)
{
    if (!f) return;
    if (f->is_smb2) {
        /* Conexao trocada: smb2_destroy_context ja liberou o fh2 */
        if (stream_enter(f)) {
            if (f->fh2) smb2_close(s_smb2_ctx, f->fh2);
            smb_unlock();
        }
    } else if (f->fp1) {
        smb_lock(-1);
        fclose(f->fp1);
        smb_unlock();
    }
    free(f);
}
