#ifndef SNES_CART_DATA_H
#define SNES_CART_DATA_H

#define SNES_CART_W 256
#define SNES_CART_H 166

/* Relative coordinates of the inner label area on the cartridge */
#define SNES_LABEL_X_REL 0.1498f
#define SNES_LABEL_Y_REL 0.0480f
#define SNES_LABEL_W_REL 0.7004f
#define SNES_LABEL_H_REL 0.5526f

extern const unsigned short snes_cart_texture[256 * 166] __attribute__((aligned(64)));

#endif /* SNES_CART_DATA_H */
