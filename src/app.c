#include "app.h"
#include "fs/hdd_manager.h"
#include "games/covers_mgr.h"
#include "games/mx4sio_auto.h"
#include "games/save_icon.h"
#include "games/scan.h"
#include "games/emu_manager.h"
#include "gfx/gfx.h"
#include "gfx/splash.h"
#include "gfx/theme.h"
#include "gfx/ui_data.h"
#include "input/pad.h"
#include "net/update.h"
#include "net/net_manager.h"
#include "net/smb_manager.h"
#include "net/hublink_server.h"
#include "ui/screens.h"
#include "ui/games.h"
#include "ui/intro.h"
#include "util/i18n.h"
#include "util/ini.h"
#include "util/log.h"
#include "util/watchdog.h"
#include "util/sysinfo.h"

#include <libpad.h>
#include <stdio.h>
#include <time.h>
#include "util/boottime.h"

static AppState s_app;
static float s_auto_hdd_timer = 0.0f;
static HddState s_hdd_last_state = HDD_STATE_IDLE;
static SmbState s_smb_last_state = SMB_STATE_OFF;

/* Nomes dos passos para o vigia (strings constantes: o vigia guarda o ponteiro) */
static const char *const s_step_update[] = {
    "update Hub", "update Jogos", "update Emuladores", "update Apps", "update Loja", "update Downloads",
    "update Configuracoes", "update Gerenciador de Arquivos", "update Utilidades", "update Editor de Texto",
    "update Assistente", "update Midia", "update HUB Link", "update Servidor FTP", "update Atualizacao"};
static const char *const s_step_draw[] = {
    "draw Hub", "draw Jogos", "draw Emuladores", "draw Apps", "draw Loja", "draw Downloads",
    "draw Configuracoes", "draw Gerenciador de Arquivos", "draw Utilidades", "draw Editor de Texto",
    "draw Assistente", "draw Midia", "draw HUB Link", "draw Servidor FTP", "draw Atualizacao"};
#define STEP_N ((int)(sizeof(s_step_update) / sizeof(s_step_update[0])))

void app_init(void) {
  watchdog_start();
  sysinfo_log_boot();
  s_app.screen = SCREEN_HOME;
  s_app.accent_index = 0;
  s_auto_hdd_timer = 0.0f;
  s_hdd_last_state = HDD_STATE_IDLE;
  s_smb_last_state = SMB_STATE_OFF;

  /* Lazy Load: HDD e Rede NÃO são inicializados de forma bloqueante no boot!
   * O boot agora acontece em milissegundos. */
  smb_manager_init();
  theme_init();
  boot_mark("temas");
  save_icon_init();

  hub_init();
  boot_mark("tela inicial");
  /* Tela de entrada (ui/intro.c) so entre a varredura de jogos e a de emuladores: hub_init/theme_init ja mandaram
   * suas texturas e nada daqui ate intro_stop desenha. Ela so roda quando esta thread dorme no disco. */
  intro_start();
  clock_t t_scan = clock();
  log_info("Jogos: varredura inicio");
  games_init();
  log_info("Jogos: varredura fim (%d jogos, %u ms)", games_get_count(PLATFORM_ALL),
           (unsigned)((clock() - t_scan) * 1000 / CLOCKS_PER_SEC));
  boot_mark("jogos");
  intro_set_stage(1);
  clock_t t_emu = clock();
  emulators_init();
  log_info("Emuladores: varredura fim (%d consoles, %d ROMs, %u ms)", emu_get_console_count(), emu_boot_rom_total(),
           (unsigned)((clock() - t_emu) * 1000 / CLOCKS_PER_SEC));
  boot_mark("emuladores");
  intro_stop();
  utilities_init();
  text_editor_init();
  downloads_init();
  wizard_init();
  /* Gerenciador e Configuracoes leem pastas e o Neutrino: ficam para a primeira vez que a tela abrir (app_goto) */
  boot_mark("outras telas");

  LauncherConfig *cfg = ini_get();
  if (cfg && !cfg->wizard_completed) {
    s_app.screen = SCREEN_WIZARD;
    log_info("App: Primeiro boot detectado. Iniciando Assistente de Configuracao.");
  }

  if (cfg && (cfg->cover_download || (cfg->smb_server[0] && cfg->smb_share[0]))) {
    net_manager_ensure_started();
  }
  hublink_background_apply(); /* "HUB Link sempre ligado": o celular ja encontra o PS2 no menu */
  boot_mark("rede (pedido) e HUB Link");

  log_info("App: inicializacao instantanea concluida (HDD e Rede em modo Lazy "
           "Load)");
}

