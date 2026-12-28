# -*- coding: utf-8 -*-
"""Chay tu dong cac ca kiem thu trong bao cao (Bang 4.5, Bang 4.6, muc 4.4.1).

  python kiem_thu.py
      Kiem thu voi pop3_server.exe cua nhom. Chay tren ban sao du lieu trong thu muc tam,
      khong dung toi server/data va client/Inbox that.
  python kiem_thu.py --ngoai <ip> <cong> <user> <mat_khau>
      Kiem thu pop3_client.exe voi may chu co san (vi du hMailServer). Can it nhat 2 thu.
      Khong xoa thu nao tren may chu do.
"""
import os, poplib, shutil, socket, subprocess, sys, tempfile, threading, time

ROOT = os.path.dirname(os.path.abspath(__file__))
EXE = ".exe" if os.name == "nt" else ".bin"
SERVER = os.path.join(ROOT, "bin", "pop3_server" + EXE)
CLIENT = os.path.join(ROOT, "bin", "pop3_client" + EXE)
LOG = open(os.path.join(ROOT, "ket_qua_kiem_thu.txt"), "w", encoding="utf-8")
results = []


def say(text=""):
    LOG.write(text + "\n")
    LOG.flush()
    print(text.encode("ascii", "replace").decode())


def check(code, name, conds, evidence=""):
    """conds: danh sach (mo ta, dung/sai)."""
    ok = all(c[1] for c in conds)
    results.append((code, name, ok))
    say("[%s] %s - %s" % ("DAT" if ok else "KHONG DAT", code, name))
    for desc, good in conds:
        say("    %s %s" % ("+" if good else "x", desc))
    LOG.write("    --- Ket qua thuc te ---\n")
    for line in evidence.replace("\r", "").splitlines():
        LOG.write("    | " + line + "\n")
    LOG.write("\n")


def free_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    port = s.getsockname()[1]
    s.close()
    return port


class App:
    """Chay mot chuong trinh dong lenh, go lenh va doc man hinh."""

    def __init__(self, exe, cwd, args=()):
        self.path = os.path.join(cwd, "out_%d.log" % time.time_ns())
        self.out = open(self.path, "wb")
        self.p = subprocess.Popen([exe] + list(args), cwd=cwd, stdin=subprocess.PIPE,
                                  stdout=self.out, stderr=subprocess.STDOUT)
        self.pos = 0
        self.wait_idle()

    def _size(self):
        return os.path.getsize(self.path)

    def wait_idle(self, quiet=0.35, limit=20):
        end = time.time() + limit
        last, since = -1, time.time()
        while time.time() < end:
            n = self._size()
            if n != last:
                last, since = n, time.time()
            elif time.time() - since >= quiet:
                return
            time.sleep(0.05)

    def wait_prompt(self, before, limit=20):
        """Cho den khi chuong trinh in xong va hien dau nhac tiep theo."""
        end = time.time() + limit
        while time.time() < end and self.p.poll() is None:
            if self._size() > before:
                with open(self.path, "rb") as f:
                    f.seek(-2, os.SEEK_END)
                    if f.read() in (b"> ", b": "):
                        self.wait_idle(0.15)
                        return
            time.sleep(0.03)

    def cmd(self, *lines):
        """Go tung dong, tra ve phan man hinh moi hien ra."""
        for line in lines:
            before = self._size()
            self.p.stdin.write((line + "\n").encode())
            self.p.stdin.flush()
            self.wait_prompt(before)
        if not lines:
            self.wait_idle()
        with open(self.path, "rb") as f:
            f.seek(self.pos)
            data = f.read()
        self.pos += len(data)
        return data.decode("utf-8", "replace")

    def kill(self):
        self.p.kill()
        self.p.wait()
        self.out.close()

    def close(self):
        try:
            self.p.stdin.write(b"exit\n")
            self.p.stdin.flush()
            return self.p.wait(10)
        except Exception:
            self.kill()
            return None
        finally:
            self.out.close()


def emls(path):
    return sorted(x for x in os.listdir(path) if x.lower().endswith(".eml")) if os.path.isdir(path) else []


