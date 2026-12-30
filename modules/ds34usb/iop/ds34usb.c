#include "types.h"
#include "loadcore.h"
#include "stdio.h"
#include "sifrpc.h"
#include "sysclib.h"
#include "usbd.h"
#include "usbd_macro.h"
#include "thbase.h"
#include "thsemap.h"
#include "ds34usb.h"
#include "../../pademu/padprofile.h" // RIPPS2 build 129: .pad

IRX_ID("ds34usb", 1, 1);

//#define DPRINTF(x...) printf(x)
#define DPRINTF(x...)

#define REQ_USB_OUT (USB_DIR_OUT | USB_TYPE_CLASS | USB_RECIP_INTERFACE)
#define REQ_USB_IN  (USB_DIR_IN | USB_TYPE_CLASS | USB_RECIP_INTERFACE)

#define MAX_PADS 2

static u8 output_01_report[] =
    {
        0x00,
        0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00,
        0x02,
        0xff, 0x27, 0x10, 0x00, 0x32,
        0xff, 0x27, 0x10, 0x00, 0x32,
        0xff, 0x27, 0x10, 0x00, 0x32,
        0xff, 0x27, 0x10, 0x00, 0x32,
        0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00};

static u8 led_patterns[][2] =
    {
        {0x1C, 0x02},
        {0x1A, 0x04},
        {0x16, 0x08},
        {0x0E, 0x10},
};

static u8 power_level[] =
    {
        0x00, 0x00, 0x02, 0x06, 0x0E, 0x1E};

static u8 rgbled_patterns[][2][3] =
    {
        {{0x00, 0x00, 0x10}, {0x00, 0x00, 0x7F}}, // light blue/blue
        {{0x00, 0x10, 0x00}, {0x00, 0x7F, 0x00}}, // light green/green/
        {{0x10, 0x10, 0x00}, {0x7F, 0x7F, 0x00}}, // light yellow/yellow
        {{0x00, 0x10, 0x10}, {0x00, 0x7F, 0x7F}}, // light cyan/cyan
};

static u8 link_key[] = // for ds4 authorisation
    {
        0x56, 0xE8, 0x81, 0x38, 0x08, 0x06, 0x51, 0x41,
        0xC0, 0x7F, 0x12, 0xAA, 0xD9, 0x66, 0x3C, 0xCE};

static u8 usb_buf[MAX_BUFFER_SIZE + 32] __attribute((aligned(4))) = {0};
static u8 gen_buf[MAX_PADS][MAX_BUFFER_SIZE] __attribute((aligned(4))); // build 129: GENERIC's own, never usb_buf's
static u8 gip_power_on[] __attribute((aligned(4))) = PAD_GIP_POWER_ON;    // build 168: its own, nothing waits for it
// build 171: what some GIP pads want after power-on before they report (padprofile.h), each its own buffer, as nothing waits
static u8 gip_s_init[] __attribute((aligned(4))) = PAD_GIP_S_INIT;
static u8 gip_pdp_led[] __attribute((aligned(4))) = PAD_GIP_PDP_LED;
static u8 gip_pdp_auth[] __attribute((aligned(4))) = PAD_GIP_PDP_AUTH;
static u8 gip_rumble_on[] __attribute((aligned(4))) = PAD_GIP_RUMBLE_ON;
static u8 gip_rumble_off[] __attribute((aligned(4))) = PAD_GIP_RUMBLE_OFF;

static void gip_start(int ep, u16 vid, u16 pid) // build 168's power-on, then what this pad wants more (build 171)
{
    UsbInterruptTransfer(ep, gip_power_on, sizeof(gip_power_on), NULL, NULL);
    if (PAD_GIP_NEEDS_S(vid, pid)) {
        DelayThread(10000);
        UsbInterruptTransfer(ep, gip_s_init, sizeof(gip_s_init), NULL, NULL);
    }
    if (PAD_GIP_NEEDS_PDP(vid, pid)) {
        DelayThread(10000);
        UsbInterruptTransfer(ep, gip_pdp_led, sizeof(gip_pdp_led), NULL, NULL);
        DelayThread(10000);
        UsbInterruptTransfer(ep, gip_pdp_auth, sizeof(gip_pdp_auth), NULL, NULL);
    }
    if (PAD_GIP_NEEDS_RUMBLE(vid, pid)) {
        DelayThread(10000);
        UsbInterruptTransfer(ep, gip_rumble_on, sizeof(gip_rumble_on), NULL, NULL);
        DelayThread(10000);
        UsbInterruptTransfer(ep, gip_rumble_off, sizeof(gip_rumble_off), NULL, NULL);
    }
}

#include "../../pademu/usbextra.h" // PS2 HUB: as outras interfaces do receptor

static int pads_learn = 0; // build 129: Set Up A USB Pad is open, so a HID pad with no profile is taken too

int usb_probe(int devId);
int usb_connect(int devId);
int usb_disconnect(int devId);

static void usb_release(int pad);
static void usb_config_set(int result, int count, void *arg);

UsbDriver usb_driver = {NULL, NULL, "ds34usb", usb_probe, usb_connect, usb_disconnect};

/* RIPPS2 build 166: Set Up A USB Pad never saw a pad that was in before it opened (the user's tester: "inserted a usb
   controller and a keyboard, nothing happens"). The USB stack offers a device to a driver only as it is plugged in or as the
   driver registers, and ds34usb registered once, at boot, before the profiles or the setup screen. learn_driver is a second
   registration of the same functions, made again at every profile switch (relearn), so every device no driver holds is
   offered again: a pad already in when the screen opens, or a profiled one in since boot. Only it takes a pad with no profile,
   and only while the screen is open. */
static int learn_probe(int devId);
static int learn_connect(int devId);
UsbDriver learn_driver = {NULL, NULL, "ds34learn", learn_probe, learn_connect, usb_disconnect};
static int learnRegistered = 0;
static u8 viaLearn[MAX_PADS]; // the port's pad came through learn_driver

// build 166: what the setup screen's registration was last offered, and the last pad it took (ds34usb_get_raw, port MAX_PADS)
enum { SEEN_NONE = 0, SEEN_PAD, SEEN_KEYBOARD, SEEN_MOUSE, SEEN_OTHER, SEEN_SONY, SEEN_FULL };
typedef struct
{
    u8 verdict, cls, sub, proto;
    u16 vid, pid;
} seen_t;
static seen_t seenLast, seenPad;
static u8 seenSeq;

static void DS3USB_init(int pad);
static void readReport(u8 *data, int pad);
static int LEDRumble(u8 *led, u8 lrum, u8 rrum, int pad);
static int Rumble(u8 lrum, u8 rrum, int pad);

