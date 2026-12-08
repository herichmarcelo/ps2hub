#include "media/hms_avi.h"
#include "util/log.h"

#include "SMS.h"
#include "SMS_Codec.h"
#include "SMS_Config.h"
#include "SMS_Container.h"
#include "SMS_ContainerAVI.h"
#include "SMS_DXSB.h"
#include "SMS_FileContext.h"
#include "SMS_FourCC.h"
#include "SMS_GUI.h"
#include "SMS_GUIClock.h"
#include "SMS_IPU.h"
#include "SMS_Locale.h"
#include "SMS_MPEG4.h"
#include "SMS_MSMPEG4.h"
#include "SMS_RingBuffer.h"
#include "SMS_VideoBuffer.h"

#include <audsrv.h>
#include <dma.h>
#include <kernel.h>
#include <mad.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ─── Stubs e Contextos Minimos exigidos pelos modulos SMS ─────────────────── */

SMSConfig g_Config;
IPUContext g_IPUCtx;

SMString g_SMString[260];
char g_pAVIStr[] __attribute__((aligned(1), section(".data"))) = "AVI";
unsigned char g_SynthBufMem[8192] __attribute__((aligned(64)));
void *g_pSynthBuffer = g_SynthBufMem;
unsigned char *g_pSPRTop = (unsigned char *)0x70000000;

int64_t SMS_Rescale(int64_t a, int64_t b, int64_t c) {
    return c ? (a * b) / c : 0;
}

void *SMS_Realloc(void *apPtr, unsigned int *apCurSize, unsigned int aNewSize) {
    void *p = realloc(apPtr, aNewSize);
    if (p && apCurSize) *apCurSize = aNewSize;
    return p;
}

void File_Skip(FileContext *apFileCtx, unsigned int aLen) {
    if (!apFileCtx || aLen == 0) return;
    unsigned int avail = (unsigned int)(apFileCtx->m_pEnd - apFileCtx->m_pPos);
    if (aLen <= avail) {
        apFileCtx->m_pPos += aLen;
        apFileCtx->m_CurPos += aLen;
    } else {
        apFileCtx->Seek(apFileCtx, apFileCtx->m_CurPos + aLen);
    }
}

void SMSContainer_SetPTSInfo(SMS_Stream *apStm, int aPTSNum, int aPTSDen) {
    apStm->m_TimeBase.m_Num = aPTSNum;
    apStm->m_TimeBase.m_Den = aPTSDen;
}

void SMSContainer_CalcPktFields(SMS_Stream *apStm, SMS_AVPacket *apPkt) {
    int lNum, lDen;
    SMS_CodecContext *lpCodecCtx = apStm->m_pCodec;
    if (lpCodecCtx->m_Type == SMS_CodecTypeVideo) {
        lNum = lpCodecCtx->m_FrameRateBase;
        lDen = lpCodecCtx->m_FrameRate;
    } else if (lpCodecCtx->m_Type == SMS_CodecTypeAudio) {
        lNum = (lpCodecCtx->m_FrameSize <= 1 && lpCodecCtx->m_BitRate > 0)
                   ? (apPkt->m_Size * 8 * lpCodecCtx->m_SampleRate) / lpCodecCtx->m_BitRate
                   : lpCodecCtx->m_FrameSize;
        lDen = lpCodecCtx->m_SampleRate;
    } else {
        return;
    }
    if (lDen && lNum && apStm->m_TimeBase.m_Num) {
        apPkt->m_Duration = (int)SMS_Rescale(
            1, (int64_t)lNum * (int64_t)apStm->m_TimeBase.m_Den,
            (int64_t)lDen * (int64_t)apStm->m_TimeBase.m_Num);
    }
    if (apPkt->m_PTS == SMS_NOPTS_VALUE) {
        if (apPkt->m_DTS == SMS_NOPTS_VALUE) {
            apPkt->m_PTS = apStm->m_CurDTS;
            apPkt->m_DTS = apStm->m_CurDTS;
        } else {
            apStm->m_CurDTS = apPkt->m_DTS;
            apPkt->m_PTS = apPkt->m_DTS;
        }
    } else {
        apStm->m_CurDTS = apPkt->m_PTS;
        apPkt->m_DTS = apPkt->m_PTS;
    }
    apStm->m_CurDTS += apPkt->m_Duration;
    if (apPkt->m_PTS != SMS_NOPTS_VALUE)
        apPkt->m_PTS = SMS_Rescale(apPkt->m_PTS, SMS_TIME_BASE * (int64_t)apStm->m_TimeBase.m_Num, apStm->m_TimeBase.m_Den);
    if (apPkt->m_DTS != SMS_NOPTS_VALUE)
        apPkt->m_DTS = SMS_Rescale(apPkt->m_DTS, SMS_TIME_BASE * (int64_t)apStm->m_TimeBase.m_Num, apStm->m_TimeBase.m_Den);
    apPkt->m_Duration = (int)SMS_Rescale(apPkt->m_Duration, SMS_TIME_BASE * (int64_t)apStm->m_TimeBase.m_Num, apStm->m_TimeBase.m_Den);
}