AppState *app_state(void) { return &s_app; }

void app_goto(ScreenId id) {
  log_info("Ecra: %d -> %d", (int)s_app.screen, (int)id);
  if (s_app.screen == SCREEN_STORE && id != SCREEN_STORE) {
    store_cleanup();
  }
  if (s_app.screen == SCREEN_HUBLINK && id != SCREEN_HUBLINK) {
    LauncherConfig *hc = ini_get();
    if (!(hc && hc->hublink_always))
      hublink_server_stop(); /* fora da tela, o PS2 nao fica aberto na rede (a nao ser com "sempre ligado") */
  }
  if (s_app.screen == SCREEN_GAMES && id != SCREEN_GAMES && g_games_diag) {
    g_games_diag = 0;
    log_info("Jogos: modo diagnostico desligado");
  }
  int from_ftp = (s_app.screen == SCREEN_FTP && id != SCREEN_FTP);
  s_app.screen = id;
  if (from_ftp)
    ftp_screen_leave(); /* fecha as portas e le os jogos de novo se algo mudou */

  if (id == SCREEN_STORE) {
    net_manager_ensure_started();
    store_init();
  } else if (id == SCREEN_GAMES) {
    /* Cada etapa registra inicio e fim no log (launcher.log): se o console travar, a ultima
     * linha "inicio" sem "fim" mostra onde. Segurar L1 ao entrar pula rede/capas/SMB/icones. */
    g_games_diag = pad_held(PAD_L1) ? 1 : 0; /* L1 segurado junto com o botao que abriu a tela */
    if (g_games_diag) {
      log_info("Jogos: modo diagnostico (L1) - sem rede, capas, SMB e icones");
    } else {
      clock_t t0 = clock();
      log_info("Jogos: rede inicio");
      net_manager_ensure_started();
      log_info("Jogos: rede fim (%u ms)", (unsigned)((clock() - t0) * 1000 / CLOCKS_PER_SEC));
      LauncherConfig *c = ini_get();
      if (c && c->cover_download)
        covers_emu_session_clear(NULL);
      /* Capas: um pedido so por entrada, depois do teste do L1. Na 1.0.85 games_enter_normal tambem pedia:
       * a conferencia rodava duas vezes com o download ligado e nao respeitava o modo diagnostico.
       * Jogos PS2: confere a pasta COVER sempre, com ou sem download. Modo emulador: so com ele ligado. */
      if (!games_is_emulator_mode() || (c && c->cover_download)) {
        t0 = clock();
        log_info("Jogos: capas inicio");
        covers_start_downloader();
        log_info("Jogos: capas fim (%u ms)", (unsigned)((clock() - t0) * 1000 / CLOCKS_PER_SEC));
      }
      if (!games_is_emulator_mode()) {
        if (c && c->smb_server[0] && c->smb_share[0] && smb_manager_get_state() == SMB_STATE_OFF) {
          t0 = clock();
          log_info("Jogos: SMB inicio");
          smb_manager_connect();
          log_info("Jogos: SMB fim (%u ms)", (unsigned)((clock() - t0) * 1000 / CLOCKS_PER_SEC));
        }
      }
    }
    log_info("Jogos: tela pronta (%d jogos)", games_get_count(PLATFORM_ALL));
  } else if (id == SCREEN_FILEMANAGER) {
    static int s_files_ready = 0;
    if (!s_files_ready) {
      s_files_ready = 1;
      filemanager_init();
    }
    filemanager_diag_reset();
    watchdog_step_main("Gerenciador: entrada rede");
    log_info("Gerenciador: rede inicio");
    net_manager_ensure_started();
    log_info("Gerenciador: rede fim");
    LauncherConfig *c = ini_get();
    if (c && c->smb_server[0] && c->smb_share[0] && smb_manager_get_state() == SMB_STATE_OFF) {
      watchdog_step_main("Gerenciador: entrada SMB");
      log_info("Gerenciador: SMB inicio");
      smb_manager_connect();
      log_info("Gerenciador: SMB fim");
    }
    log_info("Gerenciador: entrada pronta (esq=%s dir=%s)", filemanager_pane_path(0), filemanager_pane_path(1));
  } else if (id == SCREEN_EMULATORS) {
    emulators_init();
  } else if (id == SCREEN_DOWNLOADS) {
    downloads_init();
    net_manager_ensure_started();
  } else if (id == SCREEN_SETTINGS) {
    static int s_settings_ready = 0;
    if (!s_settings_ready) {
      s_settings_ready = 1;
      settings_init();
    }
    settings_video_sync(); /* uma escolha de resolucao que nao foi aplicada nao fica na lista */
    net_manager_ensure_started();
  } else if (id == SCREEN_WIZARD) {
    wizard_init();
  } else if (id == SCREEN_MEDIA) {
    hms_init();
  } else if (id == SCREEN_HUBLINK) {
    hublink_init();
  } else if (id == SCREEN_FTP) {
    ftp_screen_init();
  } else if (id == SCREEN_UPDATE) {
    update_screen_init();
  }
}