def client_cases(work, host, port, user, pw, external):
    """TC-C01 .. TC-C08"""
    c = App(CLIENT, work)
    c.cmd()
    inbox = os.path.join(work, "client", "Inbox")
    o = c.cmd("open %s %s" % (host, port))
    check("TC-C01", "Mo ket noi TCP (open)", [("nhan dong chao +OK", "S: +OK" in o)], o)

    bad = c.cmd("login " + user, pw + "_sai")
    good = c.cmd("login " + user, pw)
    check("TC-C02", "Xac thuc dang nhap (login)", [
        ("sai mat khau bao -ERR", "-ERR" in bad),
        ("van giu ket noi, nhap lai dung thi +OK", good.count("S: +OK") == 2)], bad + good)

    st, ls, l1 = c.cmd("stat"), c.cmd("list"), c.cmd("list 1")
    cnt, total = [int(x) for x in st.split("+OK")[1].split()[:2]]
    rows = [r.split() for r in ls.splitlines() if r.startswith("   ")]
    check("TC-C03", "Truy van STAT va LIST", [
        ("list co dung so thu cua stat (%d)" % cnt, len(rows) == cnt),
        ("tong kich thuoc khop (%d byte)" % total, sum(int(r[1]) for r in rows) == total),
        ("list 1 tra dung thu 1", "+OK 1 " + rows[0][1] in l1)], st + ls + l1)

    o = c.cmd("retr 1")
    saved = o.split(" -> ")[1].split(".eml")[0] + ".eml"
    raw = open(os.path.join(work, saved), "rb").read()
    dots = [l for l in raw.split(b"\r\n") if l.startswith(b".")]
    conds = [("luu vao thu muc rieng cua tai khoan, ten co _msg1_", "_msg1_" in saved and user.split("@")[0] in saved),
             ("tep .eml khong rong", len(raw) > 0)]
    if not external:
        src = open(os.path.join(work, "server", "data", "mailboxes", user, "1.eml"), "rb").read()
        norm = lambda b: b.replace(b"\r\n", b"\n").rstrip(b"\n")
        conds += [("noi dung giong het ban goc tren Server", norm(raw) == norm(src)),
                  ("dong bat dau bang dau cham con nguyen", len(dots) >= 1)]
    check("TC-C04", "Tai thu va Byte-Unstuffing (retr)", conds, o)

    o1, o2, o3, o4 = c.cmd("dele 2"), c.cmd("stat"), c.cmd("rset"), c.cmd("stat")
    check("TC-C05", "Xoa logic va hoan tac (dele, rset)", [
        ("sau dele 2 con %d thu" % (cnt - 1), "+OK %d " % (cnt - 1) in o2),
        ("sau rset du %d thu" % cnt, "+OK %d %d" % (cnt, total) in o4)], o1 + o2 + o3 + o4)

    o1 = c.cmd("close")
    o2 = c.cmd("view 1")
    check("TC-C07", "Doc thu ngoai tuyen (view)", [
        ("da ngat ket noi", "signing off" in o1 or "+OK" in o1),
        ("van doc duoc thu cuc bo #1", "[FILE]" in o2 and "Subject" in o2)], o1 + o2)
    c.close()

    c = App(CLIENT, work)
    c.cmd()
    d = os.path.join(inbox, user)
    n0 = len(emls(d))
    fetch = "fetchall %s %s %s" % (host, user, port)
    a = c.cmd(fetch, pw, "N")
    n1 = len(emls(d))
    b = c.cmd(fetch, pw, "N")
    n2 = len(emls(d))
    conds = [("lan 1 tai cac thu chua co", n1 == n0 + cnt - 1 and a.count("[SKIP]") == 1),
             ("lan 2 bo qua toan bo thu da tai", b.count("[SKIP]") == cnt and n2 == n1),
             ("chon N thi khong gui DELE", "marked for deletion" not in a + b)]
    if not external:
        y = c.cmd(fetch, pw, "Y")
        conds.append(("chon Y thi xoa %d thu tren Server" % cnt, y.count("marked for deletion") == cnt and
                      not emls(os.path.join(work, "server", "data", "mailboxes", user))))
        conds.append(("thu tren may van con du", len(emls(d)) == n2))
        b += y
    check("TC-C06", "Dong bo tu dong (fetchall)", conds, a + b)

    before = len(emls(d))
    o = c.cmd("stat", "retr abc", "open 127.0.0.1 %d" % free_port())
    o += c.cmd("open %s %s" % (host, port), "login " + user, pw, "retr 99", "stat", "close")
    check("TC-C08", "Xu ly loi va nhap lieu sai", [
        ("chua dang nhap thi chan lenh", "Chua dang nhap" in o),
        ("retr abc bao loi, khong van", "msg_id khong hop le" in o),
        ("sai cong bao khong ket noi duoc", "Khong ket noi duoc toi" in o),
        ("retr 99 bao -ERR va khong tao tep", "-ERR" in o and len(emls(d)) == before),
        ("chuong trinh van chay", c.p.poll() is None)], o)
    c.close()