ds34usb_device ds34pad[MAX_PADS];

static int padFreePort(void)
{
    int pad;
    for (pad = 0; pad < MAX_PADS; pad++)
        if (ds34pad[pad].devId == -1 && ds34pad[pad].enabled)
            return 1;
    return 0;
}

static void seenNote(const UsbDeviceDescriptor *d, const UsbInterfaceDescriptor *i, int verdict)
{
    seenLast.verdict = verdict;
    seenLast.vid = d->idVendor;
    seenLast.pid = d->idProduct;
    seenLast.cls = i != NULL ? i->bInterfaceClass : 0;
    seenLast.sub = i != NULL ? i->bInterfaceSubClass : 0;
    seenLast.proto = i != NULL ? i->bInterfaceProtocol : 0;
    if (verdict == SEEN_PAD)
        seenPad = seenLast;
    seenSeq++;
}

static int padProbe(int devId, int learning);

int usb_probe(int devId)
{
    return padProbe(devId, 0);
}

static int learn_probe(int devId)
{
    return padProbe(devId, 1);
}

static int learn_connect(int devId)
{
    int r = usb_connect(devId), pad;
    for (pad = 0; pad < MAX_PADS; pad++)
        if (ds34pad[pad].devId == devId)
            viaLearn[pad] = 1;
    return r;
}

static int padProbe(int devId, int learning)
{
    UsbDeviceDescriptor *device = NULL;

    DPRINTF("DS34USB: probe: devId=%i\n", devId);

    device = (UsbDeviceDescriptor *)UsbGetDeviceStaticDescriptor(devId, NULL, USB_DT_DEVICE);
    if (device == NULL) {
        DPRINTF("DS34USB: Error - Couldn't get device descriptor\n");
        return 0;
    }

    if (device->idVendor == DS34_VID && (device->idProduct == DS3_PID || device->idProduct == DS4_PID || device->idProduct == DS4_PID_SLIM
#ifdef DS5_ENABLE
                                         || device->idProduct == DS5_PID
#endif
                                         ))
        return 1;

    if (device->idVendor == SHANWAN_VID && device->idProduct == SHANWAN_PS3_PID)
        return 1;

    // RIPPS2 build 129: a pad the user's .pad profiles describe, or, while Set Up A USB Pad is open, any HID device that is
    // not a boot keyboard or mouse (the Sony pads above keep their own decoders). Build 166: an Xbox-style (XInput) pad too;
    // a pad with no profile only through the setup screen's own registration (learn_driver), and what that one is offered
    // is noted for the screen (seenNote)
    if (device->idVendor != DS34_VID && device->idVendor != SONY_VID) {
        UsbConfigDescriptor *config;
        UsbInterfaceDescriptor *intf;
        int profiled = padProfileFind(device->idVendor, device->idProduct) >= 0, verdict;

        config = (UsbConfigDescriptor *)UsbGetDeviceStaticDescriptor(devId, device, USB_DT_CONFIG);
        if (config == NULL)
            return 0;
        intf = (UsbInterfaceDescriptor *)((char *)config + config->bLength);
        if (intf->bInterfaceClass == 0x03 && intf->bInterfaceSubClass == 1 && (intf->bInterfaceProtocol == 1 || intf->bInterfaceProtocol == 2))
            verdict = intf->bInterfaceProtocol == 1 ? SEEN_KEYBOARD : SEEN_MOUSE;
        else if (intf->bNumEndpoints > 0 && (intf->bInterfaceClass == 0x03 || // HID
                                             (intf->bInterfaceClass == 0xFF && intf->bInterfaceSubClass == 0x5D && intf->bInterfaceProtocol == 0x01) || // XInput
                                             PAD_IS_GIP(intf))) // build 168: Xbox One / Series
            verdict = SEEN_PAD;
        else
            verdict = SEEN_OTHER;
        if (profiled)
            verdict = SEEN_PAD;
        if (verdict == SEEN_PAD && !padFreePort())
            verdict = SEEN_FULL; // taken with no port to put it in, it would be held and never read until it was plugged again
        if (learning && pads_learn)
            seenNote(device, intf, verdict);
        return verdict == SEEN_PAD && (profiled || (learning && pads_learn));
    }

    if (learning && pads_learn)
        seenNote(device, NULL, SEEN_SONY);
    return 0;
}