unsigned app_accent(void) { return theme_accent(); }

/* Rede de seguranca de video.
 * Um modo HD/VGA que a TV nao aceita deixa a tela preta, mas o programa continua rodando:
 * por isso a confirmacao precisa ser um gesto deliberado do usuario (START), e nao um timer.
 * O launcher.ini so recebe modo confirmado: sem resposta em VCONFIRM_SECS, volta ao que estava gravado. Ate a
 * 1.0.86 o modo novo era gravado antes do START e a falta de resposta gravava 480i por cima do 720p. */
#define VCONFIRM_SECS 30.0f /* adaptadores HDMI levam alguns segundos so para mostrar a imagem */
static float s_vconfirm_timer = -1.0f; /* < 0: inativo */

static void video_confirm_start(void) {
  s_vconfirm_timer = 0.0f;
  log_info("App: aguardando confirmacao (START) do modo de video %d", gfx_get_video_mode());
}

void app_video_keep(int mode) {
  LauncherConfig *cfg = ini_get();
  s_vconfirm_timer = -1.0f;
  if (!cfg)
    return;
  cfg->video_mode = mode;
  if (!GFX_VIDEO_IS_SD(mode))
    cfg->video_ok = mode;
  cfg->boot_video_pending = 0;
  ini_save(cfg);
  settings_video_sync();
  log_info("App: modo de video %d gravado", mode);
}

void app_video_change(int mode) {
  gfx_set_video_mode(mode);
  if (GFX_VIDEO_IS_SD(mode))
    app_video_keep(mode);
  else
    video_confirm_start();
}

int app_video_confirm_active(void) { return s_vconfirm_timer >= 0.0f; }

/* Modo para onde a falta de resposta volta: o gravado ou, se o gravado e o proprio modo sem confirmacao (boot
 * com launcher.ini editado a mao), Auto (480i/576i) */
static int video_fallback_mode(void) {
  LauncherConfig *cfg = ini_get();
  int cur = gfx_get_video_mode();
  return (cfg && cfg->video_mode != cur) ? cfg->video_mode : 6;
}