def raw_session(port, steps):
    s = socket.create_connection(("127.0.0.1", port), timeout=10)
    f = s.makefile("rb")
    line = lambda: f.readline().decode("utf-8", "replace").rstrip("\r\n")
    log = ["S: " + line()]
    for cmd in steps:
        s.sendall(cmd.encode() + b"\r\n")
        log.append("C: " + cmd)
        log.append("S: " + line())
        name = cmd.split()[0].upper()
        if log[-1].startswith("S: +OK") and (name in ("RETR", "TOP") or cmd.upper() in ("LIST", "UIDL")):
            while log[-1] != "S: .":
                log.append("S: " + line())
    s.close()
    return log


TELNET = ["STAT", "PASS 123456", "user nguyenvana", "PASS 123456", "NOOP", "STAT", "LIST", "RETR 1",
          "DELE 2", "RSET", "QUIT"]
TELNET_KEY = ["S: +OK POP3 server ready", "S: -ERR Not authenticated", "S: -ERR Send USER first",
              "S: +OK User accepted", "S: +OK Mailbox locked and ready (2 messages)", "S: +OK", "S: +OK 2 601",
              "S: +OK 2 messages (601 octets)", "S: 1 352", "S: 2 249", "S: +OK 352 octets",
              "S: ..Day la dong bat dau bang dau cham de kiem thu Byte-Stuffing.", "S: ...",
              "S: +OK Message 2 marked for deletion", "S: +OK Reset complete (2 messages)",
              "S: +OK POP3 server signing off (0 message(s) deleted)"]


def smtp_cut(port, tail):
    s = socket.create_connection(("127.0.0.1", port), timeout=10)
    f = s.makefile("rb")
    f.readline()
    for cmd in (b"EHLO test", b"MAIL FROM:<a@local>", b"RCPT TO:<admin>", b"DATA"):
        s.sendall(cmd + b"\r\n")
        while f.readline()[3:4] == b"-":
            pass
    s.sendall(tail)
    s.shutdown(socket.SHUT_RDWR)
    f.close()
    s.close()
    time.sleep(0.7)


def retr_cut(work):
    """May chu gia ngat ket noi giua RETR 2."""
    ls = socket.socket()
    ls.bind(("127.0.0.1", 0))
    ls.listen(1)
    got = []

    def run():
        c, _ = ls.accept()
        f = c.makefile("rb")
        c.sendall(b"+OK\r\n")
        for l in f:
            l = l.strip().decode()
            got.append(l)
            if l == "LIST":
                c.sendall(b"+OK\r\n1 9\r\n2 9\r\n.\r\n")
            elif l.startswith("UIDL"):
                c.sendall(("+OK %s uid%s\r\n" % (l[5:], l[5:])).encode())
            elif l == "RETR 1":
                c.sendall(b"+OK\r\nSubject: a\r\n\r\ndu\r\n.\r\n")
            elif l == "RETR 2":
                c.sendall(b"+OK\r\nSubject: b\r\n\r\nnua chu")
                c.shutdown(socket.SHUT_RDWR)
                c.close()
                return
            else:
                c.sendall(b"+OK 2 18\r\n")

    threading.Thread(target=run, daemon=True).start()
    c = App(CLIENT, work)
    c.cmd()
    o = c.cmd("fetchall 127.0.0.1 thucut %d" % ls.getsockname()[1], "x")
    c.close()
    return o, emls(os.path.join(work, "client", "Inbox", "thucut")), got


