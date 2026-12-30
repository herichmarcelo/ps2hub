/* Controle de mentira no formato comum dos clones: [0] id, [1..4] eixos, [5] hat (baixo) + 4 botoes (alto), [6] 8 botoes,
 * [7] contador ou nada. O assistente entra inteiro, sem mudanca. */
#include WIZARD

typedef struct { int jitter, counter, flick; } pad_kind_t;
static pad_kind_t K;
static int have, tick, held = -1;

/* onde cada passo de s_steps mora: byte e bit; 100+ = eixo; hat = -1 */
static const struct { int at, bit; } WHERE[20] = {
    {5, 5}, {5, 6}, {5, 4}, {5, 7}, {6, 0}, {6, 1}, {6, 2}, {6, 3}, {6, 4}, {6, 5}, {6, 6}, {6, 7},
    {5, -1}, {5, -1}, {5, -1}, {5, -1}, {1, 100}, {2, 100}, {3, 100}, {4, 100}
};
static const int HAT[4] = {0, 4, 6, 2};

int usb_pad_mgr_get_raw(int port, pad_raw_report_t *r)
{
    static unsigned rnd = 1;
    memset(r, 0, sizeof(*r));
    if (port || !have)
        return 1;
    r->status = 0x0F; r->type = 4; r->vid = 0x20BC; r->pid = 0x5500; r->raw_len = 8; r->raw_seq = tick;
    uint8_t *b = r->data;
    b[0] = 1; b[5] = 0x0F;
    for (int i = 1; i < 5; i++) {
        rnd = rnd * 1103515245u + 12345u;
        b[i] = 128 + (K.jitter ? (int)((rnd >> 16) % (2 * K.jitter + 1)) - K.jitter : 0);
    }
    if (K.counter) b[7] = tick;
    if (K.flick) b[7] = tick & 1;
    if (held >= 0) {
        int at = WHERE[held].at, bit = WHERE[held].bit;
        if (bit == 100) b[at] = 255;
        else if (bit < 0) b[at] = (b[at] & 0xF0) | HAT[held - 12];
        else b[at] |= 1 << bit;
    }
    return 1;
}

static void run(int btn, int frames)
{
    for (held = btn; frames--; tick++)
        usb_pad_wizard_update(0.016f);
    held = -1;
}

/* wake: botao que acordou o controle (-1 nenhum), por wf quadros; again: aperta de novo depois */
static int caso(const char *nome, pad_kind_t k, int wake, int wf, int again)
{
    int ok = 0, first = -1;
    K = k; have = 0; tick = 0;
    usb_pad_wizard_open();
    run(-1, 30);
    have = 1;
    if (wake >= 0) run(wake, wf);
    if (again) { run(-1, 10); run(wake, 10); }
    for (int i = 0; i < 600 && s_wiz.state != WIZ_STATE_MAPPING; i++) run(-1, 1);
    int calib = tick;
    run(-1, 60);
    for (int s = 0; s < STEP_COUNT; s++) {
        int before = s_wiz.step;
        if (s_wiz.step == s && s_wiz.state == WIZ_STATE_MAPPING) {
            run(s, 20);
            run(-1, 60);
        }
        int bit = WHERE[s].bit;
        int good = s_wiz.done[s] && s_wiz.at[s] == WHERE[s].at &&
                   s_wiz.kind[s] == (bit == 100 ? 3 : bit < 0 ? 2 : 1) && (bit < 0 || bit == 100 || s_wiz.bit_of[s] == bit);
        if (good) ok++;
        else if (first < 0) first = s + 1;
    }
    int pass = ok == STEP_COUNT && s_wiz.state == WIZ_STATE_TEST_LIVE;
    printf("%s %-58s %2d/20 passos, calibrou em %.1f s", pass ? "ok   " : "FALHA", nome, ok, (calib - 30) / 60.0);
    if (!pass) printf(", parou no passo %d", first);
    printf("\n");
    return !pass;
}

int main(void)
{
    pad_kind_t n = {0, 0, 0}, j1 = {1, 0, 0}, j3 = {3, 0, 0}, c = {1, 1, 0}, f = {1, 0, 1};
    int bad = 0;
    bad += caso("sem apertar nada", n, -1, 0, 0);
    bad += caso("acordou com o X e soltou", n, 0, 12, 0);
    bad += caso("acordou com o quadrado e soltou", n, 2, 12, 0);
    bad += caso("acordou com START e soltou", n, 9, 12, 0);
    bad += caso("acordou com o direcional", n, 12, 12, 0);
    bad += caso("acordou com o analogico", n, 16, 12, 0);
    bad += caso("acordou segurando o X por 1 s", n, 0, 60, 0);
    bad += caso("acordou apertando o X duas vezes", n, 0, 10, 1);
    bad += caso("analogicos tremendo 1, acordou com X", j1, 0, 12, 0);
    bad += caso("analogicos tremendo 3, acordou com X", j3, 0, 12, 0);
    bad += caso("contador no relatorio, acordou com X", c, 0, 12, 0);
    bad += caso("um bit piscando sozinho, acordou com X", f, 0, 12, 0);
    bad += caso("solta o X bem na virada da janela", n, 0, 45, 0);
    printf("%d falha(s)\n", bad);
    return bad != 0;
}
