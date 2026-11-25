/*
 * vmc_ecc.h — Calculo e Verificacao de ECC para Virtual Memory Cards do PS2
 *
 * Implementa o algoritmo oficial de Error Correcting Code (Hamming Code)
 * do PlayStation 2 / SmartMedia SSFDC (128 bytes por bloco -> 3 bytes de ECC,
 * 4 blocos por pagina de 512 bytes + 4 bytes de preenchimento = 16 bytes spare).
 */

#ifndef PS2L_VMC_ECC_H
#define PS2L_VMC_ECC_H

#include <tamtypes.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Calcula 3 bytes de ECC para um bloco de 128 bytes de dados */
void vmc_ecc_calculate_128(const uint8_t *data128, uint8_t *ecc3);

/* Calcula a area spare completa de 16 bytes para uma pagina de 512 bytes:
 * - Bytes 0..2:   ECC do chunk 0 (0..127)
 * - Bytes 3..5:   ECC do chunk 1 (128..255)
 * - Bytes 6..8:   ECC do chunk 2 (256..383)
 * - Bytes 9..11:  ECC do chunk 3 (384..511)
 * - Bytes 12..15: 0xFF (preenchimento padrao de memoria flash apagada) */
void vmc_ecc_calculate_page(const uint8_t *page512, uint8_t *spare16);

/* Verifica e opcionalmente corrige 128 bytes de dados com base em 3 bytes de ECC.
 * Retorna:
 *  0: Integro (sem erros)
 *  1: Erro de 1 bit corrigido nos dados (data128 corrigido se nao for NULL)
 *  2: Erro de 1 bit na propria area de ECC (dados validos)
 * -1: Erro incorrigivel (multiplos bits corrompidos) */
int vmc_ecc_check_128(uint8_t *data128, const uint8_t *ecc3);

/* Verifica e opcionalmente corrige uma pagina completa de 512 bytes usando a spare area.
 * Retorna a quantidade de bits corrigidos (0 a 4), ou negativo se houver erro incorrigivel. */
int vmc_ecc_check_page(uint8_t *page512, const uint8_t *spare16);

#ifdef __cplusplus
}
#endif

#endif /* PS2L_VMC_ECC_H */