def server_cases(work, reset):
    """TC-S01 .. TC-S09 va muc 4.4.1"""
    pop, smtp = free_port(), free_port()
    boxes = os.path.join(work, "server", "data", "mailboxes")
    box = os.path.join(boxes, "nguyenvana")
    srv = App(SERVER, work, [str(pop), str(smtp)])
    o = srv.cmd("start", "users", "adduser testdemo", "mk123")
    c = App(CLIENT, work)
    c.cmd()
    o2 = c.cmd("open 127.0.0.1 %d" % pop, "login testdemo", "mk123", "close")
    cfg = open(os.path.join(work, "server", "data", "config.txt"), encoding="utf-8").read()
    check("TC-S01", "Khoi dong va them tai khoan nong (adduser)", [
        ("POP3 va SMTP deu khoi dong", "POP3 Server started" in o and "SMTP Server started" in o),
        ("ghi vao config.txt", "\ntestdemo:mk123" in cfg),
        ("tu tao thu muc hop thu", os.path.isdir(os.path.join(boxes, "testdemo"))),
        ("dang nhap duoc ngay, khong can restart", "locked and ready" in o2)], o + o2)
    c.close()

    log = raw_session(pop, TELNET)
    check("4.4.1", "Giao thuc tho (tuong duong Telnet)",
          [("co dong: " + k, k in log) for k in TELNET_KEY], "\n".join(log))

    c1, c2 = App(CLIENT, work), App(CLIENT, work)
    c1.cmd(), c2.cmd(), srv.cmd()
    a = c1.cmd("open 127.0.0.1 %d" % pop, "login nguyenvana", "123456")
    b = c2.cmd("open 127.0.0.1 %d" % pop, "login nguyenvana", "123456")
    s = srv.cmd("status")
    check("TC-S02", "Da luong va khoa doc quyen hop thu", [
        ("Client 1 dang nhap duoc", "locked and ready" in a),
        ("Client 2 bi tu choi", "-ERR Mailbox locked by another session" in b),
        ("Active Sessions: 2", "Active Sessions: 2" in s)], a + b + s)

    o1 = c1.cmd("dele 2", "stat")
    disk = emls(box)
    o2 = c1.cmd("rset", "stat")
    check("TC-S03", "Xoa logic va hoan tac (DELE / RSET)", [
        ("sau dele 2 con 1 thu", "S: +OK 1 352" in o1),
        ("tep 2.eml tren dia van con", "2.eml" in disk),
        ("sau rset du 2 thu", "S: +OK 2 601" in o2)], o1 + "o dia: %s\n" % disk + o2)

    o1 = c1.cmd("dele 2")
    c1.kill()
    time.sleep(0.7)
    s = srv.cmd("status")
    o2 = c2.cmd("login nguyenvana", "123456", "stat")
    check("TC-S04", "Rollback khi ngat ket noi dot ngot", [
        ("Active Sessions giam con 1", "Active Sessions: 1" in s),
        ("khoa duoc nha, Client 2 dang nhap duoc", "locked and ready" in o2),
        ("van du 2 thu", "S: +OK 2 601" in o2 and "2.eml" in emls(box))], o1 + "(tat ngang Client 1)\n" + s + o2)

    o = c2.cmd("dele 2", "close")
    time.sleep(0.3)
    check("TC-S05", "Xoa vat ly o pha UPDATE (QUIT)", [
        ("Server bao da xoa 1 thu", "(1 message(s) deleted)" in o),
        ("tep 2.eml da bi xoa, 1.eml con nguyen", emls(box) == ["1.eml"])], o + "o dia: %s" % emls(box))
    c2.close()
    reset()

    ev, ok = [], True
    try:
        p = poplib.POP3("127.0.0.1", pop, timeout=10)
        ev += [p.user("nguyenvana"), p.pass_("123456"), p.stat(), p.list()]
        r = p.retr(1)
        ev += [r, p.quit()]
        dot = b".Day la dong bat dau bang dau cham de kiem thu Byte-Stuffing." in r[1]
    except Exception as e:
        ok, dot = False, False
        ev.append(repr(e))
    check("TC-S06", "Tuong thich Client chuan (Python poplib)", [
        ("khong phat sinh error_proto", ok), ("poplib giai ma dung dong bat dau bang dau cham", dot)],
        "\n".join(map(str, ev)))

    r1 = raw_session(pop, ["USER nguyenvana", "PASS 123456", "UIDL", "QUIT"])
    r2 = raw_session(pop, ["USER nguyenvana", "PASS 123456", "UIDL", "TOP 1 2", "QUIT"])
    uid = lambda r: r[r.index("C: UIDL") + 2:r.index("S: .", r.index("C: UIDL"))]
    top = r2[r2.index("C: TOP 1 2") + 2:]
    top = top[:top.index("S: .")]
    check("TC-S07", "UIDL va TOP", [
        ("UID giong nhau giua 2 phien", uid(r1) == uid(r2) and len(uid(r1)) == 2),
        ("top 1 2 tra header va dung 2 dong dau", len(top) - top.index("S: ") - 1 == 2)], "\n".join(r1 + r2))

    c = App(CLIENT, work)
    c.cmd()
    o = c.cmd("sendfile nguyenvana sample_files/demo_attachment.txt --port %d" % smtp, "", "")
    o += c.cmd("open 127.0.0.1 %d" % pop, "login nguyenvana", "123456", "list", "retr 3")
    lid = o.split("Thu cuc bo #")[1].split()[0] if "Thu cuc bo #" in o else "0"
    o += c.cmd("close", "extract " + lid)
    out = os.path.join(work, "client", "Downloads", "demo_attachment.txt")
    same = os.path.isfile(out) and open(out, "rb").read() == \
        open(os.path.join(work, "sample_files", "demo_attachment.txt"), "rb").read()
    check("TC-S08", "Gui tep qua SMTP va trich xuat", [
        ("gui thanh cong", "[SMTP OK]" in o), ("tep trich xuat giong het tep goc", same)], o)
    c.close()

    abox = os.path.join(boxes, "admin")
    conds = []
    srv.cmd()
    for name, tail in (("giua dong", b"Subject: x\r\n\r\nnua than thu"),
                       ("sau mot dong tron ven", b"Subject: x\r\n\r\nabc\r\n"),
                       ("ngay sau dau cham dau dong", b"Subject: x\r\n\r\nabc\r\n.")):
        smtp_cut(smtp, tail)
        conds.append(("SMTP DATA dut %s: khong luu thu" % name, not emls(abox)))
    s = srv.cmd()
    o, files, got = retr_cut(work)
    conds.append(("RETR dut: chi giu thu 1, khong luu thu 2 bi cut", len(files) == 1))
    conds.append(("khong gui DELE cho thu tai loi", not any(g.startswith("DELE") for g in got)))
    check("TC-S09", "Ngat ket noi giua chung (SMTP DATA, RETR)", conds, s + o)

    code = srv.close()
    check("EXIT", "Lenh exit cua Server", [("Server thoat binh thuong", code == 0)])


