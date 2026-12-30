/* Funcoes do PS2 que o assistente chama. As de desenho ficam sem existir: o teste nao desenha. */
#include <stdint.h>
void sound_play(int id, int vol) {}
void log_info(const char *f, ...) {}
void log_warn(const char *f, ...) {}
void log_error(const char *f, ...) {}
int pad_pressed(uint32_t m) { return 0; }
void usb_pad_mgr_set_learn(int on) {}
int usb_pad_mgr_reload_profiles(void) { return 0; }
const char *usb_pad_mgr_get_pads_dir(void) { return "/nada"; }
int sio2_path_uses_bus(const char *p) { return 0; }
void sio2_lock(void) {}
void sio2_unlock(void) {}
int pad_art_button(int f) { return f < 16 ? f : -1; }