void SMSContainer_GetWAVHeader(FileContext *apFileCtx, SMS_CodecContext *apCodecCtx, int aSize) {
    int lID = File_GetUShort(apFileCtx);
    apCodecCtx->m_Type = SMS_CodecTypeAudio;
    apCodecCtx->m_Tag = lID;
    apCodecCtx->m_Channels = File_GetUShort(apFileCtx);
    apCodecCtx->m_SampleRate = File_GetUInt(apFileCtx);
    apCodecCtx->m_BitRate = File_GetUInt(apFileCtx) * 8;
    apCodecCtx->m_BlockAlign = File_GetUShort(apFileCtx);
    apCodecCtx->m_BitsPerSample = (aSize == 14) ? 8 : File_GetUShort(apFileCtx);
    apCodecCtx->m_ID = SMS_CodecGetID(SMS_CodecTypeAudio, lID);
    if (aSize > 16) {
        int lLen = File_GetUShort(apFileCtx);
        if (lLen > 0) {
            if (lLen > aSize - 18) lLen = aSize - 18;
            apCodecCtx->m_pUserData = malloc((lLen + 15) & ~15);
            apFileCtx->Read(apFileCtx, apCodecCtx->m_pUserData, lLen);
            apCodecCtx->m_UserDataLen = lLen;
        }
        if (aSize - lLen - 18 > 0) apFileCtx->Seek(apFileCtx, apFileCtx->m_CurPos + aSize - lLen - 18);
    }
}

void GUI_Progress(char *apStr, int aPos, int afForce) {
    (void)apStr; (void)aPos; (void)afForce;
}
void GUI_Status(char *apStr) { (void)apStr; }
void GUI_UpdateStatus(void) {}
void SMS_GUIClockSuspend(void) {}
void SMS_GUIClockResume(void) {}

int SMS_DXSB_Decode(SMS_AVPacket *apPkt, SMS_RingBuffer *apOut) {
    (void)apPkt; (void)apOut;
    return 0;
}

static SMS_AVPacket *hms_alloc_pkt(SMS_RingBuffer *apRB, int aSize) {
    static SMS_AVPacket s_EmptyPacket;
    SMS_AVPacket *lpPkt = aSize ? (SMS_AVPacket *)SMS_RingBufferAlloc(apRB, aSize + 64) : &s_EmptyPacket;
    if (lpPkt) {
        lpPkt->m_PTS      = SMS_NOPTS_VALUE;
        lpPkt->m_DTS      = SMS_NOPTS_VALUE;
        lpPkt->m_StmIdx   = 0;
        lpPkt->m_Flags    = 0;
        lpPkt->m_Duration = 0;
        lpPkt->m_pData    = ((unsigned char *)lpPkt) + 64;
        lpPkt->m_Size     = aSize;
    }
    return lpPkt;
}

