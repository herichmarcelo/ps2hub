#include "media/hms_file.h"
#include "irx/irx_modules.h"
#include "net/smb_manager.h"
#include "util/log.h"

#include <fcntl.h>
#include <kernel.h>
#include <malloc.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

extern void *_gp;

#define SLOT_SIZE   (32 * 1024)
#define SLOT_COUNT  8
#define SLOT_READY  3    /* o decodificador pede ate 64 KB de uma vez */
#define SIO2_CHUNK  2048 /* o MMCE perde dados em pedidos maiores */
#define STACK_SIZE  (32 * 1024)

struct HmsFile {
    int            fd;
    SmbStreamFile *smb;
    int            sio2;
    int64_t        size;
    int64_t        raw_pos; /* onde o dispositivo esta; so a tarefa de leitura usa */
    int64_t        pos;     /* onde o player esta */

    unsigned char *data;
    struct { int64_t start; int len; } slot[SLOT_COUNT];
    volatile int   first, count; /* fila de blocos lidos; o primeiro e o que o player usa */
    int64_t        next;         /* proxima posicao a ler do dispositivo */
    unsigned       gen;          /* muda a cada salto: um bloco pedido antes dele e descartado */
    volatile int   ended, err, quit;

    int            mtx, has_data, has_room, done;
    int            tid;
    unsigned char *stack;
};

static int new_sema(int init)
{
    ee_sema_t s = { .init_count = init, .max_count = 1, .option = 0 };
    return CreateSema(&s);
}

static int raw_read(HmsFile *f, int64_t at, unsigned char *buf)
{
    if (at >= f->size) return 0;
    if (f->smb) {
        if (f->raw_pos != at && smb_manager_stream_seek(f->smb, at, SEEK_SET) < 0) return -1;
        int n = smb_manager_stream_read(f->smb, buf, SLOT_SIZE);
        f->raw_pos = n > 0 ? at + n : -1;
        return n;
    }

    int step = f->sio2 ? SIO2_CHUNK : SLOT_SIZE, total = 0;
    while (total < SLOT_SIZE && !f->quit) {
        if (f->sio2) sio2_lock();
        int n = -1;
        if (f->raw_pos == at + total || lseek(f->fd, (off_t)(at + total), SEEK_SET) >= 0)
            n = read(f->fd, buf + total, step);
        if (f->sio2) sio2_unlock();
        f->raw_pos = n > 0 ? at + total + n : -1;
        if (n < 0) return total > 0 ? total : -1;
        total += n;
        if (n < step) break;
    }
    return total;
}

static int reader_entry(void *arg)
{
    HmsFile *f = (HmsFile *)arg;
    for (;;) {
        WaitSema(f->mtx);
        if (f->quit) {
            SignalSema(f->mtx);
            break;
        }
        if (f->count == SLOT_COUNT || f->ended) {
            SignalSema(f->mtx);
            WaitSema(f->has_room);
            continue;
        }
        int idx = (f->first + f->count) % SLOT_COUNT;
        int64_t at = f->next;
        unsigned gen = f->gen;
        SignalSema(f->mtx);

        int n = raw_read(f, at, f->data + idx * SLOT_SIZE);

        WaitSema(f->mtx);
        if (gen == f->gen) {
            if (n > 0) {
                f->slot[idx].start = at;
                f->slot[idx].len = n;
                f->next = at + n;
                f->count++;
            } else {
                if (n < 0 || at < f->size) f->err = 1;
                f->ended = 1;
            }
        }
        SignalSema(f->mtx);
        SignalSema(f->has_data);
    }
    SignalSema(f->done);
    return 0;
}

/* Deixa o bloco que contem f->pos na frente da fila. Devolve quantos bytes ha nele a partir dai; 0: fim ou erro */
static int locate(HmsFile *f, unsigned char **p)
{
    if (f->pos < 0 || f->pos >= f->size) return 0;
    int avail = 0;
    WaitSema(f->mtx);
    for (;;) {
        while (f->count > 0) {
            int64_t start = f->slot[f->first].start, end = start + f->slot[f->first].len;
            if (f->pos >= start && f->pos < end) {
                *p = f->data + f->first * SLOT_SIZE + (int)(f->pos - start);
                avail = (int)(end - f->pos);
                goto out;
            }
            if (f->pos < start || f->pos >= f->next) break;
            f->first = (f->first + 1) % SLOT_COUNT;
            f->count--;
            SignalSema(f->has_room);
        }
        if (f->count == 0 && f->pos >= f->next && f->pos < f->next + SLOT_SIZE) {
            if (f->ended) goto out;
            SignalSema(f->mtx);
            WaitSema(f->has_data);
            WaitSema(f->mtx);
            continue;
        }
        /* Salto para fora do que ja foi lido */
        f->gen++;
        f->first = f->count = 0;
        f->next = f->pos & ~(int64_t)(SIO2_CHUNK - 1);
        f->ended = f->err = 0;
        SignalSema(f->has_room);
    }
out:
    SignalSema(f->mtx);
    return avail;
}

