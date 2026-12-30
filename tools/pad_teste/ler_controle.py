"""Le no Windows o que um controle USB (ou o dongle dele) manda, botao por botao, e grava num arquivo de texto.
Serve para montar o perfil PADS/<VID>_<PID>.pad e para saber por que o PS2 nao le um controle. So le: nao envia nada ao
controle e nao instala nada.   Uso: python ler_controle.py [VID]   (padrao 20BC; --lista mostra os aparelhos HID)"""
import ctypes as C, ctypes.wintypes as W, os, re, subprocess, sys, threading, time

hid, sa, k32 = C.WinDLL("hid"), C.WinDLL("setupapi"), C.WinDLL("kernel32", use_last_error=True)


class GUID(C.Structure):
    _fields_ = [("a", W.DWORD), ("b", W.WORD), ("c", W.WORD), ("d", C.c_ubyte * 8)]


class IFACE(C.Structure):
    _fields_ = [("cb", W.DWORD), ("guid", GUID), ("flags", W.DWORD), ("res", C.c_void_p)]


class DETAIL(C.Structure):
    _fields_ = [("cb", W.DWORD), ("path", W.WCHAR * 512)]


class CAPS(C.Structure):
    _fields_ = [("usage", W.USHORT), ("page", W.USHORT), ("inp", W.USHORT), ("out", W.USHORT), ("feat", W.USHORT),
                ("rest", W.USHORT * 27)]


sa.SetupDiGetClassDevsW.restype = C.c_void_p
sa.SetupDiGetClassDevsW.argtypes = [C.POINTER(GUID), W.LPCWSTR, W.HWND, W.DWORD]
sa.SetupDiEnumDeviceInterfaces.argtypes = [C.c_void_p, C.c_void_p, C.POINTER(GUID), W.DWORD, C.POINTER(IFACE)]
sa.SetupDiGetDeviceInterfaceDetailW.argtypes = [C.c_void_p, C.POINTER(IFACE), C.POINTER(DETAIL), W.DWORD, C.c_void_p, C.c_void_p]
sa.SetupDiDestroyDeviceInfoList.argtypes = [C.c_void_p]
k32.CreateFileW.restype = C.c_void_p
k32.CreateFileW.argtypes = [W.LPCWSTR, W.DWORD, W.DWORD, C.c_void_p, W.DWORD, W.DWORD, C.c_void_p]
k32.ReadFile.argtypes = [C.c_void_p, C.c_void_p, W.DWORD, C.POINTER(W.DWORD), C.c_void_p]
hid.HidD_GetPreparsedData.argtypes = [C.c_void_p, C.POINTER(C.c_void_p)]
hid.HidP_GetCaps.argtypes = [C.c_void_p, C.POINTER(CAPS)]
hid.HidD_GetProductString.argtypes = [C.c_void_p, C.c_void_p, W.ULONG]
BAD = C.c_void_p(-1).value


def aparelhos():
    g = GUID()
    hid.HidD_GetHidGuid(C.byref(g))
    h = sa.SetupDiGetClassDevsW(C.byref(g), None, None, 0x12)  # presentes, por interface
    i, out = 0, []
    while True:
        f = IFACE()
        f.cb = C.sizeof(IFACE)
        if not sa.SetupDiEnumDeviceInterfaces(h, None, C.byref(g), i, C.byref(f)):
            break
        i += 1
        d = DETAIL()
        d.cb = 8 if C.sizeof(C.c_void_p) == 8 else 6
        if sa.SetupDiGetDeviceInterfaceDetailW(h, C.byref(f), C.byref(d), C.sizeof(d), None, None):
            out.append(d.path)
    sa.SetupDiDestroyDeviceInfoList(h)
    return out