static void hms_container_destroy(SMS_Container *apCont, int afAll) {
    (void)afAll;
    if (!apCont) return;
    for (uint32_t i = 0; i < apCont->m_nStm; i++) {
        SMS_Stream *s = apCont->m_pStm[i];
        if (!s) continue;
        if (s->Destroy) s->Destroy(s);
        if (s->m_pPktBuf) SMS_RingBufferDestroy(s->m_pPktBuf);
        if (s->m_pCodec) SMS_CodecDestroy(s->m_pCodec);
        free(s);
    }
    if (apCont->m_pCtx) free(apCont->m_pCtx);
    free(apCont);
}

static const struct { SMS_CodecID id; uint32_t tag; } s_vtags[] = {
    { SMS_CodecID_MPEG4,     SMS_MKTAG('D','I','V','X') },
    { SMS_CodecID_MPEG4,     SMS_MKTAG('D','X','5','0') },
    { SMS_CodecID_MPEG4,     SMS_MKTAG('X','V','I','D') },
    { SMS_CodecID_MPEG4,     SMS_MKTAG('M','P','4','S') },
    { SMS_CodecID_MPEG4,     SMS_MKTAG('M','4','S','2') },
    { SMS_CodecID_MPEG4,     SMS_MKTAG('\4','\0','\0','\0') },
    { SMS_CodecID_MPEG4,     SMS_MKTAG('D','I','V','1') },
    { SMS_CodecID_MPEG4,     SMS_MKTAG('B','L','Z','0') },
    { SMS_CodecID_MPEG4,     SMS_MKTAG('m','p','4','v') },
    { SMS_CodecID_MPEG4,     SMS_MKTAG('U','M','P','4') },
    { SMS_CodecID_MPEG4,     SMS_MKTAG('F','M','P','4') },
    { SMS_CodecID_MSMPEG4V3, SMS_MKTAG('D','I','V','3') },
    { SMS_CodecID_MSMPEG4V3, SMS_MKTAG('M','P','4','3') },
    { SMS_CodecID_MSMPEG4V3, SMS_MKTAG('M','P','G','3') },
    { SMS_CodecID_MSMPEG4V3, SMS_MKTAG('D','I','V','5') },
    { SMS_CodecID_MSMPEG4V3, SMS_MKTAG('D','I','V','6') },
    { SMS_CodecID_MSMPEG4V3, SMS_MKTAG('D','I','V','4') },
    { SMS_CodecID_MSMPEG4V3, SMS_MKTAG('A','P','4','1') },
    { SMS_CodecID_MSMPEG4V3, SMS_MKTAG('C','O','L','1') },
    { SMS_CodecID_MSMPEG4V3, SMS_MKTAG('C','O','L','0') },
    { SMS_CodecID_NULL,      0 }
};

SMS_CodecID SMS_CodecGetID(SMS_CodecType aType, uint32_t aTag) {
    if (aType == SMS_CodecTypeVideo) {
        for (int i = 0; s_vtags[i].id != SMS_CodecID_NULL; i++) {
            if (s_vtags[i].tag == aTag) return s_vtags[i].id;
        }
        return SMS_CodecID_NULL;
    }
    if (aType == SMS_CodecTypeAudio) {
        if (aTag == 0x55) return SMS_CodecID_MP3;
        if (aTag == 0x50) return SMS_CodecID_MP2;
        if (aTag == 0x01) return SMS_CodecID_PCM16LE;
        if (aTag == 0x2000) return SMS_CodecID_AC3;
    }
    return SMS_CodecID_NULL;
}

int SMS_CodecOpen(SMS_CodecContext *apCtx) {
    if (!apCtx) return 0;

    switch (apCtx->m_ID) {
        case SMS_CodecID_MPEG4:     SMS_Codec_MPEG4_Open(apCtx); break;
        case SMS_CodecID_MSMPEG4V3: SMS_Codec_MSMPEG4_Open(apCtx); break;
        default: return 0;
    }
    if (!apCtx->m_pCodec) return 0;
    if (apCtx->m_pCodec->Init && !apCtx->m_pCodec->Init(apCtx)) {
        return 0;
    }
    return 1;
}

