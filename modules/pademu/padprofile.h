#ifndef PADPROFILE_H
#define PADPROFILE_H

// RIPPS2 build 129: PADEMU's .pad profiles (padprofile.c)
#include <ds34common.h>
#include "include/padfile.h"

#define PADEMU_PROFILES_FLAG (1 << 19) // PadEmuSettings: the .pad block follows the eight bytes of settings

// RIPPS2 build 168: an Xbox One / Series style pad (GIP: interface class FF, sub 47, protocol D0) stays dark and silent
// until it is sent the power-on packet; then it reports input as packets of kind 0x20 among others (0x03 keep-alive,
// 0x07 guide button), and only those are read
#define PAD_IS_GIP(i)     ((i)->bInterfaceClass == 0xFF && (i)->bInterfaceSubClass == 0x47 && (i)->bInterfaceProtocol == 0xD0)
#define PAD_GIP_INPUT     0x20
#define PAD_GIP_POWER_ON  {0x05, 0x20, 0x00, 0x01, 0x00}
// build 171 (freergam3r, 11/18: an Xbox One pad lit up but gave no input): some pads want more after power-on before they
// report. The One S and Elite 2 (045E:02EA, 0B00, after being used over Bluetooth) a second power packet; PDP's wired pads
// (VID 0E6F) their LED and auth packets; some PowerA pads (24C6:541A, 542A, 543A) a rumble start and stop. The protocol's
// bytes (command, 0x20 internal or 0x00, a sequence number, the payload's length, the payload), each sent once
#define PAD_GIP_S_INIT     {0x05, 0x20, 0x01, 0x0F, 0x06}
#define PAD_GIP_PDP_LED    {0x0A, 0x20, 0x01, 0x03, 0x00, 0x01, 0x14}
#define PAD_GIP_PDP_AUTH   {0x06, 0x20, 0x02, 0x02, 0x01, 0x00}
#define PAD_GIP_RUMBLE_ON  {0x09, 0x00, 0x01, 0x09, 0x00, 0x0F, 0x00, 0x00, 0x1D, 0x1D, 0xFF, 0x00, 0x00}
#define PAD_GIP_RUMBLE_OFF {0x09, 0x00, 0x02, 0x09, 0x00, 0x0F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}
#define PAD_GIP_NEEDS_S(v, p)      ((v) == 0x045E && ((p) == 0x02EA || (p) == 0x0B00))
#define PAD_GIP_NEEDS_PDP(v, p)    ((v) == 0x0E6F)
#define PAD_GIP_NEEDS_RUMBLE(v, p) ((v) == 0x24C6 && ((p) == 0x541A || (p) == 0x542A || (p) == 0x543A))

extern pad_def_t padProfiles[PAD_DEFS_MAX];
extern int padProfileCount;
extern unsigned char padGameMap[PAD_B_COUNT]; // build 165: the in-game menu changes them (pademu_control)
extern int padGameMapOn;

void padProfilesLoad(const unsigned char *block);                                          // NULL: none
int padProfileFind(unsigned vid, unsigned pid);                                             // the profile's index, or -1
void padProfileDecode(int def, const unsigned char *report, int len, struct ds2report *ds2); // a report to the DS2's
void padGameMapApply(struct ds2report *ds2);                                                // the game's button map

#endif