HmsFile *hms_file_open(const char *path)
{
    if (!path) return NULL;
    HmsFile *f = (HmsFile *)calloc(1, sizeof(HmsFile));
    if (!f) return NULL;
    f->fd = f->tid = f->mtx = f->has_data = f->has_room = f->done = -1;

    if (strncmp(path, "smb:", 4) == 0) {
        f->smb = smb_manager_stream_open(path);
        if (f->smb) f->size = (int64_t)smb_manager_stream_size(f->smb);
    } else {
        f->sio2 = sio2_path_uses_bus(path);
        if (f->sio2) sio2_lock();
        f->fd = open(path, O_RDONLY);
        if (f->fd >= 0) {
            f->size = lseek(f->fd, 0, SEEK_END);
            lseek(f->fd, 0, SEEK_SET);
        }
        if (f->sio2) sio2_unlock();
    }
    if ((!f->smb && f->fd < 0) || f->size <= 0) {
        log_warn("HMS: nao abriu '%s' (%s, %ld bytes)", path, (f->smb || f->fd >= 0) ? "aberto" : "sem acesso",
                 (long)f->size);
        hms_file_close(f);
        return NULL;
    }
    if (f->size > 0x7FFFFFFF) f->size = 0x7FFFFFFF; /* as posicoes dos decodificadores sao de 32 bits com sinal */

    f->data = (unsigned char *)memalign(64, SLOT_SIZE * SLOT_COUNT);
    f->stack = (unsigned char *)memalign(16, STACK_SIZE);
    f->mtx = new_sema(1);
    f->has_data = new_sema(0);
    f->has_room = new_sema(0);
    f->done = new_sema(0);
    if (f->data && f->stack && f->mtx >= 0 && f->has_data >= 0 && f->has_room >= 0 && f->done >= 0) {
        ee_thread_t th = {0};
        th.func = (void *)reader_entry;
        th.stack = f->stack;
        th.stack_size = STACK_SIZE;
        th.gp_reg = &_gp;
        th.initial_priority = 70; /* abaixo da tela (64), acima da tarefa que decodifica musica (72) */
        f->tid = CreateThread(&th);
    }
    if (f->tid < 0) {
        log_error("HMS: sem memoria para a leitura adiantada");
        hms_file_close(f);
        return NULL;
    }
    StartThread(f->tid, f);
    return f;
}

void hms_file_close(HmsFile *f)
{
    if (!f) return;
    if (f->tid >= 0) {
        f->quit = 1;
        SignalSema(f->has_room);
        WaitSema(f->done); /* um pedido em andamento termina antes: a rede desiste sozinha em 5 s */
        TerminateThread(f->tid);
        DeleteThread(f->tid);
    }
    if (f->smb) smb_manager_stream_close(f->smb);
    if (f->fd >= 0) {
        if (f->sio2) sio2_lock();
        close(f->fd);
        if (f->sio2) sio2_unlock();
    }
    if (f->mtx >= 0) DeleteSema(f->mtx);
    if (f->has_data >= 0) DeleteSema(f->has_data);
    if (f->has_room >= 0) DeleteSema(f->has_room);
    if (f->done >= 0) DeleteSema(f->done);
    free(f->stack);
    free(f->data);
    free(f);
}

long hms_file_size(const HmsFile *f) { return f ? (long)f->size : 0; }
long hms_file_tell(const HmsFile *f) { return f ? (long)f->pos : -1; }
int  hms_file_failed(const HmsFile *f) { return f && f->err; }

int hms_file_ready(const HmsFile *f)
{
    return !f || f->ended || f->count >= SLOT_READY;
}

size_t hms_file_read(HmsFile *f, void *dst, size_t len)
{
    size_t got = 0;
    unsigned char *p;
    while (f && got < len) {
        int n = locate(f, &p);
        if (n <= 0) break;
        if ((size_t)n > len - got) n = (int)(len - got);
        memcpy((unsigned char *)dst + got, p, (size_t)n);
        f->pos += n;
        got += (size_t)n;
    }
    return got;
}

int hms_file_getc(HmsFile *f)
{
    unsigned char c;
    return hms_file_read(f, &c, 1) == 1 ? c : EOF;
}

int hms_file_seek(HmsFile *f, long offset, int whence)
{
    if (!f) return -1;
    int64_t to = offset;
    if (whence == SEEK_CUR) to += f->pos;
    else if (whence == SEEK_END) to += f->size;
    if (to < 0) return -1;
    f->pos = to; /* depois do fim vale, como no fseek: o leitor de AVI conta com isso para parar */
    return 0;
}
