#!/usr/bin/env python3
"""Servidor SMB2 de teste, so leitura, que exige senha e assinatura como o Windows 11 24H2. So biblioteca padrao.
Uso: python servidor.py <pasta> [--porta 1445] [--dialetos 0210,0300] [--sem-assinatura]
Usuario "ps2", senha "teste123" (so deste teste). Recusa pedido sem assinatura ou com assinatura errada."""
import argparse, hashlib, hmac, os, socket, struct, sys, threading, time

USER, PASSWORD, SHARE = 'ps2', 'teste123', 'ps2smb'
ap = argparse.ArgumentParser()
ap.add_argument('pasta')
ap.add_argument('--porta', type=int, default=1445)
ap.add_argument('--host', default='127.0.0.1')
ap.add_argument('--dialetos', default='0202,0210,0300,0302')
ap.add_argument('--sem-assinatura', action='store_true')
A = ap.parse_args()
DIALECTS = [int(x, 16) for x in A.dialetos.split(',')]
ROOT = os.path.realpath(A.pasta)
T0 = time.time()

def log(*a):
    print('%7.2f' % (time.time() - T0), *a, flush=True)

def md4(m):
    r = lambda x, n: ((x << n) | (x >> (32 - n))) & 0xffffffff
    s = [0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476]
    m2 = m + b'\x80' + b'\0' * ((55 - len(m)) % 64) + struct.pack('<Q', len(m) * 8)
    for o in range(0, len(m2), 64):
        x = struct.unpack('<16I', m2[o:o + 64]); a, b, c, d = s
        for i in range(48):
            if i < 16: f, k, g, n = (b & c) | (~b & d), i, 0, (3, 7, 11, 19)
            elif i < 32: f, k, g, n = (b & c) | (b & d) | (c & d), (i % 4) * 4 + (i - 16) // 4, 0x5a827999, (3, 5, 9, 13)
            else: f, k, g, n = b ^ c ^ d, int('{:04b}'.format(i - 32)[::-1], 2), 0x6ed9eba1, (3, 9, 11, 15)
            a, b, c, d = d, r((a + (f & 0xffffffff) + x[k] + g) & 0xffffffff, n[i % 4]), b, c
        s = [(p + q) & 0xffffffff for p, q in zip(s, (a, b, c, d))]
    return struct.pack('<4I', *s)
assert md4(b'abc').hex() == 'a448017aaf21d8525fc10ae87aa6729d'

# AES-128 so para cifrar (CMAC do SMB 3.0)
def _sbox():
    p = q = 1; s = [0] * 256
    while True:
        p = p ^ ((p << 1) & 255) ^ (0x1b if p & 128 else 0)
        q ^= q << 1; q ^= q << 2; q ^= q << 4; q &= 255
        if q & 128: q ^= 9
        r = lambda n: ((q << n) | (q >> (8 - n))) & 255
        s[p] = q ^ r(1) ^ r(2) ^ r(3) ^ r(4) ^ 0x63
        if p == 1: break
    s[0] = 0x63
    return s
SB = _sbox(); xt = lambda a: ((a << 1) & 255) ^ (0x1b if a & 128 else 0)
def aes(key, blk):
    w = [list(key[i:i + 4]) for i in range(0, 16, 4)]; rc = 1
    for i in range(4, 44):
        t = w[i - 1]
        if i % 4 == 0: t = [SB[t[1]] ^ rc, SB[t[2]], SB[t[3]], SB[t[0]]]; rc = xt(rc)
        w.append([a ^ b for a, b in zip(w[i - 4], t)])
    rk = [sum(w[i:i + 4], []) for i in range(0, 44, 4)]; s = [a ^ b for a, b in zip(blk, rk[0])]
    for n in range(1, 11):
        s = [SB[s[(i + (i % 4) * 4) % 16]] for i in range(16)]
        if n < 10:
            s = [xt(s[c + i]) ^ xt(s[c + (i + 1) % 4]) ^ s[c + (i + 1) % 4] ^ s[c + (i + 2) % 4] ^ s[c + (i + 3) % 4]
                 for c in range(0, 16, 4) for i in range(4)]
        s = [a ^ b for a, b in zip(s, rk[n])]
    return bytes(s)
