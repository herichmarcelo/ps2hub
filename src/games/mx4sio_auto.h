#ifndef PS2L_MX4SIO_AUTO_H
#define PS2L_MX4SIO_AUTO_H

/* MX4SIO depois do boot: carrega o driver, procura o cartao SD sem parar a tela e, quando ele aparece, junta os
 * jogos dele a lista. O resultado fica em launcher.ini (mx4sio_auto, ver util/ini.h). */

/* Chamar uma vez por quadro, na tarefa principal */
void mx4sio_auto_tick(float dt);

/* Aviso na tela enquanto os jogos do cartao sao lidos */
void mx4sio_auto_draw(void);

/* Antes de abrir um jogo ou programa: se a tentativa desta sessao ainda nao tinha resultado, ela nao travou */
void mx4sio_auto_settle(void);

#endif
