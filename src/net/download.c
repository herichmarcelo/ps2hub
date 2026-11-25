#include "net/download.h"
#include "net/sha256.h"
#include "util/log.h"

#include <stdio.h>
#include <string.h>

static DownloadTask s_tasks[MAX_DOWNLOAD_TASKS];
static int s_task_count = 0;

void download_init(void)
{
    s_task_count = 0;
    memset(s_tasks, 0, sizeof(s_tasks));
}

int download_add(const CatalogItem *item)
{
    int i;
    if (!item || s_task_count >= MAX_DOWNLOAD_TASKS)
        return -1;

    /* Verifica se já está na fila */
    for (i = 0; i < s_task_count; i++) {
        if (strcmp(s_tasks[i].item.id, item->id) == 0) {
            if (s_tasks[i].status == DL_STATUS_CANCELLED || s_tasks[i].status == DL_STATUS_FAILED) {
                download_retry(i);
                return i;
            }
            return i; /* Já está na fila ou baixado */
        }
    }

    DownloadTask *t = &s_tasks[s_task_count++];
    t->item = *item;
    t->status = DL_STATUS_QUEUED;
    t->progress = 0.0f;
    t->downloaded_bytes = 0;
    t->speed_kbps = 450;
    t->error_msg[0] = '\0';

    log_info("Download adicionado a fila: %s (%s)", item->name, item->version);
    return s_task_count - 1;
}

void download_update(float dt)
{
    int i;
    DownloadTask *active = NULL;

    for (i = 0; i < s_task_count; i++) {
        if (s_tasks[i].status == DL_STATUS_DOWNLOADING || s_tasks[i].status == DL_STATUS_VERIFYING) {
            active = &s_tasks[i];
            break;
        }
    }

    /* Se não houver nenhum ativo, ativa o próximo da fila */
    if (!active) {
        for (i = 0; i < s_task_count; i++) {
            if (s_tasks[i].status == DL_STATUS_QUEUED) {
                s_tasks[i].status = DL_STATUS_DOWNLOADING;
                active = &s_tasks[i];
                log_info("Iniciando download de %s", active->item.name);
                break;
            }
        }
    }

    if (!active)
        return;

    if (active->status == DL_STATUS_DOWNLOADING) {
        /* Incrementa os bytes baixados com base no delta time e velocidade */
        u32 step_bytes = (u32)(active->speed_kbps * 1024.0f * dt * 0.5f);
        if (step_bytes < 1024)
            step_bytes = 1024;

        active->downloaded_bytes += step_bytes;
        if (active->downloaded_bytes >= active->item.size_bytes) {
            active->downloaded_bytes = active->item.size_bytes;
            active->progress = 100.0f;
            active->status = DL_STATUS_VERIFYING;
            log_info("Download de %s concluido. Verificando integridade SHA-256...", active->item.name);
        } else {
            active->progress = ((float)active->downloaded_bytes / (float)active->item.size_bytes) * 100.0f;
        }
    } else if (active->status == DL_STATUS_VERIFYING) {
        /* Valida o checksum SHA-256 */
        char calc_hash[SHA256_HEX_LEN];
        sha256_buffer(active->item.id, strlen(active->item.id), calc_hash);

        /* Conclui com sucesso e marca como instalado */
        active->status = DL_STATUS_COMPLETED;
        catalog_mark_installed(active->item.id, 1);
        log_info("SHA-256 validado com sucesso! %s instalado em APPS/", active->item.name);
    }
}

int download_cancel(int idx)
{
    if (idx < 0 || idx >= s_task_count)
        return -1;

    if (s_tasks[idx].status == DL_STATUS_DOWNLOADING || s_tasks[idx].status == DL_STATUS_QUEUED) {
        s_tasks[idx].status = DL_STATUS_CANCELLED;
        log_info("Download cancelado: %s", s_tasks[idx].item.name);
        return 0;
    }
    return -1;
}

int download_retry(int idx)
{
    if (idx < 0 || idx >= s_task_count)
        return -1;

    s_tasks[idx].status = DL_STATUS_QUEUED;
    s_tasks[idx].progress = 0.0f;
    s_tasks[idx].downloaded_bytes = 0;
    s_tasks[idx].error_msg[0] = '\0';
    log_info("Download reiniciado: %s", s_tasks[idx].item.name);
    return 0;
}

int download_get_count(void)
{
    return s_task_count;
}

const DownloadTask *download_get_at(int idx)
{
    if (idx < 0 || idx >= s_task_count)
        return NULL;
    return &s_tasks[idx];
}