assert aes(bytes(range(16)), bytes.fromhex('00112233445566778899aabbccddeeff')).hex() == '69c4e0d86a7b0430d8cdb78070b4c55a'
def cmac(key, m):
    dbl = lambda b: (((int.from_bytes(b, 'big') << 1) & ((1 << 128) - 1)) ^ (0x87 if b[0] & 128 else 0)).to_bytes(16, 'big')
    k = dbl(aes(key, bytes(16))); n = max(1, (len(m) + 15) // 16); last = m[(n - 1) * 16:]
    if len(last) < 16: k = dbl(k); last = last + b'\x80' + bytes(15 - len(last))
    c = bytes(16)
    for i in range(n - 1): c = aes(key, bytes(a ^ b for a, b in zip(c, m[i * 16:i * 16 + 16])))
    return aes(key, bytes(a ^ b ^ d for a, b, d in zip(c, last, k)))
assert cmac(bytes.fromhex('2b7e151628aed2a6abf7158809cf4f3c'), b'').hex() == 'bb1d6929e95937287fa37d129b756746'

u16 = lambda s: s.encode('utf-16-le')
hm = lambda k, m: hmac.new(k, m, hashlib.md5).digest()
FT = 0x01da000000000000

class Conn:
    def __init__(self, s, peer):
        self.s, self.peer, self.dial, self.key, self.auth = s, peer, 0, None, False
        self.files, self.nfid, self.reads, self.bytes, self.signed, self.t = {}, 0, 0, 0, 0, time.time()

    def rx(self, n):
        b = b''
        while len(b) < n:
            p = self.s.recv(n - len(b))
            if not p: raise EOFError
            b += p
        return b

    def mac(self, m):
        return cmac(self.key, m) if self.dial >= 0x300 else hmac.new(self.key, m, hashlib.sha256).digest()[:16]

    def reply(self, h, body, status=0, sid=1, tid=1):
        cmd, mid = struct.unpack('<H', h[12:14])[0], h[24:32]
        fl = 1 | (8 if self.auth and self.key and not A.sem_assinatura else 0)
        m = b'\xfeSMB' + struct.pack('<HHIHHII', 64, 1 if cmd else 0, status, cmd, 32, fl, 0) + mid + struct.pack('<IIQ', 0, tid, sid) + bytes(16) + body
        if fl & 8 and self.auth: m = m[:48] + self.mac(m) + m[64:]
        self.s.sendall(struct.pack('>I', len(m)) + m)

    def err(self, h, st):
        self.reply(h, struct.pack('<HHI', 9, 0, 0) + b'\0', st)

    def path(self, n):
        p = os.path.realpath(os.path.join(ROOT, n.replace('\\', '/').strip('/')))
        return p if p == ROOT or p.startswith(ROOT + os.sep) else None

    def neg(self, h, d):
        if len(DIALECTS) == 0: raise EOFError
        off = [struct.unpack('<H', d[36 + i * 2:38 + i * 2])[0] for i in range(struct.unpack('<H', d[2:4])[0])]
        ok = [x for x in off if x in DIALECTS]
        log(self.peer, 'NEGOTIATE', [hex(x) for x in off], '->', hex(max(ok)) if ok else 'recusado')
        if not ok: return self.err(h, 0xC00000BB)
        self.dial = max(ok)
        self.reply(h, struct.pack('<HHHH', 65, 1 if A.sem_assinatura else 3, self.dial, 0) + bytes(16) +
                   struct.pack('<IIIIQQHHI', 0, 65536 * 8, 65536 * 8, 65536 * 8, FT, 0, 128, 0, 0), sid=0, tid=0)

    def sess(self, h, d):
        o, n = struct.unpack('<HH', d[12:16]); blob = d[o - 64:o - 64 + n]; i = blob.find(b'NTLMSSP\0')
        if i < 0: return self.err(h, 0xC000000D)
        b = blob[i:]
        if b[8] == 1:
            self.chal = os.urandom(8); dom = u16('TESTE')
            ti = struct.pack('<HH', 2, len(dom)) + dom + struct.pack('<HH', 1, len(dom)) + dom + struct.pack('<HHQ', 7, 8, FT) + bytes(4)
            t = b'NTLMSSP\0' + struct.pack('<IHHII', 2, len(dom), len(dom), 56, 0x628a8235) + self.chal + bytes(8) + \
                struct.pack('<HHI', len(ti), len(ti), 56 + len(dom)) + bytes(8) + dom + ti
            return self.reply(h, struct.pack('<HHHH', 9, 0, 72, len(t)) + t, 0xC0000016, tid=0)
        f = lambda p: b[struct.unpack('<I', b[p + 4:p + 8])[0]:][:struct.unpack('<H', b[p:p + 2])[0]]
        nt, dom, user, ek = f(20), f(28), f(36).decode('utf-16-le'), f(52)
        k = hm(md4(u16(PASSWORD)), u16(user.upper()) + dom)
        if user.lower() != USER or hm(k, self.chal + nt[16:]) != nt[:16]:
            log(self.peer, 'LOGIN recusado'); return self.err(h, 0xC000006D)
        key = hm(k, nt[:16])
        if struct.unpack('<I', b[60:64])[0] & 0x40000000 and len(ek) == 16: # KEY_EXCH: RC4
            S = list(range(256)); j = 0
            for x in range(256): j = (j + S[x] + key[x % 16]) & 255; S[x], S[j] = S[j], S[x]
            x = j = 0; out = []
            for c in ek: x = (x + 1) & 255; j = (j + S[x]) & 255; S[x], S[j] = S[j], S[x]; out.append(c ^ S[(S[x] + S[j]) & 255])
            key = bytes(out)
        if self.dial >= 0x300:
            key = hmac.new(key, b'\0\0\0\1SMB2AESCMAC\0\0SmbSign\0\0\0\0\x80', hashlib.sha256).digest()[:16]
        self.key, self.auth = key, True
        log(self.peer, 'LOGIN ok, dialeto', hex(self.dial))
        self.reply(h, struct.pack('<HHHH', 9, 0, 72, 0), tid=0)

    def create(self, h, d):
        o, n = struct.unpack('<HH', d[44:48]); name = d[o - 64:o - 64 + n].decode('utf-16-le'); p = self.path(name)
        ok = p and os.path.exists(p); log(self.peer, 'OPEN', repr(name), 'ok' if ok else 'NAO EXISTE')
        if not ok: return self.err(h, 0xC0000034)
        self.nfid += 1; isd = os.path.isdir(p); size = 0 if isd else os.path.getsize(p)
        self.files[self.nfid] = [p, None if isd else open(p, 'rb'), size, False]
        self.reply(h, struct.pack('<HBBIQQQQQQII', 89, 0, 0, 1, FT, FT, FT, FT, size, size, 16 if isd else 32, 0) + struct.pack('<QQ', self.nfid, 1) + bytes(8))

    def run(self):
        while True:
            n = struct.unpack('>I', self.rx(4))[0] & 0xffffff; m = self.rx(n); pos = 0
            if m[:4] == b'\xffSMB': log(self.peer, 'SMB1 recusado'); return
            while True: # pedidos encadeados
                nx = struct.unpack('<I', m[pos + 20:pos + 24])[0]; one = m[pos:pos + nx] if nx else m[pos:]
                if self.one(one[:64], one[64:], one) is False: return
                if not nx: break
                pos += nx

    def one(self, h, d, m):
        cmd = struct.unpack('<H', h[12:14])[0]
        if cmd > 1:
            if not self.auth: self.err(h, 0xC0000022); return
            if not A.sem_assinatura:
                good = struct.unpack('<I', h[16:20])[0] & 8 and self.mac(m[:48] + bytes(16) + m[64:]) == m[48:64]
                if not good: log(self.peer, 'SEM ASSINATURA ou errada, comando', cmd); self.err(h, 0xC0000022); return
                self.signed += 1
        fid = lambda o: self.files.get(struct.unpack('<Q', d[o:o + 8])[0])
        if cmd == 0: self.neg(h, d)
        elif cmd == 1: self.sess(h, d)
        elif cmd == 3:
            o, n = struct.unpack('<HH', d[4:8]); unc = d[o - 64:o - 64 + n].decode('utf-16-le'); s = unc.split('\\')[-1].lower()
            log(self.peer, 'TREE', unc)
            if s not in (SHARE, 'ipc$'): self.err(h, 0xC00000CC)
            else: self.reply(h, struct.pack('<HBBIII', 16, 1, 0, 0, 0, 0x001f01ff))
        elif cmd == 5: self.create(h, d)
        elif cmd == 6:
            f = self.files.pop(struct.unpack('<Q', d[8:16])[0], None)
            if f and f[1]: f[1].close()
            self.reply(h, struct.pack('<HHIQQQQQQI', 60, 0, 0, FT, FT, FT, FT, f[2] if f else 0, f[2] if f else 0, 32))
        elif cmd == 8:
            n, off = struct.unpack('<IQ', d[4:16]); f = fid(16)
            if not f or not f[1]: self.err(h, 0xC0000008); return
            f[1].seek(off); b = f[1].read(n)
            if not b: self.err(h, 0xC0000011); return
            self.reads += 1; self.bytes += len(b)
            if self.reads in (1, 10, 100) or self.reads % 1000 == 0: log(self.peer, 'READ n=%d total=%d KB assinados=%d' % (self.reads, self.bytes // 1024, self.signed))
            self.reply(h, struct.pack('<HBBIII', 17, 80, 0, len(b), 0, 0) + b)
        elif cmd == 14:
            f = fid(8)
            if not f or f[1]: self.err(h, 0xC000000D); return
            if f[3] and not d[3] & 3: self.err(h, 0x80000006); return
            f[3] = True; cl = d[2]; ents = []
            for x in ['.', '..'] + sorted(os.listdir(f[0])):
                p = os.path.join(f[0], x); isd = os.path.isdir(p); sz = 0 if isd else os.path.getsize(p); w = u16(x)
                e = struct.pack('<IIQQQQQQII', 0, 0, FT, FT, FT, FT, sz, sz, 16 if isd else 32, len(w))
                e += {1: b'', 2: bytes(4), 3: bytes(30), 37: bytes(4 + 1 + 1 + 24 + 2 + 8), 38: bytes(4 + 4 + 8)}.get(cl, b'') + w
                ents.append(e)
            out = b''
            for i, e in enumerate(ents):
                if i < len(ents) - 1: e += bytes(-len(e) % 8); e = struct.pack('<I', len(e)) + e[4:]
                else: e = b'\0\0\0\0' + e[4:]
                out += e
            self.reply(h, struct.pack('<HHI', 9, 72, len(out)) + out)
        elif cmd == 16:
            f = fid(24); it, cl = d[2], d[3]
            if not f: self.err(h, 0xC0000008); return
            std = struct.pack('<QQIBBH', f[2], f[2], 1, 0, 0 if f[1] else 1, 0); at = 32 if f[1] else 16
            if it == 1 and cl == 5: b = std
            elif it == 1 and cl == 34: b = struct.pack('<QQQQQQII', FT, FT, FT, FT, f[2], f[2], at, 0)
            elif it == 1 and cl == 18: b = struct.pack('<QQQQII', FT, FT, FT, FT, at, 0) + std + struct.pack('<QIIQIII', 1, 0, 0x120089, 0, 0, 0, 0)
            else: log(self.peer, 'QUERY_INFO', it, cl, 'nao feito'); self.err(h, 0xC00000BB); return
            self.reply(h, struct.pack('<HHI', 9, 72, len(b)) + b)
        elif cmd in (2, 4, 13): self.reply(h, struct.pack('<HH', 4, 0))
        elif cmd == 9: self.err(h, 0xC0000022)
        else: log(self.peer, 'comando', cmd, 'nao feito'); self.err(h, 0xC00000BB)

def serve(s, peer):
    c = Conn(s, peer); log(peer, 'conectou')
    try: c.run()
    except (EOFError, OSError): pass
    except Exception as e: log(peer, 'ERRO', repr(e))
    log(peer, 'saiu: %d leituras, %d KB, %d pedidos assinados' % (c.reads, c.bytes // 1024, c.signed)); s.close()

L = socket.socket(); L.bind((A.host, A.porta)); L.listen(8)
log('servidor na porta', A.porta, 'dialetos', A.dialetos, 'sem assinatura' if A.sem_assinatura else 'assinatura exigida')
while True:
    s, p = L.accept()
    if p[0] != A.host: s.close(); continue # so este PC
    s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    threading.Thread(target=serve, args=(s, p[1]), daemon=True).start()