void SMS_CodecClose(SMS_CodecContext *apCtx) {
    if (!apCtx) return;
    if (apCtx->HWCtl && apCtx->m_pHWData) apCtx->HWCtl(apCtx, SMS_HWC_Destroy);
    if (apCtx->m_pUserData) {
        free(apCtx->m_pUserData);
        apCtx->m_pUserData = NULL;
    }
}

void SMS_CodecDestroy(SMS_CodecContext *apCtx) {
    if (!apCtx) return;
    if (apCtx->m_pCodec) {
        if (apCtx->m_pCodec->Destroy) apCtx->m_pCodec->Destroy(apCtx);
        free(apCtx->m_pCodec);
        apCtx->m_pCodec = NULL;
    }
    SMS_CodecClose(apCtx);
    free(apCtx);
}

void SMS_CodecGetBuffer(SMS_CodecContext *apCtx, SMS_Frame *apPic) {
    SMS_VideoBuffer *lpBuf = (SMS_VideoBuffer *)apCtx->m_pIntBuf;
    if (!lpBuf || !lpBuf->m_pFree) {
        apPic->m_pBuf = NULL;
        return;
    }
    apPic->m_pBuf = lpBuf->m_pFree;
    lpBuf->m_pFree = lpBuf->m_pFree->m_pNext;
}

void SMS_CodecReleaseBuffer(SMS_CodecContext *apCtx, SMS_Frame *apPic) {
    SMS_VideoBuffer *lpBuf = (SMS_VideoBuffer *)apCtx->m_pIntBuf;
    if (!lpBuf || !apPic->m_pBuf) return;
    apPic->m_pBuf->m_pNext = lpBuf->m_pFree;
    lpBuf->m_pFree = apPic->m_pBuf;
    apPic->m_pBuf = NULL;
}

/* ─── FileContext Adapter sobre HmsAviIo ──────────────────────────────────── */

#define HMS_FC_BUFSIZE (64 * 1024)

static int fc_fill(FileContext *fc) {
    HmsAviIo *io = (HmsAviIo *)fc->m_pData;
    fc->m_Pos = fc->m_CurPos;
    size_t rd = io->read(fc->m_pBuff[0], 1, fc->m_BufSize, io->ctx);
    fc->m_pPos = fc->m_pBuff[0];
    fc->m_pEnd = fc->m_pBuff[0] + rd;
    fc->m_CurBufSize = (unsigned int)rd;
    return (int)rd;
}

static int fc_seek(FileContext *fc, unsigned int pos) {
    /* Se o destino ja esta dentro do buffer atual em RAM, reposiciona sem I/O de rede */
    if (pos >= fc->m_Pos && pos < fc->m_Pos + fc->m_CurBufSize) {
        fc->m_pPos = fc->m_pBuff[0] + (pos - fc->m_Pos);
        fc->m_CurPos = pos;
        return 1;
    }
    HmsAviIo *io = (HmsAviIo *)fc->m_pData;
    if (io->seek(io->ctx, (long)pos, SEEK_SET) != 0) return 0;
    fc->m_Pos = pos;
    fc->m_CurPos = pos;
    fc->m_pPos = fc->m_pBuff[0];
    fc->m_pEnd = fc->m_pBuff[0];
    fc->m_CurBufSize = 0;
    fc_fill(fc);
    return 1;
}