int usb_connect(int devId)
{
    int pad, epCount;
    UsbDeviceDescriptor *device;
    UsbConfigDescriptor *config;
    UsbInterfaceDescriptor *interface;
    UsbEndpointDescriptor *endpoint;

    DPRINTF("DS34USB: connect: devId=%i\n", devId);

    for (pad = 0; pad < MAX_PADS; pad++) {
        if (ds34pad[pad].devId == -1 && ds34pad[pad].enabled)
            break;
    }

    if (pad >= MAX_PADS) {
        DPRINTF("DS34USB: Error - only %d device allowed !\n", MAX_PADS);
        return 1;
    }

    PollSema(ds34pad[pad].sema);

    ds34pad[pad].devId = devId;

    ds34pad[pad].status = DS34USB_STATE_AUTHORIZED;

    ds34pad[pad].controlEndp = UsbOpenEndpoint(devId, NULL);

    device = (UsbDeviceDescriptor *)UsbGetDeviceStaticDescriptor(devId, NULL, USB_DT_DEVICE);
    config = (UsbConfigDescriptor *)UsbGetDeviceStaticDescriptor(devId, device, USB_DT_CONFIG);
    interface = (UsbInterfaceDescriptor *)((char *)config + config->bLength);

    ds34pad[pad].profile = -1;
    ds34pad[pad].vid = device->idVendor;
    ds34pad[pad].pid = device->idProduct;
    ds34pad[pad].gip = PAD_IS_GIP(interface);
    ds34pad[pad].raw_len = 0;
    if (device->idVendor == SHANWAN_VID && device->idProduct == SHANWAN_PS3_PID) {
        ds34pad[pad].type = SHANWAN;
        epCount = interface->bNumEndpoints - 1;
    } else if (device->idVendor != DS34_VID && device->idVendor != SONY_VID) {
        ds34pad[pad].type = GENERIC; // build 129: probe took it, so it has a profile or the setup screen is open
        ds34pad[pad].profile = padProfileFind(device->idVendor, device->idProduct);
        epCount = interface->bNumEndpoints - 1;
    } else if (device->idProduct == DS3_PID) {
        ds34pad[pad].type = DS3;
        epCount = interface->bNumEndpoints - 1;
#ifdef DS5_ENABLE
    } else if (device->idProduct == DS5_PID) {
        ds34pad[pad].type = DS5;
        epCount = 20;
#endif
    } else {
        ds34pad[pad].type = DS4;
        epCount = 20; // ds4 v2 returns interface->bNumEndpoints as 0
    }

    // An interface that reports no endpoints would leave epCount at -1, and the walk below would
    // then run past the descriptors. Branches that set a fixed count are not affected.
    if (epCount < 0) {
        usb_release(pad);
        return 1;
    }

    endpoint = (UsbEndpointDescriptor *)UsbGetDeviceStaticDescriptor(devId, NULL, USB_DT_ENDPOINT);

    do {
        if (endpoint->bmAttributes == USB_ENDPOINT_XFER_INT) {
            if ((endpoint->bEndpointAddress & USB_ENDPOINT_DIR_MASK) == USB_DIR_IN && ds34pad[pad].interruptEndp < 0) {
                ds34pad[pad].interruptEndp = UsbOpenEndpointAligned(devId, endpoint);
                DPRINTF("DS34USB: register Event endpoint id =%i addr=%02X packetSize=%i\n", ds34pad[pad].interruptEndp, endpoint->bEndpointAddress, (unsigned short int)endpoint->wMaxPacketSizeHB << 8 | endpoint->wMaxPacketSizeLB);
            }
            if ((endpoint->bEndpointAddress & USB_ENDPOINT_DIR_MASK) == USB_DIR_OUT && ds34pad[pad].outEndp < 0) {
                ds34pad[pad].outEndp = UsbOpenEndpointAligned(devId, endpoint);
                DPRINTF("DS34USB: register Output endpoint id =%i addr=%02X packetSize=%i\n", ds34pad[pad].outEndp, endpoint->bEndpointAddress, (unsigned short int)endpoint->wMaxPacketSizeHB << 8 | endpoint->wMaxPacketSizeLB);
            }
        }

        endpoint = (UsbEndpointDescriptor *)((char *)endpoint + endpoint->bLength);

    } while (epCount--);

    // The clone is never sent an output report, so it needs only its input endpoint.
    if (ds34pad[pad].interruptEndp < 0 || (ds34pad[pad].outEndp < 0 && ds34pad[pad].type != SHANWAN && ds34pad[pad].type != GENERIC)) {
        usb_release(pad);
        return 1;
    }

    if (ds34pad[pad].type == GENERIC && !ds34pad[pad].gip && interface->bInterfaceClass == USB_CLASS_HID)
        extraOpen(pad, devId, config);

    ds34pad[pad].status |= DS34USB_STATE_CONNECTED;

    UsbSetDeviceConfiguration(ds34pad[pad].controlEndp, config->bConfigurationValue, usb_config_set, (void *)pad);
    SignalSema(ds34pad[pad].sema);

    return 0;
}

int usb_disconnect(int devId)
{
    u8 pad;

    DPRINTF("DS34USB: disconnect: devId=%i\n", devId);

    for (pad = 0; pad < MAX_PADS; pad++) {
        if (ds34pad[pad].devId == devId)
            break;
    }

    if (pad < MAX_PADS)
        usb_release(pad);

    return 0;
}

static void usb_release(int pad)
{
    PollSema(ds34pad[pad].sema);

    if (ds34pad[pad].interruptEndp >= 0)
        UsbCloseEndpoint(ds34pad[pad].interruptEndp);

    if (ds34pad[pad].outEndp >= 0)
        UsbCloseEndpoint(ds34pad[pad].outEndp);
    extraClose(pad);

    ds34pad[pad].controlEndp = -1;
    ds34pad[pad].interruptEndp = -1;
    ds34pad[pad].outEndp = -1;
    ds34pad[pad].devId = -1;
    ds34pad[pad].status = DS34USB_STATE_DISCONNECTED;
    ds34pad[pad].data_pending = 0;
    PollSema(ds34pad[pad].data_sema); // build 129: drop a completion left from this connection
    viaLearn[pad] = 0;

    SignalSema(ds34pad[pad].sema);
}

// 0 only once a report transfer has completed without error: ds34usb_get_data() resets it after each
// read, and it starts unset, so a first transfer that times out never parses the untouched buffer
// (all zeros, which the ShanWan parser would read as d-pad Up with both sticks at 0).
static int usb_resulCode = 1;

static void usb_data_cb(int resultCode, int bytes, void *arg)
{
    int pad = (int)arg;

    // DPRINTF("DS34USB: usb_data_cb: res %d, bytes %d, arg %p \n", resultCode, bytes, arg);

    usb_resulCode = resultCode;

    SignalSema(ds34pad[pad].sema);
}

static void usb_gen_cb(int resultCode, int bytes, void *arg) // build 129: GENERIC's queued report
{
    int pad = (int)arg;

    ds34pad[pad].data_result = resultCode;
    ds34pad[pad].data_bytes = bytes;
    ds34pad[pad].data_pending = 0;

    SignalSema(ds34pad[pad].data_sema);
}

static void usb_cmd_cb(int resultCode, int bytes, void *arg)
{
    int pad = (int)arg;

    // DPRINTF("DS34USB: usb_cmd_cb: res %d, bytes %d, arg %p \n", resultCode, bytes, arg);

    SignalSema(ds34pad[pad].cmd_sema);
}

static void usb_config_set(int result, int count, void *arg)
{
    int pad = (int)arg;
    u8 led[4];

    PollSema(ds34pad[pad].sema);

    ds34pad[pad].status |= DS34USB_STATE_CONFIGURED;

    if (ds34pad[pad].type == SHANWAN) {
        // It answers neither the DS3 enable report nor the LED/rumble report, and sending them can
        // stall the bus for the USB storage that shares it (freergam3r). It reports without them.
        ds34pad[pad].status |= DS34USB_STATE_RUNNING;
        SignalSema(ds34pad[pad].sema);
        return;
    }
    if (ds34pad[pad].type == GENERIC) {
        // build 129: only what its .pad asks for (init=ds3: the F4 enable packet); no LED and no motors in the menu, as
        // many copies hang on a packet they do not know
        if (ds34pad[pad].profile >= 0 && (padProfiles[ds34pad[pad].profile].flags & PAD_F_INIT_DS3))
            DS3USB_init(pad);
        if (ds34pad[pad].gip && ds34pad[pad].outEndp >= 0) // build 168: lights it, and it starts reporting (171: gip_start)
            gip_start(ds34pad[pad].outEndp, ds34pad[pad].vid, ds34pad[pad].pid);
        extraStart(pad);
        ds34pad[pad].status |= DS34USB_STATE_RUNNING;
        SignalSema(ds34pad[pad].sema);
        return;
    }

    if (ds34pad[pad].type == DS3) {
        DS3USB_init(pad);
        DelayThread(10000);
        led[0] = led_patterns[pad][1];
        led[3] = 0;
    } else if (ds34pad[pad].type == DS4 || ds34pad[pad].type == DS5) {
        led[0] = rgbled_patterns[pad][1][0];
        led[1] = rgbled_patterns[pad][1][1];
        led[2] = rgbled_patterns[pad][1][2];
        led[3] = 0;
    }

    LEDRumble(led, 0, 0, pad);
    DelayThread(20000);

    ds34pad[pad].status |= DS34USB_STATE_RUNNING;

    SignalSema(ds34pad[pad].sema);
}

