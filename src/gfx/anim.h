#ifndef PS2L_ANIM_H
#define PS2L_ANIM_H

/* Aproxima value de target em ~duration_s (exponencial suave ~150 ms). */
void anim_approach(float *value, float target, float dt, float duration_s);

#endif
