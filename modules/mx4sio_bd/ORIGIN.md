# De onde veio este driver

Copia de `modules/mx4sio_bd` do RiptOPL (NathanNeurotic, commit
`bf43b04b5c30ed67f88faf475f826d6650081a4e`), que por sua vez parte do PS2SDK. Licenca: AFL-2.0 (LICENSE).

O PS2 HUB passou a embutir este driver (launcher.elf e BOOT.ELF) na 1.0.87, no lugar do
`mx4sio_bd.irx` do PS2SDK da imagem de compilacao, que era o usado ate a 1.0.86.

Mudancas do PS2 HUB, marcadas com "PS2 HUB" no codigo:

- `src/sio2man_hook.c`: a trava do barramento vem da tabela 1.2 do sio2man (funcoes 46 e 50), e nao da 2.7 (23 e 26).
  O `mmceman` troca so as da 1.2; pela 2.7 os dois drivers usariam o barramento ao mesmo tempo
  (`docs/sources.md`, "MX4SIO e MMCE no mesmo console"). Vale quando o `mmceman` entra primeiro.
- `src/mx4sio.c`: depois de 15 buscas sem cartao, procura a cada 5 s em vez de 1 s. Cada busca ocupa o barramento, e
  o controle perde toques curtos nessa hora.

Fora isso os arquivos sao iguais aos do RiptOPL.

O texto original do RiptOPL segue abaixo, sem mudancas. Os testes que ele cita ficam no repositorio dele.

---

# MX4SIO driver provenance

Source: ps2dev/ps2sdk, commit `2c670453980fcc3fe46ead6399b730b12c8556eb`,
`iop/sio/mx4sio_bd/src`. Copyright notices are retained; license: AFL-2.0 (LICENSE).

The runtime changes are the three retry corrections from PS2HomeDeveloper's
[ps2dev/ps2sdk#936](https://github.com/ps2dev/ps2sdk/pull/936), head
`a67be52bb285dd72998c86aba476d5fa3c516c57`:

- Advance the read sector by the completed sectors alongside the buffer.
- Pass the remaining count to the write begin/ACMD23 pre-erase hint.
- Advance the write sector by the completed sectors alongside the buffer.

The successful full-transfer path and public API are unchanged. Makefile is a
local adaptation for installed SDKs and separate full/mini object directories.
RiptOPL also defines local ps2build targets; release and debug builds both embed
these sources, replacing the SDK binary. This does not replace POPStarter's
separate BDM Assault binaries or an externally installed Neutrino runtime.

Remove this temporary vendor once all supported build images/packages carry
these corrections and the retry regression passes against their source.
Host fault injection and target compilation do not establish SD-card/console
acceptance. Use a disposable VMC with backups for real-card save/readback testing.


Build portability adjustments: use SDK u32 for WaitEventFlag result storage,
and guard GCC optimization pragmas from Clang. No casts hide pointer-type errors.

A local data-integrity correction also moves the transmit ISR's completed-sector
count after the card's accepted token and programming completion. Rejected or
unprogrammed sectors stay in the retry range. This is an additional fix beyond
upstream #936. The regression compiles the production ISR, write transfer and
retry chain, covering first/middle/last rejection and programming timeouts.
Additional local bounds/ownership fixes: read the 18-byte CSD+CRC response into
a temporary buffer and copy only its 16 CSD bytes; restore the caller's bit
order on every nonzero write return, using the original buffer/count. Tests use
the real reversal routine and verify original caller bytes after all outcomes.

Unaligned buffers: port of Rick Gaiser's ps2dev/ps2sdk#959 (commit
`3e59cc2077236a196ee7716604a40a39bb537293`, merged as `87e6ae9b931dfcdbb2e383ad074487bf9d25d002`).
Reads and writes with a buffer that is not word aligned go one sector at a
time through an aligned bounce buffer; the alignment test casts through
`uintptr_t` so the host harnesses build on 64-bit hosts.

Card detect unmount order (local): `sd_detect()` used to call `bdm_disconnect_bd()` while it still
held the SIO2 lock. The unmount takes the filesystem lock, and a file operation holds that lock
while it waits for the SIO2 lock, so a failed card check at that moment left both waiting forever
(and the pads, which share SIO2, with them). The disconnect now runs after the unlock.
Test: `.github/scripts/test_mx4sio_detect_unlock.py`.

Card left in the middle of a read (PS2 HUB, 2026-12-29): `spisd_init_card()` sends CMD12 when CMD0 gets an answer that is
neither idle (0x01) nor empty (0xFF). Leaving a game resets the IOP but not the card, which may still be in a CMD18 read.
Host test with a simulated card: `sh tools/mx4sio_teste/rodar.sh`. Not proven on the console yet.
