# Testes do servidor FTP com o ftplib (roda no mesmo Linux do servidor; /data e o "PS2")
import ftplib, io, os, socket, sys, time, threading, hashlib
H = '127.0.0.1'; bad = 0
def ok(n, c, x=''):
    global bad
    bad += not c; print(('ok    ' if c else 'FALHA ') + n + (' ' + str(x) if x != '' and not c else ''), flush=True)
def fails(f, *a, code=None):
    try: f(*a)
    except ftplib.all_errors as e: return code is None or str(e).startswith(code)
    return False
def new(pw='123456', user='ps2'):
    f = ftplib.FTP(timeout=20); f.connect(H, 21); f.encoding = 'utf-8'
    if pw: f.login(user, pw)
    return f
def put(f, n, b, **k): return f.storbinary('STOR ' + n, io.BytesIO(b), blocksize=30000, **k)
def get(f, n, **k):
    o = []; f.retrbinary('RETR ' + n, o.append, **k); return b''.join(o)
def refused(f, n): # recusa no meio do envio: o ftplib nao le a resposta sozinho
    s = f.transfercmd('STOR ' + n)
    try: s.sendall(big)
    except OSError: pass
    s.close()
    try: return f.getresp()[:3]
    except ftplib.all_errors as e: return str(e)[:3]
def rd(p): return open('/data/' + p, 'rb').read()
big = os.urandom(5_000_123); small = os.urandom(70_001)
f = new(None)
ok('sem senha nao lista', fails(f.nlst, code='530')); ok('usuario errado', fails(f.login, 'root', '123456', code='530'))
ok('senha errada', fails(f.login, 'ps2', '000000', code='530')); f.login('ps2', '123456')
ok('unidades na raiz', f.nlst() == ['USB', 'MX4SIO', 'USB2', 'MMCE1', 'MC1'], f.nlst())
for n in ('/USB/DVD/jogo.iso', '/MX4SIO/jogo.iso', '/MMCE1/jogo.iso'):
    put(f, n, big); ok('envia e baixa ' + n, get(f, n) == big); ok('tamanho', f.size(n) == len(big))
    put(f, n, small); ok('troca ' + n, get(f, n) == small)
ok('sem sobra .tmp', not [a for _, _, c in os.walk('/data') for a in c if a.endswith('.tmp')])
put(f, '/USB/vazio.txt', b''); ok('arquivo vazio', get(f, '/USB/vazio.txt') == b''); put(f, '/USB/DVD/exato.bin', big[:131072]); ok('multiplo do bloco', rd('mass0/DVD/exato.bin') == big[:131072])
f.cwd('/USB/DVD'); ok('pwd', f.pwd() == '/USB/DVD'); f.cwd('..'); ok('cwd ..', f.pwd() == '/USB'); f.cwd('/'); f.cwd('usb'); ok('nome da unidade em minuscula', True); f.cwd('/')
nm = 'Ação & "Coração" 100%.txt'; put(f, '/USB/' + nm, b'oi'); ok('acentos', nm in f.nlst('/USB') and get(f, '/USB/' + nm) == b'oi')
m = {n: x for n, x in f.mlsd('/USB/DVD')}; ok('mlsd', m['jogo.iso']['size'] == str(len(small)) and m['jogo.iso']['type'] == 'file', m)
l = []; f.dir('-la', '/USB', l.append) if 0 else f.retrlines('LIST -la /USB', l.append); ok('list', any(x.startswith('drwx') and x.endswith(' DVD') for x in l), l)
f.mkd('/USB/muitos')
for i in range(150): open('/data/mass0/muitos/arquivo numero %03d.txt' % i, 'w').close()
ok('pasta com 150 itens', len(f.nlst('/USB/muitos')) == 150); ok('rmd cheia recusa', fails(f.rmd, '/USB/muitos', code='550'))
f.mkd('/USB/nova'); f.rmd('/USB/nova'); ok('mkd e rmd', not os.path.exists('/data/mass0/nova'))
f.rename('/USB/vazio.txt', '/USB/outro.txt'); ok('renomeia', os.path.exists('/data/mass0/outro.txt')); f.delete('/USB/outro.txt'); ok('apaga', not os.path.exists('/data/mass0/outro.txt'))
ok('renomear no MMCE recusa', fails(f.rename, '/MMCE1/jogo.iso', '/MMCE1/b.iso', code='553') and os.path.exists('/data/mmce0/jogo.iso'))
ok('mover entre unidades recusa', fails(f.rename, '/MX4SIO/jogo.iso', '/USB/b.iso', code='553')); ok('rename por cima recusa', fails(f.rename, '/USB/DVD/jogo.iso', '/USB/DVD/exato.bin', code='553'))
ok('sai da raiz com ..', fails(get, f, '/USB/../../../etc/passwd', code='550') and fails(get, f, '/../etc/passwd', code='550')); ok('dois pontos recusa', fails(put, f, '/USB/mc0:x', b'x', code='553'))
ok('enviar na raiz recusa', fails(put, f, '/solto.txt', b'x', code='553')); ok('apagar unidade recusa', fails(f.rmd, '/USB', code='550'))
for n in ('POPS.ELF', 'scph1001.bin', 'IOPRP252.IMG'): ok('Sony ' + n, fails(put, f, '/USB/' + n, b'x', code='553'))
open('/data/mass0/POPS.ELF', 'w').close(); ok('Sony baixar', fails(get, f, '/USB/POPS.ELF', code='550'))
put(f, '/MC1/save.bin', small); ok('memory card', rd('mc0/save.bin') == small); ok('memory card acima de 1 MB', refused(f, '/MC1/gde.bin') == '552' and not os.path.exists('/data/mc0/gde.bin')); put(f, '/MC1/save.bin', b'novo'); ok('memory card troca', rd('mc0/save.bin') == b'novo')
ok('continua download', get(f, '/USB/DVD/exato.bin', rest=100000) == big[100000:131072])
open('/data/mass0/meio.bin', 'wb').write(big[:2_000_000]); put(f, '/USB/meio.bin', big[2_000_000:], rest=2_000_000); ok('continua envio', rd('mass0/meio.bin') == big)
ok('continuar alem do fim recusa', fails(lambda: put(f, '/USB/meio.bin', b'x', rest=9_000_000)))
f.sendcmd('REST 0'); f.storbinary('APPE /USB/meio.bin', io.BytesIO(b'fim')); ok('APPE', rd('mass0/meio.bin') == big + b'fim')
put(f, '/USB/COVER/SLUS-21065_s.c16', b'x'); ok('ativo recusa', fails(f.sendcmd, 'PORT 127,0,0,1,9,9', code='502'))
f.af = socket.AF_INET6; ok('EPSV', f.sendcmd('EPSV').startswith('229')); f.af = socket.AF_INET
f.sendcmd('NOOP'); ok('linha gigante', fails(f.sendcmd, 'CWD ' + 'a' * 3000, code='500') and f.sendcmd('NOOP').startswith('200')); ok('comando desconhecido', fails(f.sendcmd, 'XYZ', code='502'))
# queda no meio: novo fica (para continuar), troca nao estraga o antigo
def drop(name, clean):
    g = new(); s = g.transfercmd('STOR ' + name); s.sendall(big[:1_500_000]); time.sleep(.3)
    if clean: g.sock.close(); g.file.close(); s.close()
    else:
        import struct
        s.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack('ii', 1, 0)); s.close()
        try: g.voidresp()
        except ftplib.all_errors: pass
        g.close()
    time.sleep(.5)
