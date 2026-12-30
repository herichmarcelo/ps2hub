"""Roteiro de teste da API HUB Link contra o servidor de teste (mesmo hublink_server.c, compilado para Linux)."""
import json, socket, struct, subprocess, sys, time, urllib.request, urllib.error, urllib.parse

H = "127.0.0.1"
BASE = f"http://{H}:47989"
code = open(sys.argv[1]).read().strip()
tok = None
ok_count = fail = 0


def req(method, path, body=None, q=None, raw=False):
    url = BASE + path + ("?" + urllib.parse.urlencode(q) if q else "")
    r = urllib.request.Request(url, data=body, method=method)
    if tok: r.add_header("X-Hub-Token", tok)
    try:
        with urllib.request.urlopen(r, timeout=10) as resp:
            d = resp.read()
            return resp.status, (d if raw else json.loads(d))
    except urllib.error.HTTPError as e:
        d = e.read()
        return e.code, (d if raw else json.loads(d or b"{}"))


def check(name, cond, extra=""):
    global ok_count, fail
    print(("OK   " if cond else "FALHA"), name, extra)
    if cond: ok_count += 1
    else: fail += 1


def no_servidor(cmd):
    return subprocess.run(["docker", "exec", "hublink_teste", "sh", "-c", cmd], capture_output=True, text=True).stdout


# Descoberta (UDP, aqui direto no endereco porque broadcast nao passa pelo Docker)
u = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); u.settimeout(3)
u.sendto(b"HUBLINK?", (H, 47990))
try:
    d, _ = u.recvfrom(512); js = json.loads(d)
    check("descoberta UDP", js.get("porta") == 47989, d.decode())
except Exception as e:
    check("descoberta UDP", False, repr(e))

s, js = req("GET", "/api/info"); check("sem token -> 401", s == 401, js.get("erro", ""))
s, js = req("POST", "/api/parear", json.dumps({"codigo": "000000" if code != "000000" else "111111", "aparelho": "x"}).encode())
check("codigo errado -> 403", s == 403, js.get("erro", ""))
s, js = req("POST", "/api/parear", json.dumps({"codigo": code, "aparelho": "Pixel Teste"}).encode())
check("parear com o codigo da TV", s == 200 and js.get("token"), str(js)); tok = js.get("token")

s, js = req("GET", "/api/conquistas")
ps2 = [j for j in js.get("jogos", []) if j.get("plataforma") == "ps2"]
check("conquistas: 1o pedido, hash calculando", s == 200 and js.get("ligadas") is True and js["calculando"] == 1
      and len(ps2) == 1 and ps2[0]["estado"] == "calculando" and ps2[0]["hash"] is None,
      json.dumps(js, ensure_ascii=False))
s, js = req("GET", "/api/conquistas")
ps2 = [j for j in js.get("jogos", []) if j.get("plataforma") == "ps2"]
ps1 = [j for j in js.get("jogos", []) if j.get("plataforma") == "ps1"]
check("conquistas: depois o hash pronto", s == 200 and js["calculando"] == 0
      and [j["estado"] for j in ps2] == ["pronto"] and len(ps2[0]["hash"]) == 32
      and ps2[0]["caminho"] == "mass0:/DVD/Jogo Teste.iso", json.dumps(js, ensure_ascii=False))
check("conquistas: PS1 em VCD vem com plataforma ps1 (so consulta)", len(ps1) == 1 and ps1[0]["estado"] == "pronto"
      and ps1[0]["caminho"] == "mass0:/POPS/Jogo PS1.VCD" and len(js["jogos"]) == 2, json.dumps(ps1, ensure_ascii=False))
tok_saved, tok = tok, None
s, js = req("GET", "/api/conquistas"); check("conquistas sem token -> 401", s == 401)
tok = tok_saved

s, js = req("GET", "/api/info"); check("info", s == 200 and js["casa"] == "mass0:", json.dumps(js, ensure_ascii=False))
s, js = req("GET", "/api/jogos"); check("jogos (2, com aspas e acento)", s == 200 and len(js["jogos"]) == 2,
                                        json.dumps(js, ensure_ascii=False)[:300])
check("titulo com acento chega certo", js["jogos"][1]["titulo"] == 'Jogo PS1 "aspas" ação')

