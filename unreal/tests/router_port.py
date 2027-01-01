"""Hosting an online game when the router already has something on the port. A pretend router on this PC stands in
for the real one (nothing is asked of that). Needs the editor build.

    python unreal/tests/router_port.py --course Majestic_Springs_Golf_Club [--shots]
"""
import argparse, re, shutil, sys, tempfile, threading, time
from concurrent.futures import ThreadPoolExecutor
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import online_mods as om

SERVICE = "urn:schemas-upnp-org:service:WANIPConnection:1"


class Router(ThreadingHTTPServer):
    """rules: port -> (computer, its port). told: whether it tells of rules made by hand."""

    def __init__(self, rules, told=True, full=False):
        self.rules, self.told, self.full, self.asked = dict(rules), told, full, []
        super().__init__(("127.0.0.1", 0), Answer)
        threading.Thread(target=self.serve_forever, daemon=True).start()


class Answer(BaseHTTPRequestHandler):
    def log_message(self, *a): pass

    def say(self, code, body):
        b = body.encode()
        self.send_response(code)
        self.send_header("Content-Length", str(len(b)))
        self.end_headers()
        self.wfile.write(b)

    def do_GET(self):
        self.say(200, f"<root><service><serviceType>{SERVICE}</serviceType><controlURL>/ctl</controlURL></service></root>")

    def do_POST(self):
        r = self.server
        body = self.rfile.read(int(self.headers["Content-Length"])).decode()
        act = self.headers["SOAPAction"].strip('"').split("#")[1]
        tag = lambda n: (re.search(f"<{n}>(.*?)</{n}>", body) or [0, ""])[1]
        port = int(tag("NewExternalPort") or 0)
        r.asked.append((act, port))
        bad = lambda n: self.say(500, f"<errorCode>{n}</errorCode>")
        if act == "GetExternalIPAddress":
            return self.say(200, "<NewExternalIPAddress>203.0.113.9</NewExternalIPAddress>")
        if act == "AddPortMapping":
            if r.full or port in r.rules: return bad(718)
            r.rules[port] = (tag("NewInternalClient"), int(tag("NewInternalPort")))
            return self.say(200, "<ok/>")
        if act == "GetSpecificPortMappingEntry":
            if not r.told or port not in r.rules: return bad(714)
            who, to = r.rules[port]
            return self.say(200, f"<NewInternalPort>{to}</NewInternalPort><NewInternalClient>{who}</NewInternalClient><NewEnabled>1</NewEnabled>")
        bad(401)


def run(case, a):
    name, port, rules, opts, want, hand = case
    r = Router(rules, **opts)
    for d in ("Courses", "Sources", "Mods"):
        (om.WORK / name / d).mkdir(parents=True)
    shutil.copytree(om.MINE / "Courses" / a.course, om.WORK / name / "Courses" / a.course)
    # (-router wins over the -norouter that every test game gets)
    g = om.Game(name, "router", ["-nethost", f"-netport={port}", f"-netcourse={a.course}", f"-router=http://127.0.0.1:{r.server_address[1]}/desc.xml",
                                 "-publicip=203.0.113.9", "-netshotplayers=1", *([f"-netshot=router_{name}"] if a.shots else [])], see=a.shots)
    try:
        m = g.wait(rf"The router sends port (\d+) to 127\.0\.0\.1:{port}(, by a rule it already had)?" if want else rf"AddPortMapping {port} to 127\.0\.0\.1 failed: 718", 120)
        if a.shots: time.sleep(8)
    finally:
        g.close()
        r.shutdown()
        if not a.shots: shutil.rmtree(om.PROJECT / f"Saved_NetMods{name}", ignore_errors=True)
    ok = bool(m) and (want is None or (int(m[1]) == want and bool(m[2]) == hand))
    # (the rules that were there are left alone, and only the one port is added)
    ok = ok and r.rules == {**rules, **({want: ("127.0.0.1", port)} if want and not hand else {})}
    om.check(name, ok, f"{m and m[0]}; {r.asked}; {g.log}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--course", required=True)
    ap.add_argument("--shots", action="store_true")
    a = ap.parse_args()
    om.WORK = Path(tempfile.gettempdir()) / "bigsplash-routerport"
    shutil.rmtree(om.WORK, ignore_errors=True)
    me, other = "127.0.0.1", "192.168.1.77"
    # name, port, the router's rules, how it behaves, the port it should end on (None: none), by the rule it had
    cases = [
        ("free", 7867, {}, {}, 7867, False),
        ("byhand", 7787, {7787: (me, 7787)}, {}, 7787, True),
        ("untold", 7807, {7807: (me, 7807)}, {"told": False}, 7808, False),
        ("another", 7827, {7827: (other, 7827), 7828: (other, 7828)}, {}, 7829, False),
        ("full", 7847, {}, {"full": True}, None, False),
    ]
    # (two at once: more games can run out of video memory)
    with ThreadPoolExecutor(2) as pool:
        list(pool.map(lambda c: run(c, a), cases))
    return 1 if om.bad else 0


if __name__ == "__main__":
    sys.exit(main())
