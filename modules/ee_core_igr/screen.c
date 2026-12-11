/*
 * Tela de texto da volta ao HUB pelos seis botoes (restart.c).
 *
 * Cada passo da volta ganha uma linha, com o tempo do passo correndo ao lado. Se o console parar, uma foto da tela diz
 * em que passo: tempo parado e trava, tempo andando e espera. Se nem o reinicio a forca funcionar, a tela mostra os
 * numeros que o HUB escreveria no launcher.log (src/games/igr_report.h) e o PS2 desliga sozinho depois de um minuto.
 *
 * Tudo vai direto para o GS, sem o IOP. Todas as funcoes rodam em modo kernel, com as interrupcoes desligadas.
 */
#include "hub.h"

#define D_CTRL REG(0x1000E000)
#define D_STAT REG(0x1000E010)
#define D2_CHCR REG(0x1000A000) /* canal do GIF */
#define D2_MADR REG(0x1000A010)
#define D2_QWC REG(0x1000A020)
#define GS_PMODE REG64(0x12000000)
#define PMODE_TEXT 0xFFA5 /* so o circuito 1, sem a cor de fundo */

/* Comando 0x0F do CDVD, o mesmo do sceCdPowerOff do cdvdman. O NULD o manda do EE (igr.c, power_off) e mediu que
 * desliga o console (ref_nuld/docs/phase12-results.md). */
#define CDVD_SCMD (*(volatile u8 *)0xBF402016)
#define CDVD_SSTAT (*(volatile u8 *)0xBF402017)
#define CDVD_SOUT (*(volatile u8 *)0xBF402018)
#define OFF_SECONDS 60

#define COLS 80
#define ROWS 28
#define CELL_W 8
#define CELL_H 16
#define TIME_COL 42
#define PACKET 0x01F00000 /* memoria do jogo ja encerrado, longe da copia da memoria do IOP (restart.c) */
#define PIXELS ((volatile u16 *)(0xA0000000 + PACKET + 6 * 16))
#define BAND_QWC (COLS * CELL_W * CELL_H * 2 / 16)

/* 5 x 7 pontos, uma linha por byte: 0 a 9, A a Z e depois os sinais de SIGNS */
static const u8 font[][7] = {
    {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}, {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}, {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}, /* 0 1 2 */
    {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E}, {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}, {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}, /* 3 4 5 */
    {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}, {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}, {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}, /* 6 7 8 */
    {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}, {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}, {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E}, /* 9 A B */
    {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}, {0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C}, {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}, /* C D E */
    {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10}, {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F}, {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}, /* F G H */
    {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}, {0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C}, {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11}, /* I J K */
    {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F}, {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}, {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11}, /* L M N */
    {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}, {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}, {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D}, /* O P Q */
    {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11}, {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}, {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}, /* R S T */
    {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}, {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04}, {0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11}, /* U V W */
    {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11}, {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04}, {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F}, /* X Y Z */
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F}, {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C}, {0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00}, /* _ . : */
    {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00}, {0x00, 0x00, 0x00, 0x00, 0x0C, 0x04, 0x08}, /* - , */
};
static const char SIGNS[] = "_.:-,";

static char s_line[COLS];
static int s_x, s_row, s_step, s_live, s_digits;
static const char *s_name, *s_res;
static u32 s_t, s_ms, s_drawn, s_val;

static void put(char c)
{
    if (s_x < COLS - 1)
        s_line[s_x++] = c;
}

static void textn(const char *s, int max)
{
    while (*s && max-- > 0)
        put(*s++);
}

static void text(const char *s)
{
    textn(s, COLS);
}

static void hex(u32 v, int digits)
{
    while (digits--) {
        u32 d = (v >> (digits * 4)) & 15;
        put(d < 10 ? '0' + d : 'A' + d - 10);
    }
}

static void dec(u32 v)
{
    char d[10];
    int n = 0;
    do
        d[n++] = '0' + v % 10;
    while ((v /= 10) && n < 10);
    while (n)
        put(d[--n]);
}

static void field(const char *name, u32 v)
{
    put(' ');
    text(name);
    put(' ');
    hex(v, 8);
}

static void field_dec(const char *name, u32 v)
{
    put(' ');
    text(name);
    put(' ');
    dec(v);
}

