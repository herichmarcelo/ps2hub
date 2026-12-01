import os, math
from PIL import Image, ImageDraw, ImageFont, ImageFilter

os.makedirs('previews', exist_ok=True)

# 11 Official Theme Colors
FONDO   = (0x17, 0x11, 0x2D)
PANEL   = (0x26, 0x1B, 0x43)
FILA    = (0x30, 0x23, 0x4F)
BORDE   = (0x51, 0x41, 0x6F)
TENUE   = (0x68, 0x73, 0x86)
TEXTO   = (0xF4, 0xF1, 0xE8)
TEXTO2  = (0xAA, 0xB8, 0xCB)
ETIQUETA= (0x8D, 0x9D, 0xB7)
ACENTO  = (0xF4, 0xBD, 0x45) # Gold
ACERO   = (0x10, 0x2B, 0x50) # Cooper Blue
INVERSO = (0x17, 0x11, 0x2D)

# Load Fonts
try:
    font_title = ImageFont.truetype('C:/Windows/Fonts/segoeuib.ttf', 30)
    font_head = ImageFont.truetype('C:/Windows/Fonts/segoeuib.ttf', 22)
    font_ui = ImageFont.truetype('C:/Windows/Fonts/segoeui.ttf', 18)
    font_uib = ImageFont.truetype('C:/Windows/Fonts/segoeuib.ttf', 18)
    font_mono = ImageFont.truetype('C:/Windows/Fonts/consola.ttf', 16)
    font_monob = ImageFont.truetype('C:/Windows/Fonts/consolab.ttf', 16)
    font_small = ImageFont.truetype('C:/Windows/Fonts/segoeui.ttf', 14)
except:
    font_title = font_head = font_ui = font_uib = font_mono = font_monob = font_small = ImageFont.load_default()

WALLPAPER_PATH = r'sly_cooper/fondo.jpg'
base_bg = Image.open(WALLPAPER_PATH).convert('RGBA')

def get_base_canvas(dim=0.3):
    img = base_bg.copy()
    if dim > 0:
        overlay = Image.new('RGBA', img.size, (FONDO[0], FONDO[1], FONDO[2], int(255 * dim)))
        img = Image.alpha_composite(img, overlay)
    return img

def draw_header(draw, title, subtitle=None, category="JOGOS"):
    # NULD Slash Logo at (92, 60, r=24)
    cx, cy, r = 92, 60, 24
    draw.ellipse([cx-r, cy-r, cx+r, cy+r], outline=ACENTO, width=2)
    draw.line([cx-r*0.7, cy+r*0.7, cx+r*0.7, cy-r*0.7], fill=ACENTO, width=2)
    
    # Title & Category Tag
    draw.text((140, 32), title, font=font_title, fill=TEXTO)
    
    # Category badge
    tag_x = 140 + int(draw.textlength(title, font=font_title)) + 24
    draw.rounded_rectangle([tag_x, 38, tag_x + 90, 64], radius=4, fill=FILA, outline=BORDE, width=1)
    draw.text((tag_x + 12, 41), category, font=font_mono, fill=ACENTO)
    
    if subtitle:
        draw.text((140, 72), subtitle, font=font_ui, fill=ETIQUETA)
        
    draw.line([64, 102, 1216, 102], fill=(BORDE[0], BORDE[1], BORDE[2], 180), width=1)