static void DS3USB_init(int pad)
{
    usb_buf[0] = 0x42;
    usb_buf[1] = 0x0c;
    usb_buf[2] = 0x00;
    usb_buf[3] = 0x00;

    UsbControlTransfer(ds34pad[pad].controlEndp, REQ_USB_OUT, USB_REQ_SET_REPORT, (HID_USB_GET_REPORT_FEATURE << 8) | 0xF4, 0, 4, usb_buf, NULL, NULL);
}

static void genericReport(int pad) // build 129
{
    int n = ds34pad[pad].data_bytes;

    if (n <= 0 || n > MAX_BUFFER_SIZE)
        n = MAX_BUFFER_SIZE;
    if (ds34pad[pad].gip && gen_buf[pad][0] != PAD_GIP_INPUT) // build 168: a keep-alive or the guide button, not input
        return;
    mips_memcpy(ds34pad[pad].raw, gen_buf[pad], n);
    ds34pad[pad].raw_len = (u8)n;
    ds34pad[pad].raw_seq++;
    if (ds34pad[pad].profile >= 0)
        padProfileDecode(ds34pad[pad].profile, gen_buf[pad], n, &ds34pad[pad].ds2);
}

static void genericIdle(int pad) // build 129: nothing held, sticks centred (no profile reads it)
{
    ds34pad[pad].data[0] = 0xFF;
    ds34pad[pad].data[1] = 0xFF;
    mips_memset(&ds34pad[pad].data[2], 0x7F, 4);
    mips_memset(&ds34pad[pad].data[6], 0x00, 12);
}