static int glyph(char c)
{
    int i;
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'z')
        c -= 'a' - 'A';
    if (c >= 'A' && c <= 'Z')
        return c - 'A' + 10;
    for (i = 0; SIGNS[i]; i++)
        if (c == SIGNS[i])
            return 36 + i;
    return -1;
}

/* Desenha a linha montada na linha row da tela e comeca outra */
static void draw(int row)
{
    volatile u64 *p = (volatile u64 *)(0xA0000000 + PACKET);
    int x, y, i;

    if (row < 0 || row >= ROWS) {
        s_x = 0;
        return;
    }
    for (i = 0; i < COLS * CELL_W * CELL_H; i++)
        PIXELS[i] = 0;
    for (i = 0; i < s_x; i++) {
        int g = glyph(s_line[i]);
        for (y = 0; g >= 0 && y < 14; y++)
            for (x = 0; x < 5; x++)
                if (font[g][y / 2] & (16 >> x))
                    PIXELS[(y + 1) * COLS * CELL_W + (i + 1) * CELL_W + x] = 0x7FFF;
    }
    p[0] = 4 | 1ULL << 60; /* GIFtag: 4 registradores */
    p[1] = 0xE;
    p[2] = 10ULL << 48 | 2ULL << 56; /* BITBLTBUF: 640 pontos, PSMCT16 */
    p[3] = 0x50;
    p[4] = (u64)(row * CELL_H) << 48; /* TRXPOS */
    p[5] = 0x51;
    p[6] = (COLS * CELL_W) | (u64)CELL_H << 32; /* TRXREG */
    p[7] = 0x52;
    p[8] = 0; /* TRXDIR */
    p[9] = 0x53;
    p[10] = BAND_QWC | 1 << 15 | 2ULL << 58; /* GIFtag: imagem */
    p[11] = 0;
    D2_MADR = PACKET;
    D2_QWC = 6 + BAND_QWC;
    D2_CHCR = 0x101;
    for (i = 0; i < 1000000 && (D2_CHCR & 0x100); i++)
        ;
    D_STAT = 1 << 2; /* fim da transferencia ja visto: a rotina do jogo para este canal nao pode rodar */
    s_x = 0;
}

static void run_clock(void)
{
    u32 d = (ticks() - s_t) / TICKS_MS;
    s_t += d * TICKS_MS;
    s_ms += d;
}

/* " 3 PEDE O REINICIO DO IOP                0.0 S  ENVIADO": nome ate 33 letras, resultado ate 22 */
static void step_line(void)
{
    put(' ');
    dec(s_step);
    put(' ');
    text(s_name);
    while (s_x < TIME_COL)
        put(' ');
    dec(s_ms / 1000);
    put('.');
    dec(s_ms / 100 % 10);
    text(" S");
    if (s_res) {
        text("  ");
        text(s_res);
        if (s_digits) {
            put(' ');
            if (s_digits > 0)
                hex(s_val, s_digits);
            else
                dec(s_val);
        }
    }
    s_drawn = s_ms;
    draw(s_row);
}

void scr_open(void)
{
    int pal = *(volatile char *)0xBFC7FF56 == 'E'; /* regiao, na versao da ROM */
    int i;

    REG64(0x12001000) = 0x200; /* GS_CSR: reinicia o GS */
    __asm__ volatile("li $4, 1\n move $5, %0\n li $6, 0\n li $3, 2\n syscall\n nop" ::"r"(pal ? 3 : 2)
                     : "$2", "$3", "$4", "$5", "$6", "$7", "$8", "$9", "$10", "$11", "$12", "$13", "$14", "$15", "$24",
                       "$25", "memory"); /* SetGsCrt: 480i ou 576i */
    ints_off();
    ee_kmode_enter(); /* a chamada volta em modo usuario */
    REG64(0x12000070) = 10 << 9 | 2 << 15;                                                             /* DISPFB1 */
    REG64(0x12000080) = (pal ? 656 : 636) | (pal ? 72 : 50) << 12 | 3 << 23 | 2559ULL << 32 | 447ULL << 44; /* DISPLAY1 */
    REG64(0x120000E0) = 0;                                                                             /* BGCOLOR */
    D_CTRL |= 1;
    for (i = 0; i < ROWS; i++) /* apaga o que sobrou do jogo */
        draw(i);
    text(" PS2 HUB  SAINDO DO JOGO  VOLTA R3");
    draw(0);
    text(" SE A TELA PARAR, TIRE UMA FOTO. O TEMPO DE CADA PASSO CORRE AO LADO DELE");
    draw(1);
    s_row = 2;
    s_t = ticks();
    GS_PMODE = PMODE_TEXT;
}

