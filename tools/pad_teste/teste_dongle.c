/* Driver do HUB + mapeador do HUB com os relatorios reais do 20BC:5500. Faz os 20 passos e mostra o perfil gerado. */
#include WIZARD
void falso_liga(int trava); void falso_quadro(void); void falso_raw(int, uint8_t *); void falso_pad(const uint8_t *); void falso_fecha(void);
static const struct { uint8_t at, v; } T[20] = { /* na ordem de s_steps */
    {0, 0x01}, {0, 0x02}, {0, 0x08}, {0, 0x10}, {0, 0x40}, {0, 0x80}, {1, 0x01}, {1, 0x02}, {1, 0x04}, {1, 0x08}, {1, 0x20},
    {1, 0x40}, {2, 0}, {2, 4}, {2, 6}, {2, 2}, {3, 0xFF}, {4, 0xFF}, {5, 0xFF}, {6, 0xFF}};

int usb_pad_mgr_get_raw(int port, pad_raw_report_t *r)
{
    uint8_t o[72] = {0};
    falso_raw(port, o);
    r->status = o[0]; r->type = o[1]; r->vid = o[2] | o[3] << 8; r->pid = o[4] | o[5] << 8; r->raw_len = o[6]; r->raw_seq = o[7];
    memcpy(r->data, o + 8, 64);
    return 1;
}
static void run(int b, int n)
{
    uint8_t r[9] = {0, 0, 0x0F, 0x80, 0x80, 0x80, 0x80, 0, 0};
    if (b >= 0) r[T[b].at] = T[b].v;
    falso_pad(r);
    while (n--) { falso_quadro(); usb_pad_wizard_update(0.016f); }
}
int main(int c, char **v)
{
    int ok = 0;
    falso_liga(atoi(v[1]));
    usb_pad_wizard_open();
    run(-1, 20); run(0, 12);
    for (int i = 0; i < 600 && s_wiz.state != WIZ_STATE_MAPPING; i++) run(-1, 1);
    for (int s = 0; s < 20 && s_wiz.state == WIZ_STATE_MAPPING; s++) {
        if (s_wiz.step != s) continue;
        run(s, 20); run(-1, 60);
    }
    for (int s = 0; s < 20; s++) ok += s_wiz.done[s] && s_wiz.at[s] == T[s].at;
    int passo = s_wiz.step;
    pad_raw_report_t d; usb_pad_mgr_get_raw(2, &d);
    int vivos = 0; /* botoes conferidos na tela de teste, com o perfil gerado */
    for (int s = 0; s < 16 && ok == 20; s++) { run(s, 5); vivos += (s_wiz.lit != 0); run(-1, 5); }
    printf("  %d/20 passos, teste ao vivo %d/16, tela \"%s %d\", partes %d:%d\n", ok, vivos,
           s_wiz.state == WIZ_STATE_MAPPING ? "Passo" : "estado", s_wiz.state == WIZ_STATE_MAPPING ? passo + 1 : s_wiz.state, d.data[9], d.data[10]);
    if (c > 2 && ok == 20) printf("%s", s_wiz.pad_text);
    falso_fecha();
    return ok != 20 || vivos != 16;
}