# Capa: mesmo formato que o app gera (C16.kt)
def c16(w, h, rgb):
    r, g, b = rgb; v = (r // 8) | ((g // 8) << 5) | ((b // 8) << 10) | 0x8000
    return b"C16\0" + struct.pack("<III", w, h, 0) + struct.pack("<H", v) * (w * h)
s, js = req("GET", "/api/capa", q={"id": "SLUS-20946"}, raw=True); check("capa ainda nao existe -> 404", s == 404)
s, js = req("PUT", "/api/capa", c16(256, 368, (200, 255, 46)) + c16(184, 264, (200, 255, 46)), q={"id": "SLUS-20946"})
check("enviar capa retrato", s == 200, str(js))
s, js = req("PUT", "/api/capa", c16(256, 368, (0, 0, 0)), q={"id": "SLUS-20946"}); check("capa so com a grande -> 400", s == 400, str(js))
s, js = req("PUT", "/api/capa", c16(256, 256, (1, 2, 3)) + c16(184, 184, (1, 2, 3)), q={"id": "SLUS-00067"})
check("enviar capa quadrada (PS1)", s == 200, str(js))
s, js = req("PUT", "/api/capa", c16(256, 256, (1, 2, 3)) + c16(184, 184, (1, 2, 3)), q={"id": "../x"}); check("id com .. -> 400", s == 400)
s, d = req("GET", "/api/capa", q={"id": "SLUS-20946", "tamanho": "p"}, raw=True)
check("baixar capa pequena", s == 200 and d[:4] == b"C16\0" and struct.unpack("<II", d[4:12]) == (184, 264), f"{len(d)} bytes")
s, js = req("GET", "/api/jogos"); check("jogo agora tem capa", js["jogos"][0]["tem_capa"] is True)
s, js = req("DELETE", "/api/capa", q={"id": "SLUS-00067"}); check("apagar capa", s == 200)

# Opcoes
s, js = req("PUT", "/api/jogo/opcoes", json.dumps({"motor": 1, "video": 2, "gsm": "fp2", "boot_rapido": True}).encode(), q={"id": "SLUS-20946"})
check("gravar opcoes", s == 200 and js["motor"] == 1 and js["video"] == 2 and js["gsm"] == "fp2" and js["boot_rapido"] == 1, str(js))
s, js = req("GET", "/api/jogo/opcoes", q={"id": "SLUS-20946"}); check("ler opcoes", js.get("gsm") == "fp2", str(js))

# Arquivos e VMC
s, js = req("GET", "/api/arquivos", q={"caminho": "mass0:/DVD"}); check("listar pasta", s == 200 and js["itens"][0]["nome"] == "Jogo Teste.iso", str(js))
s, js = req("GET", "/api/arquivos", q={"caminho": "mass0:/../etc"}); check("caminho com .. -> 403", s == 403)
s, js = req("GET", "/api/arquivos", q={"caminho": "/etc"}); check("caminho fora das unidades -> 403", s == 403)
s, js = req("GET", "/api/vmc"); check("listar VMC", s == 200 and len(js["itens"]) == 1, str(js))
s, d = req("GET", "/api/arquivo", q={"caminho": "mass0:/VMC/SLUS-20946_0.bin"}, raw=True); check("baixar VMC", d == b"vmc")

# Envio em blocos com retomada
data = bytes(range(256)) * 4096  # 1 MB
dest = "mass0:/DVD/Novo Jogo.iso"
s, js = req("PUT", "/api/arquivo", data[:300000], q={"caminho": dest, "inicio": 0, "total": len(data)})
check("bloco 1", s == 200 and js["parcial"] == 300000 and not js["concluido"], str(js))
s, js = req("GET", "/api/envio", q={"caminho": dest}); check("estado do envio = 300000", js["parcial"] == 300000, str(js))
s, js = req("PUT", "/api/arquivo", data[500000:600000], q={"caminho": dest, "inicio": 500000, "total": len(data)})
check("bloco fora de ordem -> 409 com o tamanho certo", s == 409 and js["parcial"] == 300000, str(js))
s, js = req("PUT", "/api/arquivo", data[300000:], q={"caminho": dest, "inicio": 300000, "total": len(data)})
check("ultimo bloco conclui", s == 200 and js["concluido"] is True, str(js))
s, d = req("GET", "/api/arquivo", q={"caminho": dest}, raw=True); check("arquivo no PS2 igual ao enviado", d == data, f"{len(d)} bytes")
s, js = req("GET", "/api/arquivos", q={"caminho": "mass0:/DVD"})
check("sem .parcial sobrando", not any(i["nome"].endswith(".parcial") for i in js["itens"]), str([i["nome"] for i in js["itens"]]))

# Cartao MMCE: sem renomear. envia() faz o que o app faz (UploadWorker.kt): blocos, e depois de um erro pergunta a posicao
def envia(caminho, dados, bloco, ate=None):
    pos = req("GET", "/api/envio", q={"caminho": caminho})[1]["parcial"]
    erros = 0
    while pos < len(dados):
        if ate is not None and pos >= ate: return "parado"
        s, js = req("PUT", "/api/arquivo", dados[pos:pos + bloco], q={"caminho": caminho, "inicio": pos, "total": len(dados)})
        if s == 200: pos = js["parcial"]; continue
        if s == 409: pos = js["parcial"]
        else:
            pos = req("GET", "/api/envio", q={"caminho": caminho})[1]["parcial"]
        erros += 1
        if erros > 5: return "erro"
    return "concluido"
def baixa(caminho): return req("GET", "/api/arquivo", q={"caminho": caminho}, raw=True)
def pasta(caminho): return [i["nome"] for i in req("GET", "/api/arquivos", q={"caminho": caminho})[1].get("itens", [])]
M4 = 4 << 20
peq, peq2, grande = data[:700001], data[7:900010], (data + b"z") * 12
for u in ("mmce0:", "mc0:"):
    a = u + "/VMC/save.bin"
    check(u + " arquivo pequeno novo", envia(a, peq, 300000) == "concluido" and baixa(a) == (200, peq), str(pasta(u + "/VMC")))
    check(u + " pequeno por cima de outro", envia(a, peq2, 300000) == "concluido" and baixa(a) == (200, peq2))
    envia(a, peq, 300000, ate=300000)
    check(u + " envio pela metade: o antigo continua inteiro", baixa(a) == (200, peq2))
    check(u + " retomada termina", envia(a, peq, 300000) == "concluido" and baixa(a) == (200, peq))
    check(u + " sem .parcial sobrando", pasta(u + "/VMC") == ["save.bin"], str(pasta(u + "/VMC")))
a = "mmce0:/DVD/Jogo Grande.iso"
check("mmce0: grande, em blocos de 4 MB", envia(a, grande, M4) == "concluido" and baixa(a) == (200, grande), f"{len(grande)} bytes")
envia(a, grande[::-1], M4, ate=M4)
s, js = req("GET", "/api/envio", q={"caminho": a}); check("mmce0: grande parado em 4 MB", js["parcial"] == M4, str(js))
check("mmce0: grande retomado", envia(a, grande[::-1], M4) == "concluido" and baixa(a) == (200, grande[::-1]))
check("mmce0: grande sem .parcial sobrando", pasta("mmce0:/DVD") == ["Jogo Grande.iso"], str(pasta("mmce0:/DVD")))
s, js = req("GET", "/api/envio", q={"caminho": a}); check("mmce0: terminado nao tem parcial", js["parcial"] == 0 and js["existe"], str(js))
a = "mmce0:/VMC/falha_copia.bin"
check("mmce0: se a copia falha, o app recebe erro (nao 'concluido')", envia(a, peq, 300000) == "erro" and baixa(a)[0] == 404)
no_servidor("head -c 5000000 /dev/zero > '/data/mmce0/DVD/Velho.iso.parcial'")
check("mmce0: sobra .parcial do HUB antigo recomeca do zero", envia("mmce0:/DVD/Velho.iso", grande, M4) == "concluido" and baixa("mmce0:/DVD/Velho.iso") == (200, grande))
check("mmce0: sobra antiga foi embora", "Velho.iso.parcial" not in pasta("mmce0:/DVD"), str(pasta("mmce0:/DVD")))

s, js = req("PUT", "/api/arquivo", b"x", q={"caminho": "mass0:/POPS/POPS.ELF", "inicio": 0, "total": 1}); check("POPS.ELF recusado", s == 403, js.get("erro", ""))
s, js = req("PUT", "/api/arquivo", b"x", q={"caminho": "mass0:/DVD/g.iso", "inicio": 0, "total": 5 * 1024**3}); check("5 GB recusado (FAT32)", s == 413, js.get("erro", ""))
s, js = req("PUT", "/api/arquivo", b"x", q={"caminho": "pfs0:/x.iso", "inicio": 0, "total": 1}); check("HD so leitura -> 403", s == 403)

# Controle remoto: estado da tela, jogar e botoes (o stubs.c segura 4 botoes na fila, sem esvaziar)
import time
s, js = req("GET", "/api/estado"); check("estado: tela inicio, sem jogo", s == 200 and js["tela"] == "inicio" and "jogo" not in js, str(js))
s, js = req("POST", "/api/jogar", b"", q={"id": "SLUS-99999"}); check("jogar id que nao existe -> 404", s == 404, js.get("erro", ""))
s, js = req("POST", "/api/jogar", b"", q={"id": "SLUS-20946"}); check("jogar por id", s == 200, str(js))
time.sleep(0.5)  # a tarefa principal do teste roda a cada 100 ms
s, js = req("GET", "/api/estado")
check("depois de jogar: tela jogos e o jogo selecionado", s == 200 and js["tela"] == "jogos" and js.get("jogo", {}).get("id") == "SLUS-20946",
      json.dumps(js, ensure_ascii=False))
s, js = req("POST", "/api/botao", json.dumps({"botao": "baixo"}).encode()); check("botao baixo (JSON)", s == 200, str(js))
s, js = req("POST", "/api/botao", b"", q={"botao": "R2"}); check("botao R2 (na URL, maiusculo)", s == 200, str(js))
s, js = req("POST", "/api/botao", b"", q={"botao": "pular"}); check("botao desconhecido -> 400", s == 400, js.get("erro", ""))
s, js = req("POST", "/api/botao", b"{}"); check("pedido sem botao -> 400", s == 400, js.get("erro", ""))
s, js = req("POST", "/api/botao", b"", q={"botao": "x"}); check("quarto toque ainda cabe na fila", s == 200, str(js))
s, js = req("POST", "/api/botao", b"", q={"botao": "x"}); check("fila cheia -> 429", s == 429, js.get("erro", ""))
tok_saved, tok = tok, None
s, js = req("POST", "/api/botao", b"", q={"botao": "x"}); check("botao sem token -> 401", s == 401)
tok = tok_saved

# Renomear e apagar
s, js = req("POST", "/api/jogo/renomear", b"", q={"caminho": "mass0:/DVD/Jogo Teste.iso", "novo_nome": "Jogo Renomeado"}); check("renomear", s == 200, str(js))
s, js = req("GET", "/api/arquivos", q={"caminho": "mass0:/DVD"}); check("nome novo no disco", any(i["nome"] == "Jogo Renomeado.iso" for i in js["itens"]))
s, js = req("POST", "/api/jogo/renomear", b"", q={"caminho": "mass0:/DVD/Jogo Teste.iso", "novo_nome": "a/b"}); check("nome com / -> 400", s == 400)
s, js = req("DELETE", "/api/jogo", q={"caminho": "mass0:/POPS/Jogo PS1.VCD"}); check("apagar sem confirmar -> 400", s == 400)
s, js = req("DELETE", "/api/jogo", q={"caminho": "mass0:/DVD/Novo Jogo.iso", "confirmar": "sim"}); check("apagar arquivo fora da lista -> 404", s == 404)
s, js = req("DELETE", "/api/jogo", q={"caminho": "mass0:/POPS/Jogo PS1.VCD", "confirmar": "sim"}); check("apagar jogo da lista", s == 200)
s, js = req("POST", "/api/recarregar", b""); check("recarregar", s == 200)

# Trava depois de 5 codigos errados
tok_saved, tok = tok, None
for _ in range(5): req("POST", "/api/parear", json.dumps({"codigo": "999999" if code != "999999" else "888888"}).encode())
s, js = req("POST", "/api/parear", json.dumps({"codigo": code}).encode()); check("5 erros travam o pareamento (429)", s == 429, js.get("erro", ""))
tok = tok_saved
s, js = req("GET", "/api/info"); check("token antigo continua valendo", s == 200)

# Pareamento salvo: o servidor religa (como na volta do jogo) e o celular continua pareado
def pedir(arquivo):
    no_servidor("touch /data/" + arquivo)
    for _ in range(50):
        time.sleep(0.2)
        if not no_servidor("ls /data/" + arquivo + " 2>/dev/null").strip(): break
    else:
        return False
    for _ in range(50):  # a porta volta a escutar logo depois (a thread nova abre o socket)
        try:
            urllib.request.urlopen(BASE + "/api/estado", timeout=2)
        except urllib.error.HTTPError:
            return True
        except Exception:
            time.sleep(0.2); continue
        return True
    return False


salvo = no_servidor("cat /data/mass0/HUBLINK/pareamento.txt").split("\n")
check("pareamento gravado em HUBLINK/pareamento.txt", salvo[:3] == [code, tok, "Pixel Teste"], repr(salvo[:3]))
check("servidor religado", pedir("reiniciar"))
s, js = req("GET", "/api/info"); check("depois de religar o token antigo vale (sem parear de novo)", s == 200, js.get("erro", ""))
check("depois de religar o codigo da TV e o mesmo", no_servidor("cat /data/codigo.txt").strip() == code)
check("codigo novo pedido", pedir("codigo_novo"))
code2 = no_servidor("cat /data/codigo.txt").strip()
check("codigo novo e diferente", len(code2) == 6 and code2 != code, code2)
s, js = req("GET", "/api/info"); check("depois do codigo novo o token antigo -> 401", s == 401, js.get("erro", ""))
s, js = req("POST", "/api/parear", json.dumps({"codigo": code, "aparelho": "x"}).encode()); check("codigo antigo -> 403", s == 403)
s, js = req("POST", "/api/parear", json.dumps({"codigo": code2, "aparelho": "Pixel Novo"}).encode())
check("parear com o codigo novo", s == 200 and js.get("token"), str(js)); tok = js.get("token")
check("servidor religado de novo", pedir("reiniciar"))
s, js = req("GET", "/api/info"); check("token novo vale depois de religar", s == 200)

# Jogos por midia, estatisticas, biblioteca dos emuladores e configuracoes (2026-12-17)
s, js = req("GET", "/api/jogos")
j0 = (js.get("jogos") or [{}])[0]
check("jogos trazem chave e midia", j0.get("chave") == "PS2|SLUS-20946" and j0.get("midia") in ("USB", "OUTRA"), str(j0.get("chave")) + " " + str(j0.get("midia")))
s, js = req("GET", "/api/estatisticas")
check("estatisticas vazias no comeco", s == 200 and js.get("jogos") == [] and js.get("tempo_so_com_atalho") is True, str(js))
no_servidor("touch /data/jogou"); time.sleep(0.5)
s, js = req("GET", "/api/estatisticas")
e = {x["chave"]: x for x in js.get("jogos", [])}.get("PS2|SLUS-20946", {})
check("jogo aberto conta 1 vez", e.get("vezes") == 1 and e.get("segundos") == 0, str(e))
s, js = req("POST", "/api/jogo/nota", q={"chave": "PS2|SLUS-20946", "estrelas": "5"}); check("nota 5 aceita", s == 200, str(js))
time.sleep(0.5)
s, js = req("GET", "/api/estatisticas")
e = {x["chave"]: x for x in js.get("jogos", [])}.get("PS2|SLUS-20946", {})
check("nota 5 gravada pela tarefa principal", e.get("estrelas") == 5, str(e))
check("estatisticas.txt no pendrive", "PS2|SLUS-20946|1|0|5|" in no_servidor("cat /data/mass0/estatisticas.txt"))
s, js = req("POST", "/api/jogo/nota", q={"chave": "PS2|SLUS-20946", "estrelas": "6"}); check("nota 6 -> 400", s == 400)
s, js = req("POST", "/api/jogo/nota", q={"estrelas": "3"}); check("nota sem chave -> 400", s == 400)
s, js = req("GET", "/api/biblioteca")
pl = js.get("plataformas", [])
check("biblioteca: so o emulador com ROMs", s == 200 and [p["id"] for p in pl] == ["SNES"], str([p.get("id") for p in pl]))
jg = pl[0]["jogos"] if pl else []
check("biblioteca: 2 jogos de SNES com chave", len(jg) == 2 and jg[0]["chave"] == "EMU|SNES|Aladdin (USA).sfc", str(jg[:1]))
check("biblioteca: caminho da ROM", len(jg) == 2 and jg[0].get("caminho") == "mass0:/EMULADORES/SNES/ROMS/Aladdin (USA).sfc", str(jg[0].get("caminho") if jg else ""))
check("biblioteca: aspas no nome em JSON valido", len(jg) == 2 and jg[1]["titulo"] == 'Mario "Kart"')
check("biblioteca: ROM numa subpasta com o caminho da subpasta", len(jg) == 2 and jg[1].get("caminho") == 'mass0:/EMULADORES/SNES/ROMS/Corrida/Mario "Kart".smc', str(jg[1].get("caminho") if len(jg) > 1 else ""))
# Capa de ROM de emulador: fica em EMULADORES/<ID>/COVER/<nome da ROM>[_s].c16 (SNES 256x178 e 184x128)
no_servidor("mkdir -p /data/mass0/EMULADORES/SNES/COVER")
open_c = c16(184, 128, (10, 20, 30))
s, d = req("GET", "/api/capa", q={"id": jg[0]["capa_id"] if jg else "x", "tamanho": "p"}, raw=True)
check("capa de ROM pelo id: nao acha (era o problema do app)", s == 404, str(s))
subprocess.run(["docker", "exec", "-i", "hublink_teste", "sh", "-c",
                "cat > '/data/mass0/EMULADORES/SNES/COVER/Aladdin (USA)_s.c16'"], input=open_c, capture_output=True)
s, d = req("GET", "/api/capa", q={"console": "SNES", "arquivo": "Aladdin (USA).sfc", "tamanho": "p"}, raw=True)
check("capa de ROM pelo console e arquivo: pequena 184x128", s == 200 and d[:4] == b"C16\0" and struct.unpack("<II", d[4:12]) == (184, 128), f"{s} {len(d) if isinstance(d, bytes) else d}")
s, d = req("GET", "/api/capa", q={"console": "SNES", "arquivo": 'Mario "Kart".smc', "tamanho": "p"}, raw=True)
check("ROM sem capa baixada ainda -> 404", s == 404, str(s))
s, d = req("GET", "/api/capa", q={"console": "SNES", "arquivo": "../../x.sfc"}, raw=True)
check("capa de ROM com .. -> 400", s == 400, str(s))
s, d = req("GET", "/api/capa", q={"console": "NADA", "arquivo": "x.sfc"}, raw=True)
check("capa de emulador que nao existe -> 400", s == 400, str(s))
s, js = req("POST", "/api/jogar", q={"console": "SNES", "caminho": "mass0:/EMULADORES/SNES/ROMS/Aladdin (USA).sfc"})
check("jogar ROM de emulador aceito", s == 200, str(js)); time.sleep(0.6)
check("jogar ROM: tela do emulador SNES", no_servidor("cat /data/emulador.txt").strip() == "SNES")
s, js = req("POST", "/api/jogar", q={"console": "WONDERSWAN", "caminho": "mass0:/x.ws"}); check("emulador sem motor -> 404", s == 404)
s, js = req("POST", "/api/jogar", q={"console": "SNES", "caminho": "mass0:/../x"}); check("caminho com .. -> 404", s == 404)
s, js = req("GET", "/api/config")
check("config: temas, idiomas e videos", s == 200 and js.get("temas") == ["NULD", "Ocaso"] and len(js.get("idiomas", [])) == 2 and len(js.get("videos", [])) == 20, str(js)[:120])
s, js = req("PUT", "/api/config", json.dumps({"tema": 1}).encode()); check("config: tema 1 aceito", s == 200, str(js))
time.sleep(0.5)
s, js = req("GET", "/api/config"); check("config: tema 1 aplicado", js.get("tema") == 1, str(js.get("tema")))
s, js = req("PUT", "/api/config", json.dumps({"tema": 9}).encode()); check("config: tema 9 -> 400", s == 400)
s, js = req("PUT", "/api/config", json.dumps({"idioma": 1}).encode()); check("config: idioma 1 aceito", s == 200); time.sleep(0.5)
s, js = req("GET", "/api/config"); check("config: idioma 1 aplicado", js.get("idioma") == 1)
s, js = req("PUT", "/api/config", json.dumps({"video": 3}).encode()); check("config: video 3 aceito", s == 200); time.sleep(0.5)
s, js = req("GET", "/api/config"); check("config: video 3 esperando a confirmacao da TV", js.get("video") == 3 and js.get("confirmando") is True, str(js.get("video")))
s, js = req("PUT", "/api/config", json.dumps({}).encode()); check("config vazia -> 400", s == 400)
tok_saved, tok = tok, None
s, js = req("PUT", "/api/config", json.dumps({"tema": 0}).encode()); check("config sem token -> 401", s == 401)
s, js = req("GET", "/api/estatisticas"); check("estatisticas sem token -> 401", s == 401)
tok = tok_saved

print(f"\n{ok_count} ok, {fail} falha(s)")
sys.exit(1 if fail else 0)