void scr_show(void)
{
    GS_PMODE = PMODE_TEXT;
}

void scr_step(const char *name)
{
    run_clock();
    if (s_live)
        step_line(); /* tempo final do passo anterior */
    s_row++;
    s_step++;
    s_name = name;
    s_res = 0;
    s_ms = 0;
    s_live = 1;
    step_line();
}

void scr_set(const char *res, u32 v, int digits)
{
    run_clock();
    s_res = res;
    s_val = v;
    s_digits = digits;
    step_line();
}

void scr_count(u32 v)
{
    s_val = v;
    scr_tick();
}

void scr_tick(void)
{
    run_clock();
    if (s_live && s_ms - s_drawn >= 100)
        step_line();
}

static void wait_ms(u32 ms)
{
    u32 t = ticks();
    while (ticks() - t < ms * TICKS_MS)
        ;
}

static void power_off(void)
{
    u32 t = ticks(), i;
    while ((CDVD_SSTAT & 0x80) && ticks() - t < 500 * TICKS_MS) /* o IOP pode ter parado no meio de um comando */
        ;
    for (i = 0; i < 16 && !(CDVD_SSTAT & 0x40); i++) /* resposta de um comando anterior que ninguem leu */
        (void)CDVD_SOUT;
    CDVD_SCMD = 0x0F; /* sem parametro, como o NULD: um byte a mais faz o comando ser recusado */
}

void ps2hub_failure_screen(const IgrReport *r)
{
    u32 i, k;

    for (i = 0; i < ROWS; i++)
        draw(i);
    text(" PS2 HUB  O CONSOLE NAO REINICIOU AO SAIR DO JOGO  VOLTA R3");
    draw(0);
    field("COMO", r->how);
    field_dec("ANTES", r->pre_ms);
    field_dec("NORMAL", r->normal_ms);
    field_dec("FORCA", r->forced_ms);
    field_dec("COPIA KB", r->copy_kb);
    field_dec("MS", r->copy_ms);
    draw(3);
    field("USB", r->usb_control);
    field("QUADRO", r->usb_frame[0]);
    field("E", r->usb_frame[1]);
    draw(4);
    field("SM", r->smflag);
    field("MS", r->msflag);
    field("S0", r->sif0_chcr);
    field("S1", r->sif1_chcr);
    field("QW", r->sif1_qwc);
    draw(5);
    field("SR", r->sr);
    field("CA", r->cause);
    field("PILHA", r->stack_addr);
    draw(6);
    text(" PC");
    for (i = 0; i < IGR_REPORT_PCS; i++) {
        put(' ');
        hex(r->pc[i], 8);
    }
    draw(7);
    for (i = 0; i < IGR_REPORT_STACK; i += 8) {
        for (k = 0; k < 8; k++) {
            put(' ');
            hex(r->stack[i + k], 8);
        }
        draw(8 + i / 8);
    }
    for (i = 0; i < IGR_REPORT_MODULES; i += 4) {
        for (k = i; k < i + 4 && k < r->modules; k++) {
            s_x = (k - i) * 19;
            put(' ');
            hex(r->module[k].text, 6);
            put(' ');
            textn(r->module[k].name, 11);
            while (s_x < (int)(k - i + 1) * 19)
                put(' ');
        }
        draw(15 + i / 4);
    }
    GS_PMODE = PMODE_TEXT;
    for (i = OFF_SECONDS; i > 0; i--) {
        text(" TIRE UMA FOTO DESTA TELA. O PS2 DESLIGA SOZINHO EM ");
        dec(i);
        text(" S");
        draw(1);
        wait_ms(1000);
    }
    text(" DESLIGANDO O PS2");
    draw(1);
    power_off();
    wait_ms(5000);
    text(" O PS2 NAO DESLIGOU SOZINHO: DESLIGUE PELO BOTAO");
    draw(1);
    for (;;)
        ;
}
