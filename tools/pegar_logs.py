# Baixa do PS2, pelo FTP do HUB, os logs e a lista de pastas dos emuladores. So le: nao grava nem apaga nada no console.
# Uso: python tools/pegar_logs.py <IP do PS2> [porta]     A senha (a que aparece na TV) e digitada aqui e nao fica salva.
# Saida: debug/logs_ps2/<data>/ (pasta fora do git). As senhas do launcher.ini sao trocadas por *** antes de gravar.
import ftplib, getpass, os, re, sys, time

if len(sys.argv) < 2:
    sys.exit('Uso: python tools/pegar_logs.py <IP do PS2> [porta]')
host = sys.argv[1]
porta = int(sys.argv[2]) if len(sys.argv) > 2 else 21
raiz = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
saida = os.path.join(raiz, 'debug', 'logs_ps2', time.strftime('%Y-%m-%d_%H%M%S'))

QUERO = re.compile(r'^(launcher.*\.log|vigia.*\.txt|autoload\.txt|sistema\.ini|ember.*\.(cfg|txt|log)|.*\.log|juegos\.ini|partidas\.txt|jogos_lidos\.txt|estatisticas\.txt|cover_failures\.txt|conf_(game|last)\.cfg|.*\.opt)$', re.I)
SEGREDO = re.compile(r'^(\s*[^=;#]*(pass|senha|token|key|chave|codigo|pin)[^=]*=).*$', re.I | re.M)
MAX = 3 * 1024 * 1024
# pasta (minuscula) -> quantos niveis descer a partir dela
PASTAS = {'emuladores': 3, 'sys-load': 2, 'pops': 1, 'ember': 2, 'boot': 1, 'apps': 1, 'sys-conf': 1, 'cover': 1, 'retroarch': 3, 'cfg': 1}

f = ftplib.FTP(timeout=30)
f.encoding = 'utf-8'
try:
    f.connect(host, porta)
    f.login('ps2', getpass.getpass('Senha que aparece na TV (nao aparece ao digitar): '))
except (OSError, ftplib.Error) as e:
    sys.exit('Nao entrou no PS2: %s' % e)

os.makedirs(saida)
lista, baixados, falhas = [], 0, []


def baixa(caminho):
    global baixados
    partes = []
    try:
        f.retrbinary('RETR ' + caminho, partes.append)
    except ftplib.Error as e:
        falhas.append('%s: %s' % (caminho, e))
        return
    dados = b''.join(partes)
    if caminho.lower().endswith('.ini'):
        dados = SEGREDO.sub(r'\1***', dados.decode('utf-8', 'replace')).encode('utf-8')
    nome = re.sub(r'[^\w.\- ]', '_', caminho.strip('/').replace('/', '__'))
    with open(os.path.join(saida, nome), 'wb') as g:
        g.write(dados)
    baixados += 1
    print('  baixou', caminho, len(dados), 'bytes')


def anda(pasta, niveis, topo=False):
    try:
        itens = sorted(f.mlsd(pasta), key=lambda x: x[0].lower())
    except ftplib.Error as e:
        falhas.append('%s: %s' % (pasta, e))
        return
    for nome, inf in itens:
        if nome in ('.', '..'):
            continue
        cam = pasta.rstrip('/') + '/' + nome
        if inf.get('type') == 'dir':
            lista.append(cam + '/')
            n = PASTAS.get(nome.lower(), 0) if topo else niveis - 1
            if n > 0:
                anda(cam, n)
        else:
            tam = int(inf.get('size') or 0)
            lista.append('%s  %d' % (cam, tam))
            if (QUERO.match(nome) or nome.lower() == 'launcher.ini') and tam <= MAX:
                baixa(cam)


try:
    for u in f.nlst():
        u = u.strip('/')
        print('Unidade', u)
        lista.append('=== ' + u)
        anda('/' + u, 1, True)
except OSError as e:
    falhas.append('a conexao caiu: %s' % e)
finally:
    with open(os.path.join(saida, 'lista.txt'), 'w', encoding='utf-8') as g:
        g.write('\n'.join(lista + (['=== falhas'] + falhas if falhas else [])) + '\n')
    try:
        f.quit()
    except (OSError, ftplib.Error, EOFError):
        pass
print('\nPronto: %d arquivo(s), %d falha(s), em\n%s' % (baixados, len(falhas), saida))