/* Retorna 1 enquanto a confirmacao estiver ativa (a entrada das telas fica bloqueada). */
static int video_confirm_tick(float dt) {
  if (s_vconfirm_timer < 0.0f)
    return 0;
  s_vconfirm_timer += dt;
  /* START ou X confirmam; ignora o primeiro 1 s para nao aproveitar um toque antigo */
  if (s_vconfirm_timer >= 1.0f && (pad_pressed(PAD_START) || pad_pressed(PAD_CROSS))) {
    log_info("App: modo de video %d confirmado pelo usuario.", gfx_get_video_mode());
    app_video_keep(gfx_get_video_mode());
    return 1;
  }
  int cancel = s_vconfirm_timer >= 1.0f && pad_pressed(PAD_CIRCLE);
  if (cancel || s_vconfirm_timer >= VCONFIRM_SECS) {
    LauncherConfig *cfg = ini_get();
    int back = video_fallback_mode();
    s_vconfirm_timer = -1.0f;
    log_warn("App: modo de video %d %s -> voltando para o modo %d", gfx_get_video_mode(),
             cancel ? "recusado" : "sem resposta", back);
    gfx_set_video_mode(back);
    if (cfg && (cfg->video_mode != back || cfg->boot_video_pending)) {
      cfg->video_mode = back;
      cfg->boot_video_pending = 0;
      ini_save(cfg);
    }
    settings_video_sync();
  }
  return 1;
}

static void video_confirm_draw(void) {
  if (s_vconfirm_timer < 0.0f)
    return;
  int gw = gfx_w(), gh = gfx_h();
  int left = (int)(VCONFIRM_SECS - s_vconfirm_timer + 0.99f);
  char l1[96], l3[96];
  snprintf(l1, sizeof(l1), "Modo de video: %s", gfx_video_mode_name(gfx_get_video_mode()));
  const char *l2 = "Aperte START para SALVAR este modo";
  if (gw < 1000)
    snprintf(l3, sizeof(l3), "O: voltar agora | sem resposta, volta em %d s", left);
  else
    snprintf(l3, sizeof(l3), "O: voltar agora   |   sem resposta, volta para %.40s em %d s",
             gfx_video_mode_name(video_fallback_mode()), left);
  int bh = gh / 5;
  if (bh < 112)
    bh = 112;
  int by = (gh - bh) / 2;
  gfx_rect(0, by, gw, bh, 0x101018);
  gfx_rect(0, by, gw, 3, 0xFFD60A);
  gfx_rect(0, by + bh - 3, gw, 3, 0xFFD60A);
  const char *lines[3] = {l1, l2, l3};
  const unsigned cols[3] = {0xFFFFFF, 0xFFD60A, 0xB8C2D6};
  for (int i = 0; i < 3; i++) {
    const gfx_font *f = (i == 2 && gw < 1000) ? &gfx_font_mono : &gfx_font_ui;
    gfx_text(f, (gw - gfx_text_width(f, lines[i])) / 2, by + bh / 2 - 42 + i * 30, lines[i], cols[i]);
  }
}