static int fc_read(FileContext *fc, void *dst, unsigned int len) {
    unsigned char *out = (unsigned char *)dst;
    unsigned int total = 0;
    while (total < len) {
        if (fc->m_pPos >= fc->m_pEnd) {
            if (fc_fill(fc) <= 0) break;
        }
        unsigned int avail = (unsigned int)(fc->m_pEnd - fc->m_pPos);
        unsigned int take = (len - total) < avail ? (len - total) : avail;
        memcpy(out + total, fc->m_pPos, take);
        fc->m_pPos += take;
        fc->m_CurPos += take;
        total += take;
    }
    return (int)total;
}

static int fc_stream(FileContext *fc, unsigned int pos, unsigned int bufsize) {
    (void)bufsize;
    if (pos != fc->m_CurPos) return fc_seek(fc, pos);
    return 1;
}

static void fc_destroy(FileContext *fc) {
    if (!fc) return;
    if (fc->m_pBuff[0]) free(fc->m_pBuff[0]);
    free(fc);
}

static FileContext *create_file_context(HmsAviIo *io) {
    FileContext *fc = (FileContext *)calloc(1, sizeof(FileContext));
    if (!fc) return NULL;
    fc->m_pBuff[0] = (unsigned char *)memalign(64, HMS_FC_BUFSIZE);
    if (!fc->m_pBuff[0]) {
        free(fc);
        return NULL;
    }
    fc->m_Size = (unsigned int)io->size;
    fc->m_BufSize = HMS_FC_BUFSIZE;
    fc->m_pPos = fc->m_pBuff[0];
    fc->m_pEnd = fc->m_pBuff[0];
    fc->m_pData = io;
    fc->Read = fc_read;
    fc->Seek = fc_seek;
    fc->Fill = fc_fill;
    fc->Stream = fc_stream;
    fc->Destroy = fc_destroy;
    return fc;
}

/* ─── Player AVI Completo (Video MPEG4/XviD + Audio MP3/PCM) ───────────────── */

struct HmsAviPlayer {
    HmsAviIo         io;
    FileContext     *fc;
    SMS_Container   *cont;
    int              vid_idx;
    int              aud_idx;
    SMS_RingBuffer  *v_out_rb;
    void            *v_out_mem;
    void            *pkt_mem[SMS_MAX_STREAMS];
    SMS_FrameBuffer *cur_frm;
    int              w, h, mb_w, mb_h;
    float            fps;
    float            accum_sec;
    int              total_sec;
    int              elapsed_sec;
    int              eof;
    int              paused;

    /* Audio MP3 (libmad) ou PCM */
    int              aud_rate;
    int              aud_ch;
    int              aud_configured;
    struct mad_stream mad_s;
    struct mad_frame  mad_f;
    struct mad_synth  mad_y;
    int              mad_inited;
    unsigned char   *aud_inbuf;
    size_t           aud_rem;
};

static inline short avi_mad_s16(mad_fixed_t sample) {
    sample += (1L << (MAD_F_FRACBITS - 16));
    if (sample >= MAD_F_ONE) sample = MAD_F_ONE - 1;
    else if (sample < -MAD_F_ONE) sample = -MAD_F_ONE;
    return (short)(sample >> (MAD_F_FRACBITS + 1 - 16));
}

