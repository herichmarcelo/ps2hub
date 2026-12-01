#include "app.h"
#include "fs/hdd_manager.h"
#include "games/covers_mgr.h"
#include "games/save_icon.h"
#include "games/scan.h"
#include "gfx/gfx.h"
#include "gfx/splash.h"
#include "gfx/theme.h"
#include "gfx/ui_data.h"
#include "input/pad.h"
#include "net/net_manager.h"
#include "net/smb_manager.h"
#include "ui/screens.h"
#include "ui/games.h"
#include "util/i18n.h"
#include "util/ini.h"
#include "util/log.h"

#include <libpad.h>

static AppState s_app;
static float s_auto_hdd_timer = 0.0f;
static HddState s_hdd_last_state = HDD_STATE_IDLE;
static SmbState s_smb_last_state = SMB_STATE_OFF;

void app_init(void) {
  s_app.screen = SCREEN_HOME;
  s_app.accent_index = 0;
  s_auto_hdd_timer = 0.0f;
  s_hdd_last_state = HDD_STATE_IDLE;
  s_smb_last_state = SMB_STATE_OFF;

  /* Lazy Load: HDD e Rede NÃO são inicializados de forma bloqueante no boot!
   * O boot agora acontece em milissegundos. */
  smb_manager_init();
  theme_init();
  save_icon_init();

  hub_init();
  games_init();
  emulators_init();
  filemanager_init();
  utilities_init();
  text_editor_init();
  downloads_init();
  settings_init();
  wizard_init();

  LauncherConfig *cfg = ini_get();
  if (cfg && !cfg->wizard_completed) {
    s_app.screen = SCREEN_WIZARD;
    log_info("App: Primeiro boot detectado. Iniciando Assistente de Configuracao.");
  }

  if (cfg && (cfg->cover_download || (cfg->smb_server[0] && cfg->smb_share[0]))) {
    net_manager_ensure_started();
  }

  log_info("App: inicializacao instantanea concluida (HDD e Rede em modo Lazy "
           "Load)");
}

AppState *app_state(void) { return &s_app; }

void app_goto(ScreenId id) {
  log_info("Ecra: %d -> %d", (int)s_app.screen, (int)id);
  if (s_app.screen == SCREEN_STORE && id != SCREEN_STORE) {
    store_cleanup();
  }
  s_app.screen = id;

  if (id == SCREEN_STORE) {
    net_manager_ensure_started();
    store_init();
  } else if (id == SCREEN_GAMES) {
    net_manager_ensure_started();
    LauncherConfig *c = ini_get();
    if (c && c->cover_download) {
      covers_emu_session_clear(NULL);
      covers_start_downloader();
    }
    if (!games_is_emulator_mode()) {
      if (c && c->smb_server[0] && c->smb_share[0] && smb_manager_get_state() == SMB_STATE_OFF) {
        smb_manager_connect();
      }
    }
  } else if (id == SCREEN_FILEMANAGER) {
    net_manager_ensure_started();
    LauncherConfig *c = ini_get();
    if (c && c->smb_server[0] && c->smb_share[0] && smb_manager_get_state() == SMB_STATE_OFF) {
      smb_manager_connect();
    }
  } else if (id == SCREEN_EMULATORS) {
    emulators_init();
  } else if (id == SCREEN_DOWNLOADS) {
    downloads_init();
    net_manager_ensure_started();
  } else if (id == SCREEN_SETTINGS) {
    net_manager_ensure_started();
  } else if (id == SCREEN_WIZARD) {
    wizard_init();
  } else if (id == SCREEN_MEDIA) {
    hms_init();
  }
}

unsigned app_accent(void) { return theme_accent(); }

void app_tick(float dt) {
  theme_tick(dt);
  covers_tick(dt);
  /* 1. Timer de inicialização automática do HDD (Modo Auto: 1.5s após o boot)
   */
  LauncherConfig *cfg = ini_get();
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

  /* 2. Detecção de transição de estado do HDD na Thread Principal (UI Safe) */
  HddState cur_hdd = hdd_manager_get_state();
  if (s_hdd_last_state != HDD_STATE_READY && cur_hdd == HDD_STATE_READY) {
    log_info("App: HDD transitou para READY! Disparando games_scan_hdd_only() "
             "na thread principal...");
    games_scan_hdd_only();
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
    LauncherConfig *c = ini_get();
    if (c && c->cover_download) {
      covers_emu_session_clear(NULL);
      covers_start_downloader();
    }
  }
  s_smb_last_state = cur_smb;

  /* 4. Transição de estado de Rede para CONNECTED: dispara SMB e download se configurado */
  static int s_net_last_connected = 0;
  int cur_net = net_manager_is_connected();
  if (!s_net_last_connected && cur_net) {
    LauncherConfig *c = ini_get();
    if (c && c->smb_server[0] && c->smb_share[0]) {
      if (smb_manager_get_state() == SMB_STATE_OFF) {
        log_info("App: Rede conectada! Disparando conexao SMB automatica...");
        smb_manager_connect();
      }
    }
    if (c && c->cover_download) {
      covers_emu_session_clear(NULL);
      covers_start_downloader();
    }
  }
  s_net_last_connected = cur_net;

  /* START em qualquer tela secundária retorna ao Hub inicial */
  if (pad_pressed(PAD_START) && s_app.screen != SCREEN_HOME &&
      s_app.screen != SCREEN_TEXT_EDITOR &&
      s_app.screen != SCREEN_FILEMANAGER &&
      s_app.screen != SCREEN_WIZARD &&
      s_app.screen != SCREEN_MEDIA) {
    app_goto(SCREEN_HOME);
    return;
  }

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
  default:
    hub_update(dt);
    break;
  }
}

void app_draw(void) {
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
  default:
    hub_draw();
    break;
  }
}