void app_tick(float dt) {
  theme_tick(dt);
  covers_tick(dt);
  LauncherConfig *cfg = ini_get();

  /* Pulso de vida: se continuar no log depois da TV apagar, o programa esta vivo (problema de sinal) */
  watchdog_main_tick();
  watchdog_step_main("app_tick inicio");
  static float s_alive_t = 0.0f, s_alive_next = 10.0f;
  static unsigned s_alive_frames = 0;
  s_alive_t += dt;
  s_alive_frames++;
  if (s_alive_t >= s_alive_next) {
    s_alive_next += 10.0f;
    int held = 0;
    int owner = watchdog_sio2_owner(&held);
    char mem[96];
    sysinfo_mem_line(mem, sizeof(mem));
    log_info("Vida: t=%ds tela=%d quadros=%u modo=%d SIO2=%d(%ds) %s", (int)s_alive_t, (int)s_app.screen,
             s_alive_frames, gfx_get_video_mode(), owner, owner >= 0 ? held : 0, mem);
  }

  /* Atalho de emergencia: L2+R2+SELECT segurados ~2 s em qualquer tela -> 480p, gravado no ini.
   * Cobre a TV que perde a imagem no meio do uso, quando as saidas do boot ja nao ajudam. */
  static float s_emerg_held = 0.0f;
  if (pad_held(PAD_L2) && pad_held(PAD_R2) && pad_held(PAD_SELECT) && !pad_held(PAD_START | PAD_L1 | PAD_R1)) {
    s_emerg_held += dt;
    if (s_emerg_held >= 2.0f) {
      s_emerg_held = -1000.0f; /* dispara uma vez ate soltar */
      /* O 480p sai sempre em YPbPr: num console em RGB ele tambem fica sem imagem, entao volta para 480i/576i */
      int safe = gfx_console_rgb() ? 6 : 2;
      log_warn("Video: atalho de emergencia -> modo %d (modo anterior %d)", safe, gfx_get_video_mode());
      gfx_set_video_mode(safe);
      app_video_keep(safe); /* pedido pelo usuario: o proximo boot abre assim sem perguntar */
      return;
    }
  } else {
    s_emerg_held = 0.0f;
  }

  /* 0. Rede de seguranca de video: boot em modo HD/VGA que nunca foi confirmado (main.c) */
  static int s_boot_confirm_checked = 0;
  if (!s_boot_confirm_checked) {
    s_boot_confirm_checked = 1;
    if (cfg && cfg->boot_video_pending && !GFX_VIDEO_IS_SD(gfx_get_video_mode()))
      video_confirm_start();
  }
  if (video_confirm_tick(dt))
    return;

  /* 1. Timer de inicialização automática do HDD (Modo Auto: 1.5s após o boot)
   */
  if (cfg && cfg->hdd_mode == HDD_MODE_AUTO) {
    if (s_auto_hdd_timer >= 0.0f) {
      s_auto_hdd_timer += dt;
      if (s_auto_hdd_timer >= 1.5f) {
        log_info(
            "App: Timer auto HDD (1.5s) expirou. Solicitando carga do HDD...");
        hdd_manager_request_load();
        s_auto_hdd_timer = -1.0f; /* Marcador de disparado */
      }
    }
  }

  /* 1b. MX4SIO: carga do driver depois que a tela abriu e jogos do cartao quando ele aparece */
  mx4sio_auto_tick(dt);

  /* 2. Detecção de transição de estado do HDD na Thread Principal (UI Safe) */
  HddState cur_hdd = hdd_manager_get_state();
  if (s_hdd_last_state != HDD_STATE_READY && cur_hdd == HDD_STATE_READY) {
    log_info("App: HDD transitou para READY! Disparando games_scan_hdd_only() "
             "na thread principal...");
    games_scan_hdd_only();
    emu_manager_storage_changed();
    LauncherConfig *c = ini_get();
    if (c && c->cover_download) {
      covers_emu_session_clear(NULL);
      covers_start_downloader();
    }
  }
  s_hdd_last_state = cur_hdd;

  /* 3. Detecção de transição de estado do SMB na Thread Principal (UI Safe) */
  SmbState cur_smb = smb_manager_get_state();
  if (s_smb_last_state != SMB_STATE_CONNECTED &&
      cur_smb == SMB_STATE_CONNECTED) {
    log_info("App: SMB transitou para CONNECTED! Disparando "
             "games_scan_smb_only() na thread principal...");
    games_scan_smb_only();
    emu_manager_storage_changed();
    LauncherConfig *c = ini_get();
    if (c && c->cover_download) {
      covers_emu_session_clear(NULL);
      covers_start_downloader();
    }
  }
  s_smb_last_state = cur_smb;

  /* 4. Transição de estado de Rede para CONNECTED: dispara SMB e download se configurado */
  static int s_net_last_connected = 0, s_covers_wait = 0;
  int cur_net = net_manager_is_connected();
  if (!s_net_last_connected && cur_net) {
    LauncherConfig *c = ini_get();
    if (c && c->smb_server[0] && c->smb_share[0]) {
      if (smb_manager_get_state() == SMB_STATE_OFF) {
        log_info("App: Rede conectada! Disparando conexao SMB automatica...");
        smb_manager_connect();
      }
    }
    if (c && c->update_auto) {
      update_check_start(); /* o aviso aparece na tela inicial, se houver versao nova */
    }
    s_covers_wait = 1;
  }
  if (s_covers_wait) { /* as capas esperam essa pergunta curta: uma conexao segura por vez */
    UpdStatus us;
    update_status(&us);
    if (us.state != UPD_CHECKING) {
      s_covers_wait = 0;
      LauncherConfig *c = ini_get();
      if (c && c->cover_download) {
        covers_emu_session_clear(NULL);
        covers_network_ready();
      }
    }
  }
  s_net_last_connected = cur_net;

  /* HUB Link fora da tela dele: varrer de novo e "Jogar" pedidos pelo celular rodam aqui, na thread principal */
  if (!update_busy()) /* com arquivos do HUB sendo trocados, o celular nao abre jogo */
    hublink_background_tick();

  /* START em qualquer tela secundária retorna ao Hub inicial. Com um teclado ou aviso aberto, START e dele: ate a
   * 1.0.87 a dica dizia "START OK" ou "START Salvar" e o HUB voltava ao inicio com o texto por confirmar. */
  int start_taken = (s_app.screen == SCREEN_SETTINGS && settings_uses_start()) ||
                    (s_app.screen == SCREEN_UTILITIES && utilities_uses_start()) ||
                    (s_app.screen == SCREEN_GAMES && games_uses_start()) ||
                    (s_app.screen == SCREEN_FTP && ftp_screen_uses_start()) ||
                    (s_app.screen == SCREEN_UPDATE && update_screen_uses_start());
  if (pad_pressed(PAD_START) && !start_taken && s_app.screen != SCREEN_HOME &&
      s_app.screen != SCREEN_TEXT_EDITOR &&
      s_app.screen != SCREEN_FILEMANAGER &&
      s_app.screen != SCREEN_WIZARD &&
      s_app.screen != SCREEN_MEDIA) {
    app_goto(SCREEN_HOME);
    return;
  }

  if ((int)s_app.screen >= 0 && (int)s_app.screen < STEP_N)
    watchdog_step_main(s_step_update[s_app.screen]);
  switch (s_app.screen) {
  case SCREEN_HOME:
    hub_update(dt);
    break;
  case SCREEN_GAMES:
    games_update(dt);
    break;
  case SCREEN_EMULATORS:
    emulators_update(dt);
    break;
  case SCREEN_FILEMANAGER:
    filemanager_update(dt);
    break;
  case SCREEN_UTILITIES:
    utilities_update(dt);
    break;
  case SCREEN_TEXT_EDITOR:
    text_editor_update(dt);
    break;
  case SCREEN_STORE:
    store_update(dt);
    break;
  case SCREEN_DOWNLOADS:
    downloads_update(dt);
    break;
  case SCREEN_SETTINGS:
    settings_update(dt);
    break;
  case SCREEN_WIZARD:
    wizard_update(dt);
    break;
  case SCREEN_MEDIA:
    hms_update(dt);
    break;
  case SCREEN_HUBLINK:
    hublink_update(dt);
    break;
  case SCREEN_FTP:
    ftp_screen_update(dt);
    break;
  case SCREEN_UPDATE:
    update_screen_update(dt);
    break;
  default:
    hub_update(dt);
    break;
  }
}