HmsAviPlayer *hms_avi_open(const HmsAviIo *io, char *err_buf, size_t err_len) {
    if (!io) return NULL;
    HmsAviPlayer *p = (HmsAviPlayer *)calloc(1, sizeof(HmsAviPlayer));
    if (!p) return NULL;
    p->io = *io;
    p->vid_idx = -1;
    p->aud_idx = -1;

    p->fc = create_file_context(&p->io);
    if (!p->fc) {
        free(p);
        return NULL;
    }

    p->cont = (SMS_Container *)calloc(1, sizeof(SMS_Container));
    if (!p->cont) {
        p->fc->Destroy(p->fc);
        free(p);
        return NULL;
    }
    p->cont->m_pFileCtx = p->fc;
    p->cont->AllocPacket = hms_alloc_pkt;
    p->cont->Destroy = hms_container_destroy;

    log_info("HMS AVI: Abrindo container (size=%ld)...", p->io.size);
    if (!SMS_GetContainerAVI(p->cont)) {
        log_error("HMS AVI: SMS_GetContainerAVI falhou");
        if (err_buf) snprintf(err_buf, err_len, "Cabecalho AVI invalido");
        hms_avi_close(p);
        return NULL;
    }
    log_info("HMS AVI: Container aberto (streams=%u, dur=%lld ms)",
             (unsigned)p->cont->m_nStm, (long long)p->cont->m_Duration);

    for (uint32_t i = 0; i < p->cont->m_nStm; i++) {
        SMS_Stream *s = p->cont->m_pStm[i];
        if (!s || !s->m_pCodec) continue;
        p->pkt_mem[i] = memalign(64, 256 * 1024);
        s->m_pPktBuf = p->pkt_mem[i] ? SMS_RingBufferInit(p->pkt_mem[i], 256 * 1024) : NULL;
        if (s->m_pCodec->m_Type == SMS_CodecTypeVideo && p->vid_idx < 0) {
            p->vid_idx = (int)i;
        } else if (s->m_pCodec->m_Type == SMS_CodecTypeAudio && p->aud_idx < 0) {
            p->aud_idx = (int)i;
        }
    }

    if (p->vid_idx < 0) {
        if (err_buf) snprintf(err_buf, err_len, "AVI sem stream de video");
        hms_avi_close(p);
        return NULL;
    }

    SMS_Stream *vs = p->cont->m_pStm[p->vid_idx];
    SMS_CodecContext *vc = vs->m_pCodec;
    p->w = vc->m_Width;
    p->h = vc->m_Height;
    p->mb_w = (p->w + 15) & ~15;
    p->mb_h = (p->h + 15) & ~15;

    if (vc->m_FrameRateBase > 0 && vc->m_FrameRate > 0) {
        p->fps = (float)vc->m_FrameRate / (float)vc->m_FrameRateBase;
    } else {
        p->fps = 24.0f;
    }
    if (p->fps < 5.0f || p->fps > 60.0f) p->fps = 24.0f;
    p->total_sec = (int)(p->cont->m_Duration / 1000);

    g_pSPRTop = (unsigned char *)0x70000000;
    g_IPUCtx.m_PixFmt = GSPixelFormat_PSMCT32;
    g_IPUCtx.m_TexFmt = GSPixelFormat_PSMCT32;
    dma_channel_initialize(DMA_CHANNEL_fromIPU, NULL, 0);
    dma_channel_initialize(DMA_CHANNEL_toIPU, NULL, 0);

    p->v_out_mem = memalign(64, 4096);
    p->v_out_rb = p->v_out_mem ? SMS_RingBufferInit(p->v_out_mem, 4096) : NULL;
    if (!p->v_out_rb) {
        if (err_buf) snprintf(err_buf, err_len, "Sem memoria para ringbuffer de video");
        hms_avi_close(p);
        return NULL;
    }

    log_info("HMS AVI: Video %dx%d fps=%.2f codec=%d", p->w, p->h, p->fps, (int)vc->m_ID);
    if (!SMS_CodecOpen(vc)) {
        log_error("HMS AVI: SMS_CodecOpen falhou");
        if (err_buf) snprintf(err_buf, err_len, "Codec de video AVI nao suportado");
        hms_avi_close(p);
        return NULL;
    }
    if (vc->HWCtl) {
        log_info("HMS AVI: Chamando HWCtl(SMS_HWC_Init)...");
        vc->HWCtl(vc, SMS_HWC_Init);
        log_info("HMS AVI: HWCtl(SMS_HWC_Init) concluido");
    }

    if (p->aud_idx >= 0) {
        SMS_CodecContext *ac = p->cont->m_pStm[p->aud_idx]->m_pCodec;
        p->aud_rate = ac->m_SampleRate > 0 ? ac->m_SampleRate : 44100;
        p->aud_ch = ac->m_Channels > 0 ? ac->m_Channels : 2;
        if (ac->m_ID == SMS_CodecID_MP3 || ac->m_ID == SMS_CodecID_MP2) {
            p->aud_inbuf = (unsigned char *)memalign(64, 32768 + MAD_BUFFER_GUARD);
            mad_stream_init(&p->mad_s);
            mad_frame_init(&p->mad_f);
            mad_synth_init(&p->mad_y);
            p->mad_inited = 1;
        }
    }

    return p;
}