static void readReport(u8 *data, int pad)
{
    if (ds34pad[pad].type == SHANWAN) { // no report ID: data[0] is a button byte and can be 0
        translate_pad_shanwan(data, &ds34pad[pad].ds2);
        return;
    }

    if (data[0]) {

        if (ds34pad[pad].type == DS3) {
            struct ds3report *report;

            report = (struct ds3report *)&data[2];

            ds34pad[pad].data[0] = ~report->ButtonStateL;
            ds34pad[pad].data[1] = ~report->ButtonStateH;

            ds34pad[pad].data[2] = report->RightStickX; // rx
            ds34pad[pad].data[3] = report->RightStickY; // ry
            ds34pad[pad].data[4] = report->LeftStickX;  // lx
            ds34pad[pad].data[5] = report->LeftStickY;  // ly

            ds34pad[pad].data[6] = report->PressureRight; // right
            ds34pad[pad].data[7] = report->PressureLeft;  // left
            ds34pad[pad].data[8] = report->PressureUp;    // up
            ds34pad[pad].data[9] = report->PressureDown;  // down

            ds34pad[pad].data[10] = report->PressureTriangle; // triangle
            ds34pad[pad].data[11] = report->PressureCircle;   // circle
            ds34pad[pad].data[12] = report->PressureCross;    // cross
            ds34pad[pad].data[13] = report->PressureSquare;   // square

            ds34pad[pad].data[14] = report->PressureL1; // L1
            ds34pad[pad].data[15] = report->PressureR1; // R1
            ds34pad[pad].data[16] = report->PressureL2; // L2
            ds34pad[pad].data[17] = report->PressureR2; // R2

            if (report->PSButton && report->Power != 0xEE) // display battery level
                ds34pad[pad].oldled[0] = power_level[report->Power];
            else
                ds34pad[pad].oldled[0] = led_patterns[pad][1];

            if (report->Power == 0xEE) // charging
                ds34pad[pad].oldled[3] = 1;
            else
                ds34pad[pad].oldled[3] = 0;

        } else if (ds34pad[pad].type == DS4) {
            struct ds4report *report;
            u8 up = 0, down = 0, left = 0, right = 0;

            report = (struct ds4report *)data;

            switch (report->Dpad) {
                case 0:
                    up = 1;
                    break;
                case 1:
                    up = 1;
                    right = 1;
                    break;
                case 2:
                    right = 1;
                    break;
                case 3:
                    down = 1;
                    right = 1;
                    break;
                case 4:
                    down = 1;
                    break;
                case 5:
                    down = 1;
                    left = 1;
                    break;
                case 6:
                    left = 1;
                    break;
                case 7:
                    up = 1;
                    left = 1;
                    break;
                case 8:
                    up = 0;
                    down = 0;
                    left = 0;
                    right = 0;
                    break;
            }

            if (report->TPad) {
                if (!report->nFinger1Active) {
                    if (report->Finger1X < 960)
                        report->Share = 1;
                    else
                        report->Option = 1;
                }

                if (!report->nFinger2Active) {
                    if (report->Finger2X < 960)
                        report->Share = 1;
                    else
                        report->Option = 1;
                }
            }

            ds34pad[pad].data[0] = ~(report->Share | report->L3 << 1 | report->R3 << 2 | report->Option << 3 | up << 4 | right << 5 | down << 6 | left << 7);
            ds34pad[pad].data[1] = ~(report->L2 | report->R2 << 1 | report->L1 << 2 | report->R1 << 3 | report->Triangle << 4 | report->Circle << 5 | report->Cross << 6 | report->Square << 7);

            ds34pad[pad].data[2] = report->RightStickX; // rx
            ds34pad[pad].data[3] = report->RightStickY; // ry
            ds34pad[pad].data[4] = report->LeftStickX;  // lx
            ds34pad[pad].data[5] = report->LeftStickY;  // ly

            ds34pad[pad].data[6] = right * 255; // right
            ds34pad[pad].data[7] = left * 255;  // left
            ds34pad[pad].data[8] = up * 255;    // up
            ds34pad[pad].data[9] = down * 255;  // down

            ds34pad[pad].data[10] = report->Triangle * 255; // triangle
            ds34pad[pad].data[11] = report->Circle * 255;   // circle
            ds34pad[pad].data[12] = report->Cross * 255;    // cross
            ds34pad[pad].data[13] = report->Square * 255;   // square

            ds34pad[pad].data[14] = report->L1 * 255;   // L1
            ds34pad[pad].data[15] = report->R1 * 255;   // R1
            ds34pad[pad].data[16] = report->PressureL2; // L2
            ds34pad[pad].data[17] = report->PressureR2; // R2

            if (report->PSButton) { // display battery level
                ds34pad[pad].oldled[0] = report->Battery;
                ds34pad[pad].oldled[1] = 0;
                ds34pad[pad].oldled[2] = 0;
            } else {
                ds34pad[pad].oldled[0] = rgbled_patterns[pad][1][0];
                ds34pad[pad].oldled[1] = rgbled_patterns[pad][1][1];
                ds34pad[pad].oldled[2] = rgbled_patterns[pad][1][2];
            }

            if (report->Power != 0xB && report->Usb_plugged) // charging
                ds34pad[pad].oldled[3] = 1;
            else
                ds34pad[pad].oldled[3] = 0;
        }
#ifdef DS5_ENABLE
        else if (ds34pad[pad].type == DS5) {
            struct ds5report *report;
            u8 up = 0, down = 0, left = 0, right = 0;
            u8 battery_level;
            u8 power_state;

            // DS5 reports come directly at data[0], no offset needed (differs from DS3)
            report = (struct ds5report *)data;

            switch (report->Dpad) {
                case 0:
                    up = 1;
                    break;
                case 1:
                    up = 1;
                    right = 1;
                    break;
                case 2:
                    right = 1;
                    break;
                case 3:
                    down = 1;
                    right = 1;
                    break;
                case 4:
                    down = 1;
                    break;
                case 5:
                    down = 1;
                    left = 1;
                    break;
                case 6:
                    left = 1;
                    break;
                case 7:
                    up = 1;
                    left = 1;
                    break;
                case 8:
                    up = 0;
                    down = 0;
                    left = 0;
                    right = 0;
                    break;
            }

            if (report->TPad) {
                if (!report->nFinger1Active) {
                    if (report->Finger1X < 960)
                        report->Create = 1;
                    else
                        report->Option = 1;
                }

                if (!report->nFinger2Active) {
                    if (report->Finger2X < 960)
                        report->Create = 1;
                    else
                        report->Option = 1;
                }
            }

            ds34pad[pad].data[0] = ~(report->Create | report->L3 << 1 | report->R3 << 2 | report->Option << 3 | up << 4 | right << 5 | down << 6 | left << 7);
            ds34pad[pad].data[1] = ~(report->L2 | report->R2 << 1 | report->L1 << 2 | report->R1 << 3 | report->Triangle << 4 | report->Circle << 5 | report->Cross << 6 | report->Square << 7);

            ds34pad[pad].data[2] = report->RightStickX; // rx
            ds34pad[pad].data[3] = report->RightStickY; // ry
            ds34pad[pad].data[4] = report->LeftStickX;  // lx
            ds34pad[pad].data[5] = report->LeftStickY;  // ly

            ds34pad[pad].data[6] = right * 255; // right
            ds34pad[pad].data[7] = left * 255;  // left
            ds34pad[pad].data[8] = up * 255;    // up
            ds34pad[pad].data[9] = down * 255;  // down

            ds34pad[pad].data[10] = report->Triangle * 255; // triangle
            ds34pad[pad].data[11] = report->Circle * 255;   // circle
            ds34pad[pad].data[12] = report->Cross * 255;    // cross
            ds34pad[pad].data[13] = report->Square * 255;   // square

            ds34pad[pad].data[14] = report->L1 * 255;   // L1
            ds34pad[pad].data[15] = report->R1 * 255;   // R1
            ds34pad[pad].data[16] = report->PressureL2; // L2
            ds34pad[pad].data[17] = report->PressureR2; // R2

            // FIXED: Properly extract 4-bit battery and power fields
            battery_level = report->Battery & 0x0F; // Battery is 4 bits (0-15)
            power_state = report->Power & 0x0F;     // Power is 4 bits (0-15)

            if (report->PSButton) { // display battery level
                // Scale 4-bit battery (0-15) to 8-bit (0-255)
                ds34pad[pad].oldled[0] = (battery_level * 255) / 15;
                ds34pad[pad].oldled[1] = 0;
                ds34pad[pad].oldled[2] = 0;
            } else {
                ds34pad[pad].oldled[0] = rgbled_patterns[pad][1][0];
                ds34pad[pad].oldled[1] = rgbled_patterns[pad][1][1];
                ds34pad[pad].oldled[2] = rgbled_patterns[pad][1][2];
            }

            // FIXED: Proper power state check for DS5 (0xB is charging on DS4, DS5 uses different encoding)
            // For DS5: Power 0x0-0xA = discharging, 0xB = charging
            if ((power_state == 0xB) || (power_state == 0xA && report->Usb_plugged))
                ds34pad[pad].oldled[3] = 1;
            else
                ds34pad[pad].oldled[3] = 0;
        }
#endif
    }
}

static int LEDRumble(u8 *led, u8 lrum, u8 rrum, int pad)
{
    int ret = 0;

    PollSema(ds34pad[pad].cmd_sema);

    mips_memset(usb_buf, 0, sizeof(usb_buf));

    if (ds34pad[pad].type == DS3) {
        mips_memcpy(usb_buf, output_01_report, sizeof(output_01_report));

        usb_buf[1] = 0xFE; // rt
        usb_buf[2] = rrum; // rp
        usb_buf[3] = 0xFE; // lt
        usb_buf[4] = lrum; // lp

        usb_buf[9] = led[0] & 0x7F; // LED Conf

        if (led[3]) { // means charging, so blink
            usb_buf[13] = 0x32;
            usb_buf[18] = 0x32;
            usb_buf[23] = 0x32;
            usb_buf[28] = 0x32;
        }

        ret = UsbControlTransfer(ds34pad[pad].controlEndp, REQ_USB_OUT, USB_REQ_SET_REPORT, (HID_USB_SET_REPORT_OUTPUT << 8) | 0x01, 0, sizeof(output_01_report), usb_buf, usb_cmd_cb, (void *)pad);
    } else if (ds34pad[pad].type == DS4) {
        usb_buf[0] = 0x05;
        usb_buf[1] = 0xFF;

        usb_buf[4] = rrum; // ds4 has full control
        usb_buf[5] = lrum;

        usb_buf[6] = led[0]; // r
        usb_buf[7] = led[1]; // g
        usb_buf[8] = led[2]; // b

        if (led[3]) {           // means charging, so blink
            usb_buf[9] = 0x80;  // Time to flash bright (255 = 2.5 seconds)
            usb_buf[10] = 0x80; // Time to flash dark (255 = 2.5 seconds)
        }

        ret = UsbInterruptTransfer(ds34pad[pad].outEndp, usb_buf, 32, usb_cmd_cb, (void *)pad);
#ifdef DS5_ENABLE
    } else if (ds34pad[pad].type == DS5) {
        usb_buf[0] = 0x02; // ReportID
        usb_buf[1] = 0x03; // EnableRumbleEmulation & RumbleUseRumbleNotHaptics
        usb_buf[2] = 0x17;

        usb_buf[3] = rrum; // light weight (right motor)
        usb_buf[4] = lrum; // heavy weight (left motor)

        usb_buf[39] = 0x07; // AllowLightBrightnessChange & AllowColorLightFadeAnimation & EnableImprovedRumbleEmulation
        usb_buf[42] = 0x80; // LightFadeAnimation
        usb_buf[43] = 0xFF; // LightBrightness (max brightness)
        usb_buf[44] = 0x04; // PlayerLight (player 1)

        usb_buf[45] = led[0]; // r
        usb_buf[46] = led[1]; // g
        usb_buf[47] = led[2]; // b

        ret = UsbInterruptTransfer(ds34pad[pad].outEndp, usb_buf, 48, usb_cmd_cb, (void *)pad);
#endif
    }

    ds34pad[pad].oldled[0] = led[0];
    ds34pad[pad].oldled[1] = led[1];
    ds34pad[pad].oldled[2] = led[2];
    ds34pad[pad].oldled[3] = led[3];

    ds34pad[pad].lrum = lrum;
    ds34pad[pad].rrum = rrum;

    return ret;
}