class Leitor:
    def __init__(self, path):
        self.path, self.n, self.last, self.kinds, self.err = path, 0, b"", {}, 0
        m = re.search(r"#([^#]*vid[^#]*)#", path, re.I)
        self.nome = m.group(1) if m else path
        q = k32.CreateFileW(path, 0, 3, None, 3, 0, None)
        self.caps, self.prod = CAPS(), ""
        if q != BAD:
            pp = C.c_void_p()
            if hid.HidD_GetPreparsedData(q, C.byref(pp)):
                hid.HidP_GetCaps(pp, C.byref(self.caps))
                hid.HidD_FreePreparsedData(pp)
            b = C.create_unicode_buffer(128)
            if hid.HidD_GetProductString(q, b, 256):
                self.prod = b.value
            k32.CloseHandle(C.c_void_p(q))

    def abre(self):
        self.h = k32.CreateFileW(self.path, 0x80000000, 3, None, 3, 0, None)
        if self.h == BAD:
            self.err = C.get_last_error()
            return False
        threading.Thread(target=self._le, daemon=True).start()
        return True

    def _le(self):
        size = self.caps.inp or 64
        b, got = C.create_string_buffer(size), W.DWORD()
        while k32.ReadFile(self.h, b, size, C.byref(got), None):
            r = b.raw[: got.value]
            self.n += 1
            self.kinds[r[:1]] = r  # o ultimo de cada tipo de relatorio
            self.last = r
        self.err = C.get_last_error()

    def descr(self):
        c = self.caps
        return "%s | %s | pagina %02X uso %02X | entrada %d saida %d bytes" % (self.nome, self.prod, c.page, c.usage, c.inp, c.out)


PASSOS = ["NADA (solte tudo)", "A (o de baixo)", "B (o da direita)", "X (o da esquerda)", "Y (o de cima)", "L1", "R1", "L2",
          "R2", "SELECT", "START", "L3 (apertar o analogico esquerdo)", "R3 (apertar o analogico direito)", "direcional CIMA",
          "direcional BAIXO", "direcional ESQUERDA", "direcional DIREITA", "analogico ESQUERDO todo para a DIREITA",
          "analogico ESQUERDO todo para BAIXO", "analogico DIREITO todo para a DIREITA", "analogico DIREITO todo para BAIXO",
          "NADA (solte tudo)"]


def main():
    arg = sys.argv[1] if len(sys.argv) > 1 else "20BC"
    todos = [Leitor(p) for p in aparelhos()]
    if arg == "--lista":
        print("\n".join(x.descr() for x in todos) or "nenhum")
        return 0
    meus = [x for x in todos if re.search(r"vid_" + arg, x.path, re.I)]
    if not meus:
        print("Nao achei o controle %s. Ligue o dongle neste PC, ligue o controle e rode de novo." % arg)
        return 1
    saida = os.path.join(os.path.dirname(os.path.abspath(__file__)), "leitura_%s.txt" % arg)
    with open(saida, "w", encoding="utf-8") as f:
        def diz(s, tela=True):
            f.write(s + "\n")
            f.flush()
            if tela:
                print(s)

        usb = subprocess.run(["powershell", "-NoProfile", "-Command",
                              "Get-PnpDevice -PresentOnly | ? InstanceId -match 'VID_%s' | %% { $_.Class + ' | ' + $_.FriendlyName "
                              "+ ' | ' + $_.InstanceId + ' | ' + (($_ | Get-PnpDeviceProperty DEVPKEY_Device_CompatibleIds).Data -join ' ') }" % arg],
                             capture_output=True, text=True, errors="replace").stdout
        diz("== Windows\n" + usb, False)
        for i, x in enumerate(meus):
            diz("Parte %d: %s%s" % (i, x.descr(), "" if x.abre() else " | NAO ABRIU, erro %d" % x.err))
        time.sleep(1)
        print("\nEm cada passo: segure o botao pedido no controle e, segurando, aperte ENTER no teclado do PC.\n")
        for p in PASSOS:
            antes = [x.n for x in meus]
            input("  %s  -> ENTER " % p)
            diz("[%s]" % p, False)
            for i, x in enumerate(meus):
                diz("  parte %d: %d relatorios novos" % (i, x.n - antes[i]), False)
                for r in x.kinds.values():
                    diz("    " + r.hex(" "), False)
    print("\nPronto. Gravado em", saida)
    if not any(x.n for x in meus):
        print("ATENCAO: o controle nao mandou nada. Confira se ele esta ligado e conectado ao dongle.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
