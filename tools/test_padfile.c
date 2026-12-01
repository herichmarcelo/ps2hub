#include <stdio.h>
#include <string.h>
#include <assert.h>
#include "../src/input/padfile.h"

static const char *sample_pad =
    "# USB Gamepad Test\r\n"
    "[Device]\r\n"
    "format=1\r\n"
    "name=USB Gamepad\r\n"
    "decoder=generic\r\n"
    "offset=0\r\n"
    "[Buttons]\r\n"
    "cross=b0.0\r\n"
    "circle=b0.1\r\n"
    "square=b0.2\r\n"
    "triangle=b0.3\r\n"
    "l1=b0.4\r\n"
    "r1=b0.5\r\n"
    "l2=b0.6\r\n"
    "r2=b0.7\r\n"
    "select=b1.0\r\n"
    "start=b1.1\r\n"
    "l3=b1.2\r\n"
    "r3=!b1.3\r\n"
    "[Axes]\r\n"
    "dpad=hat2\r\n"
    "lx=a3\r\n"
    "ly=a4\r\n"
    "rx=a5\r\n"
    "ry=a6-\r\n"
    "deadzone=12\r\n"
    "[Rumble]\r\n"
    "rumble=off\r\n"
    "led=off\r\n"
    "init=off\r\n";

static const char *sample_game =
    "format=1\n"
    "cross=circle\n"
    "circle=cross\n"
    "select=none\n";

int main(void)
{
    printf("=== Teste Unitario do Formato .pad (RIPPS2 Core) ===\n");

    /* 1. Validação estrita de tamanhos */
    printf("[1/6] Validando tamanhos das estruturas...\n");
    printf("  sizeof(pad_def_t): %zu bytes (PAD_DEF_SIZE: %d)\n", sizeof(pad_def_t), PAD_DEF_SIZE);
    assert(sizeof(pad_def_t) == PAD_DEF_SIZE);
    assert(PAD_BLOCK_SIZE == 180);

    /* 2. Validação do parser de nome de arquivo (padFileId) */
    printf("[2/6] Validando padFileId...\n");
    unsigned vid = 0, pid = 0;
    assert(padFileId("046D_C216.pad", &vid, &pid) == 0);
    assert(vid == 0x046D && pid == 0xC216);
    assert(padFileId("invalid_file.txt", &vid, &pid) != 0);

    /* 3. Parser ASCII chave=valor (padDefParse) */
    printf("[3/6] Testando padDefParse...\n");
    pad_def_t def;
    char err[96];
    assert(padDefParse(sample_pad, strlen(sample_pad), vid, pid, &def, err, sizeof(err)) == 0);
    assert(def.vid == 0x046D && def.pid == 0xC216);
    assert(def.deadzone == 12);
    assert(def.hat == 2);
    assert(def.axis[PAD_AX_LX] == 3);
    assert(def.axis[PAD_AX_RY] == (6 | PAD_AXIS_INVERT));

    /* 4. Parser do mapa de jogo (padMapParse) */
    printf("[4/6] Testando padMapParse...\n");
    unsigned char map[PAD_B_COUNT];
    assert(padMapParse(sample_game, strlen(sample_game), map, err, sizeof(err)) == 0);
    assert(map[PAD_B_CROSS] == PAD_B_CIRCLE);
    assert(map[PAD_B_CIRCLE] == PAD_B_CROSS);
    assert(map[PAD_B_SELECT] == 0xFE); /* none */
    assert(!padMapIsSame(map));

    /* 5. Empacotamento e desempacotamento de bloco (180 bytes) */
    printf("[5/6] Testando padBlockPack e padBlockUnpack (180 bytes)...\n");
    unsigned char block[PAD_BLOCK_SIZE];
    assert(padBlockPack(&def, 1, map, block) == 180);
    assert(block[0] == 'P' && block[1] == 'D');
    assert(block[2] == 1 && block[3] == 1);

    pad_def_t back[PAD_DEFS_MAX];
    unsigned char map_back[PAD_B_COUNT];
    int count = 0;
    assert(padBlockUnpack(block, sizeof(block), back, &count, map_back) == 0);
    assert(count == 1);
    assert(back[0].vid == def.vid && back[0].pid == def.pid);
    assert(memcmp(map, map_back, sizeof(map)) == 0);

    /* 6. Decodificação em tempo real (padTranslate e padApplyMap) */
    printf("[6/6] Testando padTranslate e padApplyMap...\n");
    unsigned char report[8] = {
        0x01, /* b0.0 = CROSS */
        0x00, /* b1.3 = R3 is inverted (!b1.3), so 0 means pressed */
        2,    /* hat = 2 (Right) */
        128,  /* lx = 128 (centro) */
        128,  /* ly = 128 (centro) */
        128,  /* rx = 128 (centro) */
        0     /* ry = 0 (inverted -> 255) */
    };
    unsigned short buttons = 0xFFFF;
    unsigned char axes[4] = {0};
    padTranslate(&def, report, sizeof(report), &buttons, axes);

    /* Em PS2 buttons sao active-low: bit 0 quando pressionado */
    assert(!(buttons & (1 << PAD_B_CROSS)));
    assert(!(buttons & (1 << PAD_B_R3)));
    assert(!(buttons & (1 << PAD_B_RIGHT)));
    assert(axes[PAD_AX_LX] == 128);
    assert(axes[PAD_AX_RY] == 255);

    /* Aplicando o remapeamento de jogo: CROSS vira CIRCLE */
    unsigned short remapped = padApplyMap(buttons, map);
    assert(remapped & (1 << PAD_B_CROSS)); /* CROSS nao esta mais pressionado */
    assert(!(remapped & (1 << PAD_B_CIRCLE))); /* CIRCLE esta pressionado! */

    printf("=== TODOS OS 6 TESTES PASSARAM COM SUCESSO (100%%) ===\n");
    return 0;
}