static unsigned int timeout(void *arg)
{
    int sema = (int)arg;
    iSignalSema(sema);
    return 0;
}

static void TransferWait(int sema)
{
    iop_sys_clock_t cmd_timeout;

    cmd_timeout.lo = 200000;
    cmd_timeout.hi = 0;

    if (SetAlarm(&cmd_timeout, timeout, (void *)sema) == 0) {
        WaitSema(sema);
        CancelAlarm(timeout, (void *)sema);
    }
}

static int LEDRUM(u8 *led, u8 lrum, u8 rrum, int pad)
{
    int ret = 0;

    WaitSema(ds34pad[pad].sema);

    if (ds34pad[pad].type == SHANWAN || ds34pad[pad].type == GENERIC) { // no LED, no motors: keep the request, send nothing
        ds34pad[pad].lrum = lrum;
        ds34pad[pad].rrum = rrum;
    } else if (ds34pad[pad].update_rum) {
        ret = LEDRumble(led, lrum, rrum, pad);

        if (ret == USB_RC_OK)
            TransferWait(ds34pad[pad].cmd_sema);
        else
            DPRINTF("DS34USB: LEDRUM usb transfer error 0x%02X\n", ret);
    }

    SignalSema(ds34pad[pad].sema);

    return ret;
}

static int LED(u8 *led, int pad)
{
    return LEDRUM(led, ds34pad[pad].lrum, ds34pad[pad].rrum, pad);
}

static int Rumble(u8 lrum, u8 rrum, int pad)
{
    return LEDRUM(ds34pad[pad].oldled, lrum, rrum, pad);
}

void ds34usb_set_rumble(u8 lrum, u8 rrum, int port)
{
    if (port >= MAX_PADS)
        return;

    Rumble(lrum, rrum, port);
}

void ds34usb_set_led(u8 *led, int port)
{
    if (port >= MAX_PADS)
        return;

    LED(led, port);
}

void ds34usb_get_data(char *dst, int size, int port)
{
    int ret;

    if (port >= MAX_PADS)
        return;

    WaitSema(ds34pad[port].sema);

    if (ds34pad[port].type == GENERIC) {
        // build 129: its own buffer, one transfer queued at a time (a HID pad may report only when something changes, so
        // a wait that ran out leaves it queued), as PADEMU's driver does
        if (!ds34pad[port].data_pending) {
            if (PollSema(ds34pad[port].data_sema) == 0 && !ds34pad[port].data_result) // it completed late
                genericReport(port);
            ds34pad[port].data_pending = 1;
            if (UsbInterruptTransfer(ds34pad[port].interruptEndp, gen_buf[port], MAX_BUFFER_SIZE, usb_gen_cb, (void *)port) != USB_RC_OK)
                ds34pad[port].data_pending = 0;
        }
        if (ds34pad[port].data_pending) {
            TransferWait(ds34pad[port].data_sema);
            if (!ds34pad[port].data_pending && !ds34pad[port].data_result)
                genericReport(port);
        }
        if (dst != NULL)
            mips_memcpy(dst, ds34pad[port].data, size);
        SignalSema(ds34pad[port].sema);
        return;
    }

    PollSema(ds34pad[port].sema);

    ret = UsbInterruptTransfer(ds34pad[port].interruptEndp, usb_buf, MAX_BUFFER_SIZE, usb_data_cb, (void *)port);

    if (ret == USB_RC_OK) {
        TransferWait(ds34pad[port].sema);
        if (!usb_resulCode)
            readReport(usb_buf, port);

        usb_resulCode = 1;
    } else {
        DPRINTF("DS34USB: ds34usb_get_data usb transfer error %d\n", ret);
    }

    mips_memcpy(dst, ds34pad[port].data, size);

    SignalSema(ds34pad[port].sema);
}