drop('/USB/DVD/jogo.iso', True); ok('programa fechado no meio: antigo intacto', rd('mass0/DVD/jogo.iso') == small)
drop('/USB/DVD/jogo.iso', False); ok('conexao cortada no meio: antigo intacto', rd('mass0/DVD/jogo.iso') == small)
drop('/MMCE1/jogo.iso', False); ok('MMCE cortado: antigo intacto', rd('mmce0/jogo.iso') == small)
drop('/USB/novo.iso', False); n = os.path.getsize('/data/mass0/novo.iso'); put(f, '/USB/novo.iso', big[n:], rest=n); ok('novo cortado continua', rd('mass0/novo.iso') == big, n)
ok('sem sobra .tmp depois das quedas', not [a for _, _, c in os.walk('/data') for a in c if a.endswith('.tmp')])
s = f.transfercmd('STOR /USB/cancela.bin'); s.sendall(b'x' * 100000); time.sleep(.2); f.sock.sendall(b'\xff\xf4\xff\xf2ABOR\r\n'); r = f.getmultiline(), f.getmultiline(); s.close(); ok('ABOR', r[0][:3] == '426' and r[1][:3] == '226', r)
# dois ao mesmo tempo, terceiro recusado, vaga parada cede
g = new(); res = {}
def w(c, n, b): put(c, n, b); res[n] = get(c, n) == b
a = threading.Thread(target=w, args=(f, '/USB/a.bin', big * 4)); b = threading.Thread(target=w, args=(g, '/MMCE1/b.bin', big[::-1])); a.start(); b.start(); time.sleep(.1)
def third():
    try: c = new(None); c.close(); return ''
    except ftplib.all_errors as e: return str(e)
t = third(); ok('terceiro recebe 421', t.startswith('421'), t); a.join(); b.join(); ok('dois ao mesmo tempo', res.get('/USB/a.bin') and res.get('/MMCE1/b.bin'), res)
for i in range(120): get(f, '/MC1/save.bin')
ok('120 arquivos pequenos seguidos', True)
time.sleep(10.5); f.sendcmd('NOOP'); h = new(); ok('vaga parada cede lugar', h.sendcmd('NOOP').startswith('200') and fails(g.sendcmd, 'NOOP'))
# parar no meio
s = f.transfercmd('STOR /USB/DVD/jogo.iso'); s.sendall(big[:900000]); time.sleep(.2); open('/data/parar', 'w').close()
for _ in range(100):
    if os.path.exists('/data/parou'): break
    time.sleep(.05)
ok('sair da tela no meio', os.path.exists('/data/parou') and rd('mass0/DVD/jogo.iso') == small); s.close(); time.sleep(.8)
f = new(None)
for i in range(5): fails(f.login, 'ps2', '1')
ok('trava depois de 5 senhas erradas', fails(f.login, 'ps2', '123456'))
print('FALHAS:', bad); sys.exit(bad > 0)