void app_draw(void) {
  if ((int)s_app.screen >= 0 && (int)s_app.screen < STEP_N)
    watchdog_step_main(s_step_draw[s_app.screen]);
  switch (s_app.screen) {
  case SCREEN_HOME:
    hub_draw();
    break;
  case SCREEN_GAMES:
    games_draw();
    break;
  case SCREEN_EMULATORS:
    emulators_draw();
    break;
  case SCREEN_FILEMANAGER:
    filemanager_draw();
    break;
  case SCREEN_UTILITIES:
    utilities_draw();
    break;
  case SCREEN_TEXT_EDITOR:
    text_editor_draw();
    break;
  case SCREEN_STORE:
    store_draw();
    break;
  case SCREEN_DOWNLOADS:
    downloads_draw();
    break;
  case SCREEN_SETTINGS:
    settings_draw();
    break;
  case SCREEN_WIZARD:
    wizard_draw();
    break;
  case SCREEN_MEDIA:
    hms_draw();
    break;
  case SCREEN_HUBLINK:
    hublink_draw();
    break;
  case SCREEN_FTP:
    ftp_screen_draw();
    break;
  case SCREEN_UPDATE:
    update_screen_draw();
    break;
  default:
    hub_draw();
    break;
  }
  mx4sio_auto_draw();
  video_confirm_draw();
}