int ds34usb_get_bdaddr(u8 *data, int port)
{
    int i, ret;

    if (port >= MAX_PADS)
        return 0;

    if (ds34pad[port].type == SHANWAN || ds34pad[port].type == GENERIC) // not a Bluetooth pad: no pairing address to read
        return 0;

    if (ds34pad[port].update_rum) {
        ds34pad[port].update_rum = 0;
        return 0;
    }

    WaitSema(ds34pad[port].sema);

    PollSema(ds34pad[port].cmd_sema);

    if (ds34pad[port].type == DS3) {
        ret = UsbControlTransfer(ds34pad[port].controlEndp, REQ_USB_IN, USB_REQ_GET_REPORT, (HID_USB_GET_REPORT_FEATURE << 8) | 0xF5, 0, 8, usb_buf, usb_cmd_cb, (void *)port);

        if (ret == USB_RC_OK) {
            TransferWait(ds34pad[port].cmd_sema);

            for (i = 0; i < 6; i++)
                data[5 - i] = usb_buf[2 + i];

            ret = 1;
        } else {
            DPRINTF("DS34USB: ds3usb_get_bdaddr usb transfer error %d\n", ret);
            ret = 0;
        }
    }
#ifdef DS5_ENABLE
    else if (ds34pad[port].type == DS5) {
        ret = UsbControlTransfer(ds34pad[port].controlEndp, REQ_USB_IN, USB_REQ_GET_REPORT, (HID_USB_GET_REPORT_FEATURE << 8) | 0x09, 0, 8, usb_buf, usb_cmd_cb, (void *)port);

        if (ret == USB_RC_OK) {
            TransferWait(ds34pad[port].cmd_sema);

            for (i = 0; i < 6; i++)
                data[5 - i] = usb_buf[2 + i];

            ret = 1;
        } else {
            DPRINTF("DS34USB: ds5usb_get_bdaddr usb transfer error %d\n", ret);
            ret = 0;
        }
    }
#endif
    else {
        ret = UsbControlTransfer(ds34pad[port].controlEndp, REQ_USB_IN, USB_REQ_GET_REPORT, (HID_USB_GET_REPORT_FEATURE << 8) | 0x12, 0, 16, usb_buf, usb_cmd_cb, (void *)port);

        if (ret == USB_RC_OK) {
            TransferWait(ds34pad[port].cmd_sema);

            for (i = 0; i < 6; i++)
                data[5 - i] = usb_buf[15 - i];

            ret = 1;
        } else {
            DPRINTF("DS34USB: ds3usb_get_bdaddr usb transfer error %d\n", ret);
            ret = 0;
        }
    }

    ds34pad[port].update_rum = 1;
    SignalSema(ds34pad[port].sema);

    return ret;
}

void ds34usb_set_bdaddr(u8 *data, int port)
{
    int i, ret;

    if (port >= MAX_PADS || ds34pad[port].type == SHANWAN || ds34pad[port].type == GENERIC) // not a Bluetooth pad: nothing to pair
        return;

    WaitSema(ds34pad[port].sema);

    PollSema(ds34pad[port].cmd_sema);

    if (ds34pad[port].type == DS3) {
        usb_buf[0] = 0x01;
        usb_buf[1] = 0x00;

        for (i = 0; i < 6; i++)
            usb_buf[i + 2] = data[5 - i];

        ret = UsbControlTransfer(ds34pad[port].controlEndp, REQ_USB_OUT, USB_REQ_SET_REPORT, (HID_USB_GET_REPORT_FEATURE << 8) | 0xF5, 0, 8, usb_buf, usb_cmd_cb, (void *)port);
    } else {
        usb_buf[0] = 0x13;

        for (i = 0; i < 6; i++)
            usb_buf[i + 1] = data[i];

        for (i = 0; i < sizeof(link_key); i++)
            usb_buf[i + 7] = link_key[i];

        ret = UsbControlTransfer(ds34pad[port].controlEndp, REQ_USB_OUT, USB_REQ_SET_REPORT, (HID_USB_GET_REPORT_FEATURE << 8) | 0x13, 0, 24, usb_buf, usb_cmd_cb, (void *)port);
    }

    if (ret == USB_RC_OK)
        TransferWait(ds34pad[port].cmd_sema);
    else
        DPRINTF("DS34USB: ds3usb_set_bdaddr usb transfer error %d\n", ret);

    SignalSema(ds34pad[port].sema);
}

void ds34usb_reset()
{
    int pad;

    for (pad = 0; pad < MAX_PADS; pad++)
        usb_release(pad);
}

int ds34usb_get_status(int port)
{
    int ret;

    if (port >= MAX_PADS)
        return 0;

    WaitSema(ds34pad[port].sema);
    ret = ds34pad[port].status;
    SignalSema(ds34pad[port].sema);

    return ret;
}

// RIPPS2 build 129: the .pad block (PAD_BLOCK_SIZE bytes, padfile.h) and the setup screen's learn switch (byte 0 of the
// call: 1 open, 0 closed). Every connected HID pad is read again with the profile its ID now names; a pad that has none
// reads as nothing held, and once the setup screen closes it is let go
// build 166: learn_driver's pads let go, then it registers again, so the stack offers it every device no driver holds, read
// with the profiles and the learn switch as they are now
static void relearn(void)
{
    int pad;

    for (pad = 0; pad < MAX_PADS; pad++)
        if (viaLearn[pad] && ds34pad[pad].devId != -1)
            usb_release(pad);
    if (learnRegistered)
        UsbUnregisterDriver(&learn_driver);
    // usbd's unregister unlinks the driver but leaves its links set, and its register refuses a driver with links set
    // (USB_RC_BADDRIVER): the build 166 lab's first run saw nothing offered again
    learn_driver.next = NULL;
    learn_driver.prev = NULL;
    learnRegistered = UsbRegisterDriver(&learn_driver) == USB_RC_OK;
}

static void ds34usb_set_profiles(const u8 *data)
{
    int pad;

    pads_learn = data[0];
    padProfilesLoad(data + 4);
    for (pad = 0; pad < MAX_PADS; pad++) {
        WaitSema(ds34pad[pad].sema);
        if (ds34pad[pad].type == GENERIC && ds34pad[pad].devId != -1) {
            ds34pad[pad].profile = padProfileFind(ds34pad[pad].vid, ds34pad[pad].pid);
            if (ds34pad[pad].profile < 0)
                genericIdle(pad);
        }
        SignalSema(ds34pad[pad].sema);
        if (ds34pad[pad].type == GENERIC && ds34pad[pad].devId != -1 && ds34pad[pad].profile < 0 && !pads_learn)
            usb_release(pad);
    }
    relearn(); // build 166
}

// RIPPS2 build 129: Set Up A USB Pad's view of a port: its state, type, ID, and its last report as it came. 8 + 64 bytes:
// status, type, vid (2), pid (2), the report's length, a count that moves with every new report, then the report
static void ds34usb_get_raw(u8 *out, int port)
{
    if (port == MAX_PADS) { // build 166: the setup screen's notes: the last device offered, the last pad taken, a count
        const seen_t *s[2] = {&seenLast, &seenPad};
        int k;
        for (k = 0; k < 2; k++) {
            u8 *o = out + 8 * k;
            o[0] = s[k]->verdict;
            o[1] = s[k]->cls;
            o[2] = s[k]->vid & 0xFF;
            o[3] = s[k]->vid >> 8;
            o[4] = s[k]->pid & 0xFF;
            o[5] = s[k]->pid >> 8;
            o[6] = s[k]->sub;
            o[7] = s[k]->proto;
        }
        out[16] = seenSeq;
        out[17] = 0; // PS2 HUB: outras interfaces lidas, quantos relatorios vieram delas, ultimo erro da primeira
        for (k = 0; k < MAX_PADS * MAX_EXTRA; k++)
            out[17] += extraEndp[k / MAX_EXTRA][k % MAX_EXTRA] != 0;
        out[18] = extraSeq;
        out[19] = ds34pad[0].data_result;
        return;
    }
    if (port >= MAX_PADS)
        return;
    if (ds34pad[port].type == GENERIC && (ds34pad[port].status & DS34USB_STATE_RUNNING))
        ds34usb_get_data(NULL, 0, port); // reads a new report if one has come
    WaitSema(ds34pad[port].sema);
    out[0] = ds34pad[port].status;
    out[1] = ds34pad[port].type;
    out[2] = ds34pad[port].vid & 0xFF;
    out[3] = ds34pad[port].vid >> 8;
    out[4] = ds34pad[port].pid & 0xFF;
    out[5] = ds34pad[port].pid >> 8;
    out[6] = ds34pad[port].raw_len;
    out[7] = ds34pad[port].raw_seq;
    mips_memcpy(out + 8, ds34pad[port].raw, MAX_BUFFER_SIZE);
    SignalSema(ds34pad[port].sema);
}

