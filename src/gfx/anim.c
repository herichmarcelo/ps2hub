#include "gfx/anim.h"

#include <math.h>

void anim_approach(float *value, float target, float dt, float duration_s)
{
    float k;

    if (duration_s < 0.001f) {
        *value = target;
        return;
    }
    /* Após ~duration_s o valor fica a ~98% do alvo. */
    k = 1.0f - powf(0.02f, dt / duration_s);
    if (k > 1.0f)
        k = 1.0f;
    *value += (target - *value) * k;
}