def main():
    for exe in (SERVER, CLIENT):
        if not os.path.isfile(exe):
            say("Thieu " + exe + " - hay chay build.bat truoc.")
            return 1
    work = tempfile.mkdtemp(prefix="pop3_kiemthu_")

    def reset():
        dst = os.path.join(work, "server", "data", "mailboxes", "nguyenvana")
        shutil.rmtree(dst, ignore_errors=True)
        shutil.copytree(os.path.join(ROOT, "server", "data", "mailboxes", "nguyenvana"), dst)

    os.makedirs(os.path.join(work, "client", "Inbox"))
    shutil.copytree(os.path.join(ROOT, "server", "data"), os.path.join(work, "server", "data"))
    shutil.copytree(os.path.join(ROOT, "sample_files"), os.path.join(work, "sample_files"))
    say("KET QUA KIEM THU - %s - %s" % (time.strftime("%d/%m/%Y %H:%M:%S"), sys.platform))
    say("")
    try:
        if len(sys.argv) == 6 and sys.argv[1] == "--ngoai":
            client_cases(work, *sys.argv[2:6], external=True)
        else:
            port = free_port()
            srv = App(SERVER, work, [str(port), str(free_port())])
            srv.cmd("start")
            client_cases(work, "127.0.0.1", port, "nguyenvana", "123456", external=False)
            srv.close()
            shutil.rmtree(os.path.join(work, "client", "Inbox"), ignore_errors=True)
            reset()
            server_cases(work, reset)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    bad = [r for r in results if not r[2]]
    say("TONG KET: %d/%d ca dat." % (len(results) - len(bad), len(results)))
    for code, name, _ in bad:
        say("  KHONG DAT: %s - %s" % (code, name))
    say("Chi tiet: ket_qua_kiem_thu.txt")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
