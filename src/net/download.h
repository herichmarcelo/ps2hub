#ifndef PS2L_DOWNLOAD_H
#define PS2L_DOWNLOAD_H

#include "net/catalog.h"
#include <tamtypes.h>

#define MAX_DOWNLOAD_TASKS 16

typedef enum {
    DL_STATUS_QUEUED = 0,
    DL_STATUS_DOWNLOADING,
    DL_STATUS_VERIFYING,
    DL_STATUS_COMPLETED,
    DL_STATUS_FAILED,
    DL_STATUS_CANCELLED
} DownloadStatus;

typedef struct {
    CatalogItem item;
    DownloadStatus status;
    float progress;          /* 0.0f a 100.0f */
    u32 downloaded_bytes;
    u32 speed_kbps;
    char error_msg[64];
} DownloadTask;

void download_init(void);
void download_update(float dt);
int download_add(const CatalogItem *item);
int download_cancel(int idx);
int download_retry(int idx);
int download_get_count(void);
const DownloadTask *download_get_at(int idx);

#endif