def draw_footer_bar(draw, hints):
    # Aurora Dock bar
    dock = Image.new('RGBA', (1280, 84), (PANEL[0], PANEL[1], PANEL[2], 220))
    # line on top
    dock_draw = ImageDraw.Draw(dock)
    dock_draw.line([0, 0, 1280, 0], fill=(BORDE[0], BORDE[1], BORDE[2], 200), width=1)
    
    rx = 1216
    for icon, label in hints:
        lw = int(dock_draw.textlength(label, font=font_ui))
        dock_draw.text((rx - lw, 24), label, font=font_ui, fill=TEXTO2)
        rx -= lw + 12
        if icon in ['X', 'O', 'TRI', 'SQR']:
            cx, cy = rx - 13, 34
            dock_draw.ellipse([cx-12, cy-12, cx+12, cy+12], outline=BORDE, width=1)
            sym = 'X' if icon == 'X' else 'O' if icon == 'O' else 'Δ' if icon == 'TRI' else '□'
            dock_draw.text((cx - 5, cy - 8), sym, font=font_monob, fill=ACENTO)
            rx -= 26 + 18
        else:
            kw = int(dock_draw.textlength(icon, font=font_mono)) + 14
            dock_draw.rounded_rectangle([rx - kw, 22, rx, 46], radius=4, fill=FILA, outline=BORDE, width=1)
            dock_draw.text((rx - kw + 7, 24), icon, font=font_mono, fill=ACENTO)
            rx -= kw + 18
            
    # Draw left side navigation hint
    nav_text = "NULD OS 1.3 / PS2 HUB  |  Sly Cooper - Master Thief"
    dock_draw.text((64, 26), nav_text, font=font_mono, fill=TENUE)
    return dock

