#ifndef MD_CART_DATA_H
#define MD_CART_DATA_H

#define MD_CART_W 256
#define MD_CART_H 170

/* Relative coordinates of the inner label area on the Mega Drive cartridge */
#define MD_LABEL_X_REL 0.1263f
#define MD_LABEL_Y_REL 0.0410f
#define MD_LABEL_W_REL 0.7461f
#define MD_LABEL_H_REL 0.7432f

extern const unsigned short md_cart_texture[256 * 170] __attribute__((aligned(64)));

#endif /* MD_CART_DATA_H */