void ds34usb_init(u8 pads)
{
    u8 pad;

    for (pad = 0; pad < MAX_PADS; pad++) {
        WaitSema(ds34pad[pad].sema);
        ds34pad[pad].enabled = (pads >> pad) & 1;
        SignalSema(ds34pad[pad].sema);
    }
}

static void rpc_thread(void *data);
static void *rpc_sf(int cmd, void *data, int size);

static SifRpcDataQueue_t rpc_que __attribute__((aligned(16)));
static SifRpcServerData_t rpc_svr __attribute__((aligned(16)));

static int rpc_buf[64] __attribute((aligned(16)));

#define DS34USB_INIT       1
#define DS34USB_GET_STATUS 2
#define DS34USB_GET_BDADDR 3
#define DS34USB_SET_BDADDR 4
#define DS34USB_SET_RUMBLE 5
#define DS34USB_SET_LED    6
#define DS34USB_GET_DATA   7
#define DS34USB_RESET      8
#define DS34USB_GET_RAW      9  // RIPPS2 build 129: Set Up A USB Pad
#define DS34USB_SET_PROFILES 10 // RIPPS2 build 129: the .pad block

#define DS34USB_BIND_RPC_ID 0x18E3878E

void rpc_thread(void *data)
{
    SifInitRpc(0);
    SifSetRpcQueue(&rpc_que, GetThreadId());
    SifRegisterRpc(&rpc_svr, DS34USB_BIND_RPC_ID, rpc_sf, rpc_buf, NULL, NULL, &rpc_que);
    SifRpcLoop(&rpc_que);
}

void *rpc_sf(int cmd, void *data, int size)
{
    switch (cmd) {
        case DS34USB_INIT:
            ds34usb_init(*(u8 *)data);
            break;
        case DS34USB_GET_STATUS:
            *(u8 *)data = ds34usb_get_status(*(u8 *)data);
            break;
        case DS34USB_GET_BDADDR:
            *(u8 *)data = ds34usb_get_bdaddr(((u8 *)data + 1), *(u8 *)data);
            break;
        case DS34USB_SET_BDADDR:
            ds34usb_set_bdaddr(((u8 *)data + 1), *(u8 *)data);
            break;
        case DS34USB_SET_RUMBLE:
            ds34usb_set_rumble(*((u8 *)data + 1), *((u8 *)data + 2), *(u8 *)data);
            break;
        case DS34USB_SET_LED:
            ds34usb_set_led(((u8 *)data + 1), *(u8 *)data);
            break;
        case DS34USB_GET_DATA:
            ds34usb_get_data((char *)data, 18, *(u8 *)data);
            break;
        case DS34USB_RESET:
            ds34usb_reset();
            break;
        case DS34USB_GET_RAW: // build 129
            ds34usb_get_raw((u8 *)data, *(u8 *)data);
            break;
        case DS34USB_SET_PROFILES: // build 129
            ds34usb_set_profiles((const u8 *)data);
            break;
        default:
            break;
    }

    return data;
}

int _start(int argc, char *argv[])
{
    int pad;
    u8 enable = 0xFF;

    if (argc > 1) {
        enable = argv[1][0];
    }

    for (pad = 0; pad < MAX_PADS; pad++) {
        ds34pad[pad].status = 0;
        ds34pad[pad].devId = -1;
        ds34pad[pad].oldled[0] = 0;
        ds34pad[pad].oldled[1] = 0;
        ds34pad[pad].oldled[2] = 0;
        ds34pad[pad].oldled[3] = 0;
        ds34pad[pad].lrum = 0;
        ds34pad[pad].rrum = 0;
        ds34pad[pad].update_rum = 1;
        ds34pad[pad].sema = -1;
        ds34pad[pad].cmd_sema = -1;
        ds34pad[pad].controlEndp = -1;
        ds34pad[pad].interruptEndp = -1;
        ds34pad[pad].outEndp = -1;
        ds34pad[pad].enabled = (enable >> pad) & 1;
        ds34pad[pad].type = 0;
        ds34pad[pad].profile = -1; // build 129
        ds34pad[pad].data_pending = 0;
        ds34pad[pad].raw_len = 0;
        ds34pad[pad].raw_seq = 0;

        ds34pad[pad].data[0] = 0xFF;
        ds34pad[pad].data[1] = 0xFF;

        mips_memset(&ds34pad[pad].data[2], 0x7F, 4);
        mips_memset(&ds34pad[pad].data[6], 0x00, 12);

        ds34pad[pad].sema = CreateMutex(IOP_MUTEX_UNLOCKED);
        ds34pad[pad].cmd_sema = CreateMutex(IOP_MUTEX_UNLOCKED);
        ds34pad[pad].data_sema = CreateMutex(IOP_MUTEX_LOCKED); // build 129: GENERIC's report completions

        if (ds34pad[pad].sema < 0 || ds34pad[pad].cmd_sema < 0 || ds34pad[pad].data_sema < 0) {
            DPRINTF("DS34USB: Failed to allocate I/O semaphore.\n");
            return MODULE_NO_RESIDENT_END;
        }
    }

    if (UsbRegisterDriver(&usb_driver) != USB_RC_OK) {
        DPRINTF("DS34USB: Error registering USB devices\n");
        return MODULE_NO_RESIDENT_END;
    }

    iop_thread_t rpc_th;

    rpc_th.attr = TH_C;
    rpc_th.thread = rpc_thread;
    rpc_th.priority = 40;
    rpc_th.stacksize = 0x800;
    rpc_th.option = 0;

    int thid = CreateThread(&rpc_th);

    if (thid > 0) {
        StartThread(thid, NULL);
        return MODULE_RESIDENT_END;
    }

    return MODULE_NO_RESIDENT_END;
}