# Dummy Cover Generator
def make_mock_cover(title, serial, color_theme, width=170, height=240, selected=False):
    cov = Image.new('RGBA', (width, height), (color_theme[0], color_theme[1], color_theme[2], 255))
    d = ImageDraw.Draw(cov)
    # PS2 banner
    d.rectangle([0, 0, width, 24], fill=(10, 10, 15))
    d.text((8, 4), "PlayStation 2", font=font_small, fill=(240, 240, 240))
    # Border
    d.rectangle([0, 0, width-1, height-1], outline=(0, 0, 0, 160), width=1)
    # Art graphic simulation
    d.rectangle([10, 34, width-10, height-60], fill=(color_theme[0]//2, color_theme[1]//2, color_theme[2]//2))
    # Center emblem
    d.ellipse([width//2 - 30, height//2 - 40, width//2 + 30, height//2 + 20], fill=color_theme, outline=ACENTO, width=2)
    # Title
    words = title.split()
    y = height - 50
    for w in words[:2]:
        d.text((12, y), w, font=font_head, fill=TEXTO)
        y += 20
    # Serial
    d.text((12, height - 16), serial, font=font_small, fill=TEXTO2)
    
    if selected:
        # Golden halo border
        framed = Image.new('RGBA', (width + 8, height + 8), (0,0,0,0))
        fd = ImageDraw.Draw(framed)
        fd.rounded_rectangle([0, 0, width+7, height+7], radius=6, outline=ACENTO, width=3)
        framed.paste(cov, (4, 4))
        return framed
    return cov

GAMES = [
    ("Sly Cooper and the Thievius Raccoonus", "SCUS-97198", (26, 43, 80)),
    ("Sly 2: Band of Thieves", "SCUS-97316", (40, 25, 75)),
    ("Sly 3: Honor Among Thieves", "SCUS-97429", (60, 30, 90)),
    ("Jak and Daxter: The Precursor Legacy", "SCUS-97124", (70, 50, 20)),
    ("Ratchet & Clank: Up Your Arsenal", "SCUS-97353", (20, 60, 70)),
    ("Shadow of the Colossus", "SCUS-97472", (45, 45, 50)),
]

# -------------------------------------------------------------
# 1. CAROUSEL VIEW
# -------------------------------------------------------------
def render_carousel():
    canvas = get_base_canvas(dim=0.25)
    draw = ImageDraw.Draw(canvas)
    draw_header(draw, "Meus Jogos", "Visualizacao em Carrossel (Cover Flow 3D)", "PS2")
    
    # Left Game Details Card
    card_x, card_y, card_w, card_h = 80, 150, 480, 440
    card = Image.new('RGBA', (card_w, card_h), (PANEL[0], PANEL[1], PANEL[2], 230))
    cd = ImageDraw.Draw(card)
    cd.rounded_rectangle([0, 0, card_w-1, card_h-1], radius=8, outline=BORDE, width=1)
    
    cd.text((28, 26), "Sly 2: Band of Thieves", font=font_title, fill=TEXTO)
    cd.text((28, 72), "ID SERIAL: SCUS-97316", font=font_monob, fill=ACENTO)
    cd.text((28, 102), "GENERO: Plataforma / Stealth / Aventura", font=font_ui, fill=ETIQUETA)
    cd.text((28, 130), "LANCAMENTO: 2004  |  TAMANHO: 3.42 GB  |  DVD-ROM", font=font_ui, fill=TEXTO2)
    
    cd.line([28, 166, card_w - 28, 166], fill=BORDE, width=1)
    
    desc = ("Acompanhe a gangue de Sly em uma audaciosa jornada\n"
            "pelo mundo para recuperar as partes do maquiavelico\n"
            "Clockwerk e frustrar os planos da traiçoeira Garra Klaww.\n"
            "Missões cooperativas, furtividade pura e ação em estilo noir!")
    cd.text((28, 184), desc, font=font_ui, fill=TEXTO, spacing=6)
    
    # Feature Badges
    badges = [("VMC: ATIVO", ACENTO), ("GSM: 720p", TEXTO), ("PADEMU: USB", ACENTO)]
    bx = 28
    for btext, bcol in badges:
        bw = int(cd.textlength(btext, font=font_small)) + 18
        cd.rounded_rectangle([bx, 360, bx + bw, 390], radius=4, fill=FILA, outline=BORDE, width=1)
        cd.text((bx + 9, 366), btext, font=font_small, fill=bcol)
        bx += bw + 12
        
    canvas.paste(card, (card_x, card_y), card)
    
    # Carousel Covers (Right side)
    cov_prev = make_mock_cover("Sly 1", "SCUS-97198", (26, 43, 80), 160, 226)
    cov_curr = make_mock_cover("Sly 2", "SCUS-97316", (40, 25, 75), 230, 325, selected=True)
    cov_next = make_mock_cover("Sly 3", "SCUS-97429", (60, 30, 90), 160, 226)
    
    canvas.paste(cov_prev, (650, 260), cov_prev)
    canvas.paste(cov_next, (1020, 260), cov_next)
    canvas.paste(cov_curr, (780, 210), cov_curr)
    
    # Footer
    dock = draw_footer_bar(draw, [
        ('X', 'Iniciar Jogo'),
        ('TRI', 'Configurar Opcoes'),
        ('SQR', 'Modo de Vista'),
        ('L1/R1', 'Navegar'),
        ('O', 'Voltar ao Menu')
    ])
    canvas.paste(dock, (0, 636), dock)
    
    canvas.convert('RGB').save('previews/01_carousel_view.png', quality=95)
    print("Generated previews/01_carousel_view.png")

# -------------------------------------------------------------
# 2. GRID VIEW
# -------------------------------------------------------------
def render_grid():
    canvas = get_base_canvas(dim=0.30)
    draw = ImageDraw.Draw(canvas)
    draw_header(draw, "Meus Jogos", "Grade de Jogos (Grid 2x4)", "COLECAO")
    
    # 2 rows x 4 cols
    start_x, start_y = 110, 130
    gx_gap, gy_gap = 280, 240
    
    grid_games = [
        ("Sly Cooper 1", "SCUS-97198", (26, 43, 80)),
        ("Sly 2 Thieves", "SCUS-97316", (40, 25, 75)),
        ("Sly 3 Honor", "SCUS-97429", (60, 30, 90)),
        ("Jak & Daxter", "SCUS-97124", (70, 50, 20)),
        ("Ratchet & Clank", "SCUS-97353", (20, 60, 70)),
        ("Shadow Coloss", "SCUS-97472", (45, 45, 50)),
        ("Okami HD", "SLUS-21115", (80, 35, 45)),
        ("Metal Gear 3", "SLUS-20917", (35, 55, 35))
    ]
    
    for idx, (title, serial, col) in enumerate(grid_games):
        row = idx // 4
        col_idx = idx % 4
        gx = start_x + col_idx * gx_gap
        gy = start_y + row * gy_gap
        
        is_sel = (idx == 1) # Sly 2 selected
        
        # Tile background
        tile_w, tile_h = 240, 215
        tile_col = FILA if is_sel else PANEL
        tile = Image.new('RGBA', (tile_w, tile_h), (tile_col[0], tile_col[1], tile_col[2], 230))
        td = ImageDraw.Draw(tile)
        td.rounded_rectangle([0, 0, tile_w-1, tile_h-1], radius=6, outline=ACENTO if is_sel else BORDE, width=2 if is_sel else 1)
        
        canvas.paste(tile, (gx, gy), tile)
        
        # Mini cover
        mcov = make_mock_cover(title, serial, col, 100, 140, selected=False)
        canvas.paste(mcov, (gx + 12, gy + 12), mcov)
        
        # Game details on the right of tile
        td2 = ImageDraw.Draw(canvas)
        td2.text((gx + 120, gy + 18), title, font=font_uib, fill=ACENTO if is_sel else TEXTO)
        td2.text((gx + 120, gy + 48), serial, font=font_mono, fill=TEXTO2)
        td2.text((gx + 120, gy + 74), "DVD-ROM", font=font_small, fill=ETIQUETA)
        td2.text((gx + 120, gy + 96), "STATUS: OK", font=font_small, fill=ACENTO if is_sel else TENUE)
        
    dock = draw_footer_bar(draw, [
        ('X', 'Abrir'),
        ('SQR', 'Alterar Visualizacao'),
        ('TRI', 'Menu de Filtros'),
        ('O', 'Retornar')
    ])
    canvas.paste(dock, (0, 636), dock)
    
    canvas.convert('RGB').save('previews/02_grid_view.png', quality=95)
    print("Generated previews/02_grid_view.png")

# -------------------------------------------------------------
# 3. LIST VIEW
# -------------------------------------------------------------
def render_list():
    canvas = get_base_canvas(dim=0.30)
    draw = ImageDraw.Draw(canvas)
    draw_header(draw, "Meus Jogos", "Lista Detalhada de Titulos (List View)", "ARMAZENAMENTO")
    
    # Left table
    lx, ly, lw, lh = 80, 130, 680, 480
    tbl = Image.new('RGBA', (lw, lh), (PANEL[0], PANEL[1], PANEL[2], 235))
    td = ImageDraw.Draw(tbl)
    td.rounded_rectangle([0, 0, lw-1, lh-1], radius=8, outline=BORDE, width=1)
    
    # Header row
    td.rectangle([0, 0, lw-1, 36], fill=ACERO)
    td.text((20, 8), "TITULO DO JOGO", font=font_monob, fill=TEXTO)
    td.text((430, 8), "SERIAL", font=font_monob, fill=TEXTO)
    td.text((560, 8), "TAMANHO", font=font_monob, fill=TEXTO)
    
    # Rows
    ry = 38
    for i, (title, serial, _) in enumerate(GAMES):
        is_sel = (i == 1)
        row_bg = FILA if is_sel else (PANEL if i % 2 == 0 else (FONDO[0], FONDO[1], FONDO[2], 180))
        td.rectangle([0, ry, lw-1, ry+58], fill=row_bg)
        
        if is_sel:
            # Gold active selector bar on left edge
            td.rectangle([0, ry, 6, ry+58], fill=ACENTO)
            td.text((24, ry+12), title, font=font_uib, fill=ACENTO)
        else:
            td.text((24, ry+12), title, font=font_ui, fill=TEXTO)
            
        td.text((430, ry+14), serial, font=font_mono, fill=TEXTO2 if not is_sel else ACENTO)
        td.text((560, ry+14), f"{3.2 + i*0.4:.2f} GB", font=font_mono, fill=ETIQUETA)
        
        td.line([12, ry+58, lw-12, ry+58], fill=(BORDE[0], BORDE[1], BORDE[2], 120), width=1)
        ry += 59
        
    canvas.paste(tbl, (lx, ly), tbl)
    
    # Right Game Details Panel
    px, py, pw, ph = 790, 130, 410, 480
    pnl = Image.new('RGBA', (pw, ph), (PANEL[0], PANEL[1], PANEL[2], 240))
    pd = ImageDraw.Draw(pnl)
    pd.rounded_rectangle([0, 0, pw-1, ph-1], radius=8, outline=BORDE, width=1)
    
    # Large Cover preview
    lcov = make_mock_cover("Sly 2 Thieves", "SCUS-97316", (40, 25, 75), 180, 250, selected=True)
    pnl.paste(lcov, ((pw - 180)//2, 24), lcov)
    
    pd.text((24, 290), "Sly 2: Band of Thieves", font=font_head, fill=TEXTO)
    pd.text((24, 324), "ID: SCUS-97316  |  DISCO: DVD  |  DMA: MDMA2", font=font_mono, fill=ETIQUETA)
    pd.text((24, 350), "DESENVOLVEDOR: Sucker Punch Productions", font=font_ui, fill=TEXTO2)
    pd.text((24, 376), "COMPATIBILIDADE: 100% Neutrino & OPL", font=font_ui, fill=ACENTO)
    
    pd.line([24, 410, pw-24, 410], fill=BORDE, width=1)
    pd.text((24, 424), "Pressione [X] para carregar o binario", font=font_mono, fill=TENUE)
    
    canvas.paste(pnl, (px, py), pnl)
    
    dock = draw_footer_bar(draw, [
        ('X', 'Iniciar'),
        ('TRI', 'Menu do Jogo'),
        ('SQR', 'Modo de Grade'),
        ('O', 'Retornar')
    ])
    canvas.paste(dock, (0, 636), dock)
    
    canvas.convert('RGB').save('previews/03_list_view.png', quality=95)
    print("Generated previews/03_list_view.png")

# -------------------------------------------------------------
# 4. SETUP PANEL (SETTINGS)
# -------------------------------------------------------------
def render_setup():
    canvas = get_base_canvas(dim=0.32)
    draw = ImageDraw.Draw(canvas)
    draw_header(draw, "Configuracoes do Sistema", "Ajustes de Video, Audio, Rede e Temas", "SISTEMA")
    
    # Left Menu Options
    lx, ly, lw, lh = 80, 130, 380, 480
    menu = Image.new('RGBA', (lw, lh), (PANEL[0], PANEL[1], PANEL[2], 235))
    md = ImageDraw.Draw(menu)
    md.rounded_rectangle([0, 0, lw-1, lh-1], radius=8, outline=BORDE, width=1)
    
    options = [
        ("Geral & Idioma", "Portugues (Brasil)"),
        ("Video & Saida GSM", "1080i (HDTV Widescreen)"),
        ("Tema da Interface", "Sly Cooper - Master Thief"),
        ("Rede & Compartilhamento", "SMBv3 / IP Estatico"),
        ("Controles & PADEMU", "DualShock 2 + USB HID"),
        ("Audio & Efeitos Sonoros", "Sintetizador Ativo"),
        ("Sobre o Sistema", "NULD v1.3 / PS2 Hub")
    ]
    
    oy = 14
    for idx, (name, val) in enumerate(options):
        is_sel = (idx == 2) # Theme setting selected
        row_bg = FILA if is_sel else (PANEL[0], PANEL[1], PANEL[2], 0)
        
        if is_sel:
            md.rectangle([4, oy, lw-5, oy+58], fill=FILA)
            md.rectangle([4, oy, 10, oy+58], fill=ACENTO)
            md.text((24, oy+8), name, font=font_uib, fill=ACENTO)
            md.text((24, oy+32), val, font=font_small, fill=TEXTO)
        else:
            md.text((24, oy+8), name, font=font_ui, fill=TEXTO)
            md.text((24, oy+32), val, font=font_small, fill=ETIQUETA)
            
        md.line([16, oy+58, lw-16, oy+58], fill=(BORDE[0], BORDE[1], BORDE[2], 80), width=1)
        oy += 65
        
    canvas.paste(menu, (lx, ly), menu)
    
    # Right Detail Panel
    rx, ry, rw, rh = 490, 130, 710, 480
    det = Image.new('RGBA', (rw, rh), (PANEL[0], PANEL[1], PANEL[2], 240))
    dd = ImageDraw.Draw(det)
    dd.rounded_rectangle([0, 0, rw-1, rh-1], radius=8, outline=BORDE, width=1)
    
    dd.text((32, 28), "Personalizacao Visual: Sly Cooper - Master Thief", font=font_head, fill=TEXTO)
    dd.text((32, 60), "Identificador: sly_cooper  |  Base: nuld", font=font_mono, fill=ACENTO)
    dd.line([32, 88, rw-32, 88], fill=BORDE, width=1)
    
    dd.text((32, 106), "PALETA DE CORES ATIVA:", font=font_monob, fill=ETIQUETA)
    
    # Draw Color Swatches
    swatches = [
        ("fondo", FONDO), ("panel", PANEL), ("fila", FILA), ("borde", BORDE),
        ("tenue", TENUE), ("texto", TEXTO), ("texto2", TEXTO2), ("etiqueta", ETIQUETA),
        ("acento", ACENTO), ("acero", ACERO), ("inverso", INVERSO)
    ]
    
    sx, sy = 32, 135
    for cname, cval in swatches:
        dd.rectangle([sx, sy, sx+42, sy+24], fill=cval, outline=BORDE, width=1)
        dd.text((sx + 50, sy + 3), f"{cname} (#{cval[0]:02X}{cval[1]:02X}{cval[2]:02X})", font=font_small, fill=TEXTO2)
        sy += 32
        if sy > 280:
            sy = 135
            sx += 260
            
    dd.line([32, 330, rw-32, 330], fill=BORDE, width=1)
    
    desc_theme = ("Atmosfera noturna furtiva em Paris inspirada no lendario ladrao de casaca.\n"
                  "Fundo azul-marinho profundo e roxo com lua cheia luminosa e silhueta em telhados.\n"
                  "Destaque em ouro Cooper para selecao de alta visibilidade em televisores CRT e HDTV.")
    dd.text((32, 345), desc_theme, font=font_ui, fill=TEXTO, spacing=4)
    
    # Save button
    dd.rounded_rectangle([32, 420, 240, 456], radius=4, fill=ACENTO)
    dd.text((54, 426), "[X] Aplicar e Salvar", font=font_uib, fill=INVERSO)
    
    canvas.paste(det, (rx, ry), det)
    
    dock = draw_footer_bar(draw, [
        ('X', 'Alterar Opcao'),
        ('L1/R1', 'Navegar Categorias'),
        ('TRI', 'Restaurar Padrao'),
        ('O', 'Voltar')
    ])
    canvas.paste(dock, (0, 636), dock)
    
    canvas.convert('RGB').save('previews/04_setup_panel.png', quality=95)
    print("Generated previews/04_setup_panel.png")

# -------------------------------------------------------------
# 5. LOADING SCREEN
# -------------------------------------------------------------
def render_loading():
    # Blurred background for loading
    canvas = base_bg.filter(ImageFilter.GaussianBlur(radius=10))
    overlay = Image.new('RGBA', canvas.size, (FONDO[0], FONDO[1], FONDO[2], 180))
    canvas = Image.alpha_composite(canvas, overlay)
    draw = ImageDraw.Draw(canvas)
    
    # Central Loading Modal
    mw, mh = 640, 260
    mx = (1280 - mw) // 2
    my = (720 - mh) // 2
    
    modal = Image.new('RGBA', (mw, mh), (PANEL[0], PANEL[1], PANEL[2], 245))
    md = ImageDraw.Draw(modal)
    md.rounded_rectangle([0, 0, mw-1, mh-1], radius=10, outline=ACENTO, width=2)
    
    # NULD mark top
    cx, cy, r = mw//2, 54, 20
    md.ellipse([cx-r, cy-r, cx+r, cy+r], outline=ACENTO, width=2)
    md.line([cx-r*0.7, cy+r*0.7, cx+r*0.7, cy-r*0.7], fill=ACENTO, width=2)
    
    md.text((mw//2 - 120, 92), "CARREGANDO TITULO", font=font_head, fill=TEXTO)
    md.text((mw//2 - 145, 126), "Sly 2: Band of Thieves (SCUS-97316)", font=font_ui, fill=ACENTO)
    
    # Progress Bar
    bar_x, bar_y, bar_w, bar_h = 60, 165, mw - 120, 16
    md.rounded_rectangle([bar_x, bar_y, bar_x + bar_w, bar_y + bar_h], radius=4, fill=ACERO, outline=BORDE, width=1)
    # 70% progress in Gold
    fill_w = int(bar_w * 0.72)
    md.rounded_rectangle([bar_x+1, bar_y+1, bar_x + fill_w, bar_y + bar_h - 1], radius=3, fill=ACENTO)
    
    md.text((60, 196), "Iniciando IOP IRX: ds34usb.irx, usbd.irx, neutrino.elf...", font=font_mono, fill=TEXTO2)
    
    canvas.paste(modal, (mx, my), modal)
    
    canvas.convert('RGB').save('previews/05_loading_screen.png', quality=95)
    print("Generated previews/05_loading_screen.png")

# -------------------------------------------------------------
# 6. LAUNCH GAME OVERLAY
# -------------------------------------------------------------
def render_launch_game():
    canvas = get_base_canvas(dim=0.35)
    draw = ImageDraw.Draw(canvas)
    draw_header(draw, "Central de Execucao", "Confirmacao de Inicializacao Neutrino / OPL", "LAUNCH")
    
    # Big Game Hub Card
    cw, ch = 1040, 480
    cx = (1280 - cw) // 2
    cy = 130
    
    card = Image.new('RGBA', (cw, ch), (PANEL[0], PANEL[1], PANEL[2], 245))
    cd = ImageDraw.Draw(card)
    cd.rounded_rectangle([0, 0, cw-1, ch-1], radius=10, outline=BORDE, width=1)
    
    # Left Boxart
    cov = make_mock_cover("Sly 2 Thieves", "SCUS-97316", (40, 25, 75), 250, 355, selected=True)
    card.paste(cov, (38, 40), cov)
    
    # Right Information
    ix = 320
    cd.text((ix, 36), "Sly 2: Band of Thieves", font=font_title, fill=TEXTO)
    cd.text((ix, 78), "ID DO DISCO: SCUS-97316  |  REGIAO: NTSC-U  |  FORMATO: ISO", font=font_monob, fill=ACENTO)
    cd.line([ix, 110, cw-38, 110], fill=BORDE, width=1)
    
    params = [
        ("MOTOR DE EXECUCAO:", "Neutrino v1.6.0 (Fast ATA/USB Cache)"),
        ("DISPOSITIVO DE MIDIA:", "mass0:/DVD/Sly 2 Band of Thieves.iso"),
        ("CARTAO VIRTUAL (VMC):", "mass0:/VMC/SCUS-97316_0.bin (8 MB MagicGate)"),
        ("MODO DE VIDEO (GSM):", "HDTV 720p (60Hz) - Component YPbPr"),
        ("CONTROLE EMULADO (PADEMU):", "Habilitado (Porta USB 1 - DualShock 4 / HID)"),
        ("MODO DE COMPATIBILIDADE:", "Modo 1: Ativo  |  Modo 2: Ativo  |  Modo 6: Desativado")
    ]
    
    py = 126
    for lbl, val in params:
        cd.text((ix, py), lbl, font=font_monob, fill=ETIQUETA)
        cd.text((ix + 260, py), val, font=font_ui, fill=TEXTO2)
        py += 34
        
    cd.line([ix, py + 10, cw-38, py + 10], fill=BORDE, width=1)
    
    # Action Buttons
    by = py + 26
    # Launch button in Gold
    cd.rounded_rectangle([ix, by, ix + 220, by + 46], radius=6, fill=ACENTO)
    cd.text((ix + 28, by + 12), "[X] Executar Jogo", font=font_uib, fill=INVERSO)
    
    # Cancel button in Panel
    cd.rounded_rectangle([ix + 240, by, ix + 420, by + 46], radius=6, fill=FILA, outline=BORDE, width=1)
    cd.text((ix + 276, by + 12), "[O] Cancelar", font=font_uib, fill=TEXTO)
    
    canvas.paste(card, (cx, cy), card)
    
    dock = draw_footer_bar(draw, [
        ('X', 'Confirmar Execucao'),
        ('TRI', 'Configuracao Avancada'),
        ('O', 'Retornar a Lista')
    ])
    canvas.paste(dock, (0, 636), dock)
    
    canvas.convert('RGB').save('previews/06_launch_game.png', quality=95)
    print("Generated previews/06_launch_game.png")

if __name__ == '__main__':
    render_carousel()
    render_grid()
    render_list()
    render_setup()
    render_loading()
    render_launch_game()
    print("All 6 preview screenshots successfully rendered in previews/!")