void hms_avi_close(HmsAviPlayer *p) {
    if (!p) return;
    if (p->cur_frm) {
        p->cur_frm->m_FrameType = -1;
        p->cur_frm = NULL;
    }
    SMS_CSCSync();
    SMS_CSCSuspend();

    if (p->mad_inited) {
        mad_synth_finish(&p->mad_y);
        mad_frame_finish(&p->mad_f);
        mad_stream_finish(&p->mad_s);
    }
    if (p->aud_inbuf) free(p->aud_inbuf);
    if (p->v_out_rb) SMS_RingBufferDestroy(p->v_out_rb);
    if (p->v_out_mem) free(p->v_out_mem);
    if (p->cont) p->cont->Destroy(p->cont, 1);
    for (int i = 0; i < SMS_MAX_STREAMS; i++) {
        if (p->pkt_mem[i]) free(p->pkt_mem[i]);
    }
    if (p->fc) p->fc->Destroy(p->fc);
    free(p);
}

void hms_avi_get_info(HmsAviPlayer *p, int *w, int *h, int *mb_w, int *mb_h,
                      int *total_sec, int *sample_rate, int *channels) {
    if (!p) return;
    if (w) *w = p->w;
    if (h) *h = p->h;
    if (mb_w) *mb_w = p->mb_w;
    if (mb_h) *mb_h = p->mb_h;
    if (total_sec) *total_sec = p->total_sec;
    if (sample_rate) *sample_rate = p->aud_rate;
    if (channels) *channels = p->aud_ch;
}

void hms_avi_set_paused(HmsAviPlayer *p, int paused) {
    if (p) p->paused = paused;
}

