#ifndef PS2L_OPL_SMB_H
#define PS2L_OPL_SMB_H

/* Limite seguro do buffer de argumentos do ExecPS2/LoadExecPS2 no kernel do PS2 */
#define OPL_SMB_MAX_ARGV_BYTES 256
#define OPL_SMB_MAX_ISO_LEN    160

/**
 * Resolve o caminho de OPNPS2LD.ELF relativo ao diretorio base de boot_path:
 *   <base_dir>/opl/OPNPS2LD.ELF
 * Normaliza '\\' para '/' no formato de caminhos do PS2.
 * Retorna 0 em sucesso ou -1 se boot_path for invalido/vazio.
 */
int opl_smb_resolve_elf_path(const char *boot_path, char *out_path, int max_len);

/**
 * Valida e monta o vetor argv para autolaunch SMB do OPL:
 *   argv[0] = elf_path
 *   argv[1] = iso
 *   argv[2] = gameid  (formato XXXX_NNN.NN)
 *   argv[3] = media   ("CD" ou "DVD")
 *   argv[4] = "smb"   (constante literal)
 *   argv[5] = NULL
 * Retorna 0 em sucesso ou codigo negativo em caso de erro de validacao,
 * preenchendo err_msg (se nao NULL).
 */
int opl_smb_build_argv(const char *elf_path,
                       const char *iso,
                       const char *gameid,
                       const char *media,
                       char *argv_out[6],
                       char *err_msg,
                       int err_len);

/**
 * Sincroniza as configuracoes de rede e SMB do PS2 HUB para o arquivo
 * conf_network.cfg do OPL (na pasta do OPNPS2LD.ELF e em mc0:/OPL/ se existir).
 * Retorna 0 em sucesso ou negativo se SMB nao estiver configurado/erro de I/O.
 */
int opl_smb_sync_network_cfg(const char *elf_path_opt);

/**
 * Lanca o OPL diretamente no modo autolaunch SMB para o jogo informado.
 * Nao faz fallback para outros dispositivos ou modos.
 * Retorna 0 apenas se nunca deveria retornar (execucao bem-sucedida substitui o processo),
 * ou negativo em erro (sempre com log claro; opcionalmente preenche err_out).
 */
int launch_opl_smb(const char *iso, const char *gameid, const char *media);

/* Opcao de debug (padrao 0 = desligado): pular encerramento de rede/SMB antes do ELF */
#ifndef OPL_SMB_DEBUG_SKIP_NET_SHUTDOWN
#define OPL_SMB_DEBUG_SKIP_NET_SHUTDOWN 0
#endif

/**
 * Permite ativar/desativar em runtime o skip do encerramento de rede/SMB (teste comparativo).
 */
void opl_smb_set_debug_skip_net_shutdown(int skip);

/**
 * Retorna a ultima mensagem de erro detalhada de launch_opl_smb.
 */
const char *opl_smb_last_error(void);

#endif
