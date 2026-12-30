#ifndef USBEXTRA_H
#define USBEXTRA_H

/* PS2 HUB: um receptor sem fio pode ter mais de uma interface (o 20BC:5500 tem tres) e mandar uma rodada em todas elas
   ao mesmo tempo. Quem le so a primeira pode receber um relatorio e mais nada. As outras ficam sendo lidas aqui, como um
   PC faz, e o que vem delas e jogado fora. So vale para GENERIC. */
#define MAX_EXTRA 4
static int extraEndp[MAX_PADS][MAX_EXTRA]; // numero do endpoint + 1; 0 = nenhum
static u8 extra_buf[MAX_PADS][MAX_EXTRA][MAX_BUFFER_SIZE] __attribute((aligned(4)));
static u8 extraErr[MAX_PADS][MAX_EXTRA];
static u8 extraSeq; // relatorios das outras interfaces (diagnostico da tela do mapeador)

static void extra_cb(int result, int bytes, void *arg);

static void extraRead(int pad, int k)
{
    if (extraEndp[pad][k])
        UsbInterruptTransfer(extraEndp[pad][k] - 1, extra_buf[pad][k], MAX_BUFFER_SIZE, extra_cb, (void *)(pad * MAX_EXTRA + k));
}

static void extra_cb(int result, int bytes, void *arg)
{
    int pad = (int)arg / MAX_EXTRA, k = (int)arg % MAX_EXTRA;

    (void)bytes;
    if (result == USB_RC_OK) {
        extraErr[pad][k] = 0;
        extraSeq++;
    } else if (++extraErr[pad][k] > 8) { // desligado, ou nao responde: deixa quieto
        return;
    }
    extraRead(pad, k);
}

// Abre as entradas de interrupcao das interfaces HID depois da primeira
static void extraOpen(int pad, int devId, UsbConfigDescriptor *config)
{
    u8 *p = (u8 *)config, *end = p + config->wTotalLength;
    int n = 0, intfs = 0, hid = 0;

    for (; p + 2 <= end && p[0] >= 2 && p + p[0] <= end; p += p[0]) {
        if (p[1] == USB_DT_INTERFACE) {
            UsbInterfaceDescriptor *i = (UsbInterfaceDescriptor *)p;
            hid = intfs++ > 0 && i->bInterfaceClass == USB_CLASS_HID && i->bAlternateSetting == 0;
        } else if (p[1] == USB_DT_ENDPOINT && hid && n < MAX_EXTRA) {
            UsbEndpointDescriptor *e = (UsbEndpointDescriptor *)p;
            if (e->bmAttributes == USB_ENDPOINT_XFER_INT && (e->bEndpointAddress & USB_ENDPOINT_DIR_MASK) == USB_DIR_IN) {
                int ep = UsbOpenEndpointAligned(devId, e);
                extraErr[pad][n] = 0;
                if (ep >= 0)
                    extraEndp[pad][n++] = ep + 1;
            }
        }
    }
}

static void extraClose(int pad)
{
    int k;
    for (k = 0; k < MAX_EXTRA; k++) {
        int ep = extraEndp[pad][k];
        extraEndp[pad][k] = 0; // antes de fechar: o aviso de cancelamento nao pede outra leitura
        if (ep)
            UsbCloseEndpoint(ep - 1);
    }
}

// Primeira leitura de cada uma, depois da configuracao; extra_cb pede as seguintes
static void extraStart(int pad)
{
    int k;
    for (k = 0; k < MAX_EXTRA; k++)
        extraRead(pad, k);
}

#endif