int hms_avi_step_video(HmsAviPlayer *p, float dt, unsigned char **out_rgba, int *out_elapsed_sec) {
    if (!p || p->eof || p->paused) {
        if (out_rgba && p) *out_rgba = p->cur_frm ? (unsigned char *)p->cur_frm->m_pBase : NULL;
        return p && p->eof ? 0 : 1;
    }

    float frame_dt = 1.0f / p->fps;
    p->accum_sec += dt;
    if (p->accum_sec < frame_dt && p->cur_frm != NULL) {
        if (out_rgba) *out_rgba = (unsigned char *)p->cur_frm->m_pBase;
        return 1;
    }
    while (p->accum_sec >= frame_dt) p->accum_sec -= frame_dt;

    SMS_Stream *vs = p->cont->m_pStm[p->vid_idx];
    SMS_CodecContext *vc = vs->m_pCodec;

    int got_frame = 0;
    int max_tries = (p->cur_frm == NULL) ? 256 : 64;
    for (int tries = 0; tries < max_tries && !got_frame; tries++) {
        int stm_idx = 0;
        int sz = p->cont->ReadPacket(p->cont, &stm_idx);
        if (sz < 0) {
            p->eof = 1;
            return 0;
        }
        if (sz == 0) continue;

        if (stm_idx == p->vid_idx) {
            SMS_RingBufferPost(vs->m_pPktBuf);
            vc->m_pCodec->Decode(vc, p->v_out_rb, vs->m_pPktBuf);

            while (SMS_RingBufferCount(p->v_out_rb) > 0) {
                SMS_FrameBuffer **pfrm = (SMS_FrameBuffer **)SMS_RingBufferWait(p->v_out_rb);
                SMS_FrameBuffer *frm = *pfrm;
                SMS_RingBufferFree(p->v_out_rb, sizeof(SMS_FrameBuffer *));

                if (frm && frm->m_pBase) {
                    SMS_CSCSync();
                    if (p->cur_frm) {
                        p->cur_frm->m_FrameType = -1;
                    }
                    p->cur_frm = frm;
                    p->elapsed_sec = (int)(frm->m_StartPTS / 1000);
                    got_frame = 1;
                }
            }
        } else if (stm_idx == p->aud_idx && p->aud_idx >= 0) {
            SMS_Stream *as = p->cont->m_pStm[p->aud_idx];
            SMS_CodecContext *ac = as->m_pCodec;
            SMS_RingBufferPost(as->m_pPktBuf);
            while (SMS_RingBufferCount(as->m_pPktBuf) > 0) {
                SMS_AVPacket *apkt = (SMS_AVPacket *)SMS_RingBufferWait(as->m_pPktBuf);
                int pkt_sz = apkt->m_Size;
                if (ac->m_ID == SMS_CodecID_PCM16LE && pkt_sz > 0) {
                    if (!p->aud_configured) {
                        struct audsrv_fmt_t fmt = { .bits = 16, .freq = p->aud_rate, .channels = p->aud_ch };
                        if (audsrv_set_format(&fmt) == 0) {
                            audsrv_set_volume(MAX_VOLUME);
                            p->aud_configured = 1;
                        }
                    }
                    if (p->aud_configured) {
                        audsrv_play_audio((const char *)apkt->m_pData, pkt_sz);
                    }
                } else if (p->mad_inited && pkt_sz > 0 && p->aud_inbuf) {
                    int space = 32768 - (int)p->aud_rem;
                    int copy = pkt_sz < space ? pkt_sz : space;
                    if (copy > 0) {
                        memcpy(p->aud_inbuf + p->aud_rem, apkt->m_pData, (size_t)copy);
                        p->aud_rem += (size_t)copy;
                    }
                    mad_stream_buffer(&p->mad_s, p->aud_inbuf, p->aud_rem);
                    p->mad_s.error = MAD_ERROR_NONE;
                    while (mad_frame_decode(&p->mad_f, &p->mad_s) == 0) {
                        mad_synth_frame(&p->mad_y, &p->mad_f);
                        int rate = (int)p->mad_y.pcm.samplerate;
                        int ch = (int)p->mad_y.pcm.channels;
                        int n = (int)p->mad_y.pcm.length;
                        if (!p->aud_configured) {
                            struct audsrv_fmt_t fmt = { .bits = 16, .freq = rate, .channels = ch };
                            if (audsrv_set_format(&fmt) == 0) {
                                audsrv_set_volume(MAX_VOLUME);
                                p->aud_configured = 1;
                            }
                        }
                        if (p->aud_configured && n > 0) {
                            static short s_avi_pcm[1152 * 2];
                            int oi = 0;
                            for (int i = 0; i < n; i++) {
                                s_avi_pcm[oi++] = avi_mad_s16(p->mad_y.pcm.samples[0][i]);
                                if (ch == 2) s_avi_pcm[oi++] = avi_mad_s16(p->mad_y.pcm.samples[1][i]);
                            }
                            audsrv_play_audio((const char *)s_avi_pcm, n * ch * (int)sizeof(short));
                        }
                    }
                    if (p->mad_s.next_frame && p->mad_s.bufend > p->mad_s.next_frame) {
                        p->aud_rem = (size_t)(p->mad_s.bufend - p->mad_s.next_frame);
                        memmove(p->aud_inbuf, p->mad_s.next_frame, p->aud_rem);
                    } else {
                        p->aud_rem = 0;
                    }
                }
                SMS_RingBufferFree(as->m_pPktBuf, pkt_sz + 64);
            }
        }
    }

    if (out_rgba) *out_rgba = p->cur_frm ? (unsigned char *)p->cur_frm->m_pBase : NULL;
    if (out_elapsed_sec) *out_elapsed_sec = p->elapsed_sec;
    return 1;
}
