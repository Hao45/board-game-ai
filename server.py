#!/usr/bin/env python3
"""Local HTTP server bridging the web UI to the persistent native C++17 engine."""

import argparse
import json
import os
import shutil
import socket
import subprocess
import sys
import threading
import time
import webbrowser
from http import HTTPStatus
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer

ROOT = os.path.dirname(os.path.abspath(__file__))
WEB_DIR = os.path.join(ROOT, "web")
ENGINE_BIN = os.path.join(ROOT, "board_engine")


class NativeEngine:
    """Thread-safe wrapper around the persistent native C++17 board_engine process."""

    def __init__(self, binary_path: str):
        self.binary_path = binary_path
        self.lock = threading.Lock()
        self.proc = None
        self._start()

    def _start(self):
        if not os.path.isfile(self.binary_path):
            raise FileNotFoundError(
                f"Engine binary not found at {self.binary_path}. Run ./build.sh first."
            )
        self.proc = subprocess.Popen(
            [self.binary_path],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            bufsize=1,
        )

    def command(self, line: str) -> dict:
        if "\n" in line or "\r" in line:
            raise ValueError("Engine command must be a single line")
        with self.lock:
            if self.proc is None or self.proc.poll() is not None:
                self._start()
            try:
                self.proc.stdin.write(line + "\n")
                self.proc.stdin.flush()
                resp = self.proc.stdout.readline()
                if not resp:
                    raise RuntimeError("Empty response from native engine")
                return json.loads(resp)
            except Exception as exc:
                # Auto-restart once on broken pipe/crash
                try:
                    if self.proc is not None:
                        self.proc.kill()
                except Exception:
                    pass
                self._start()
                self.proc.stdin.write(line + "\n")
                self.proc.stdin.flush()
                resp = self.proc.stdout.readline()
                if not resp:
                    raise RuntimeError(f"Engine failed after restart: {exc}") from exc
                return json.loads(resp)

    def close(self):
        with self.lock:
            if self.proc is not None and self.proc.poll() is None:
                try:
                    self.proc.stdin.write("QUIT\n")
                    self.proc.stdin.flush()
                    self.proc.wait(timeout=2)
                except Exception:
                    self.proc.kill()
            self.proc = None


class ExternalUCIEngine:
    """Optional external UCI/UCCI Xiangqi engine bridge (e.g., Pikafish)."""

    def __init__(self, binary_path: str):
        self.binary_path = binary_path
        self.name = os.path.basename(binary_path)
        self.engine_dir = os.path.dirname(os.path.abspath(binary_path))
        self.nnue_path = self._find_nnue()
        self.threads = max(2, min(6, (os.cpu_count() or 4) - 2))
        self.hash_mb = 128
        self.lock = threading.Lock()
        self.proc = None
        self.ready = False
        self._init_engine()

    def _find_nnue(self) -> str:
        for base in (self.engine_dir, ROOT):
            cand = os.path.join(base, "pikafish.nnue")
            if os.path.isfile(cand):
                return cand
        return ""

    def _init_engine(self):
        try:
            self.proc = subprocess.Popen(
                [self.binary_path],
                cwd=self.engine_dir,
                stdin=subprocess.PIPE,
                stdout=subprocess.PIPE,
                stderr=subprocess.DEVNULL,
                text=True,
                bufsize=1,
            )
            self.proc.stdin.write("uci\n")
            self.proc.stdin.flush()
            deadline = time.monotonic() + 8.0
            configured = False
            while time.monotonic() < deadline:
                line = self.proc.stdout.readline()
                if not line:
                    break
                s = line.strip()
                if s.startswith("id name "):
                    self.name = s[8:].strip()
                if s == "uciok" and not configured:
                    configured = True
                    self.proc.stdin.write(f"setoption name Threads value {self.threads}\n")
                    self.proc.stdin.write(f"setoption name Hash value {self.hash_mb}\n")
                    if self.nnue_path:
                        self.proc.stdin.write(f"setoption name EvalFile value {self.nnue_path}\n")
                    self.proc.stdin.write("isready\n")
                    self.proc.stdin.flush()
                if s == "readyok":
                    self.ready = True
                    return
        except Exception:
            self.ready = False
            if self.proc is not None:
                try:
                    self.proc.kill()
                except Exception:
                    pass
                self.proc = None

    def new_game(self):
        with self.lock:
            if not self.ready or self.proc is None or self.proc.poll() is not None:
                return
            try:
                self.proc.stdin.write("ucinewgame\nisready\n")
                self.proc.stdin.flush()
                while True:
                    line = self.proc.stdout.readline()
                    if not line or line.strip() == "readyok":
                        break
            except Exception:
                pass

    def search(self, fen: str, moves: list, time_ms: int) -> dict:
        with self.lock:
            if not self.ready or self.proc is None or self.proc.poll() is not None:
                self._init_engine()
            if not self.ready or self.proc is None:
                raise RuntimeError("External UCI engine unavailable")
            t0 = time.monotonic()
            if moves:
                pos_cmd = "position startpos moves " + " ".join(moves)
            elif fen == "START":
                pos_cmd = "position startpos"
            else:
                pos_cmd = f"position fen {fen}"
            self.proc.stdin.write(pos_cmd + "\n")
            self.proc.stdin.write(f"go movetime {int(time_ms)}\n")
            self.proc.stdin.flush()

            best_uci = "0000"
            depth = 0
            seldepth = 0
            nodes = 0
            score = 0
            pv = []
            tag = "external"

            while True:
                line = self.proc.stdout.readline()
                if not line:
                    raise RuntimeError("External UCI engine terminated")
                s = line.strip()
                if s.startswith("info ") and not s.startswith("info string "):
                    toks = s.split()
                    is_bound = ("lowerbound" in toks) or ("upperbound" in toks)
                    line_pv = []
                    i = 1
                    while i < len(toks):
                        tk = toks[i]
                        if tk == "depth" and i + 1 < len(toks):
                            depth = int(toks[i + 1])
                            i += 2
                        elif tk == "seldepth" and i + 1 < len(toks):
                            seldepth = int(toks[i + 1])
                            i += 2
                        elif tk == "nodes" and i + 1 < len(toks):
                            nodes = int(toks[i + 1])
                            i += 2
                        elif tk == "score" and i + 2 < len(toks):
                            kind, val = toks[i + 1], int(toks[i + 2])
                            if kind == "cp":
                                score = val
                                tag = "external"
                            elif kind == "mate":
                                score = (30000 - abs(val)) if val > 0 else (-30000 + abs(val))
                                tag = "mate" if val > 0 else "mated"
                            i += 3
                        elif tk == "pv":
                            line_pv = toks[i + 1 : i + 9]
                            break
                        else:
                            i += 1
                    if line_pv:
                        if not is_bound or not pv or line_pv[0] != pv[0] or len(line_pv) > len(pv):
                            pv = line_pv
                elif s.startswith("bestmove "):
                    parts = s.split()
                    if len(parts) >= 2:
                        best_uci = parts[1]
                    break
            if best_uci != "0000" and (not pv or pv[0] != best_uci):
                pv = [best_uci]

            elapsed_ms = int((time.monotonic() - t0) * 1000)
            return {
                "uci": best_uci,
                "score": score,
                "depth": depth,
                "seldepth": seldepth,
                "nodes": nodes,
                "elapsed_ms": elapsed_ms,
                "pv": pv,
                "tag": tag,
                "engine": f"{self.name} ({self.threads}线程 NNUE)" if self.nnue_path else self.name,
            }

    def close(self):
        with self.lock:
            if self.proc is not None and self.proc.poll() is None:
                try:
                    self.proc.stdin.write("quit\n")
                    self.proc.stdin.flush()
                    self.proc.wait(timeout=2)
                except Exception:
                    self.proc.kill()
            self.proc = None


def detect_external_xiangqi(explicit_path: str = ""):
    candidates = []
    if explicit_path:
        candidates.append(explicit_path)
    env_p = os.environ.get("PIKAFISH_PATH", "").strip()
    if env_p:
        candidates.append(env_p)
    local_p = os.path.join(ROOT, "pikafish")
    if os.path.isfile(local_p):
        candidates.append(local_p)
    which_p = shutil.which("pikafish")
    if which_p:
        candidates.append(which_p)

    for p in candidates:
        if p and os.path.isfile(p) and os.access(p, os.X_OK):
            ext = ExternalUCIEngine(p)
            if ext.ready:
                return ext
    return None


def uci_to_rc(uci: str):
    if not uci or len(uci) < 4 or uci == "0000":
        return None, None
    fc = ord(uci[0]) - ord("a")
    fr = 9 - (ord(uci[1]) - ord("0"))
    tc = ord(uci[2]) - ord("a")
    tr = 9 - (ord(uci[3]) - ord("0"))
    return [fr, fc], [tr, tc]


def make_handler(native: NativeEngine, ext_xq, ck_meta: dict):
    class BoardHandler(SimpleHTTPRequestHandler):
        def __init__(self, *args, **kwargs):
            super().__init__(*args, directory=WEB_DIR, **kwargs)

        def log_message(self, fmt, *args):
            # Quiet static asset logs; keep errors visible
            if args and str(args[1]).startswith(("4", "5")):
                sys.stderr.write(f"[HTTP] {fmt % args}\n")

        def _send_json(self, obj: dict, status: int = HTTPStatus.OK):
            raw = json.dumps(obj, ensure_ascii=False).encode("utf-8")
            self.send_response(status)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Content-Length", str(len(raw)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(raw)

        def _read_json(self) -> dict:
            length = int(self.headers.get("Content-Length", "0"))
            if length <= 0 or length > 2 * 1024 * 1024:
                return {}
            body = self.rfile.read(length)
            return json.loads(body.decode("utf-8"))

        def do_GET(self):
            if self.path == "/api/status":
                self._send_json(
                    {
                        "ok": True,
                        "native_engine": "C++17 Native (-O3)",
                        "external_xiangqi": ext_xq.name if ext_xq else None,
                        "checkers_holes": ck_meta["holes"],
                    }
                )
                return
            if self.path == "/":
                self.path = "/index.html"
            return super().do_GET()

        def do_POST(self):
            try:
                data = self._read_json()
                path = self.path

                if path == "/api/clear_tt":
                    game = str(data.get("game", "all")).strip()
                    if game not in ("all", "xiangqi", "gomoku", "checkers"):
                        game = "all"
                    res = native.command(f"CLEAR_TT {game}")
                    if ext_xq is not None and game in ("all", "xiangqi"):
                        ext_xq.new_game()
                    self._send_json(res)
                    return

                if path == "/api/xiangqi/legal":
                    fen = str(data.get("fen", "START")).strip() or "START"
                    res = native.command(f"XQ_LEGAL {fen}")
                    self._send_json(res)
                    return

                if path == "/api/xiangqi/search":
                    fen = str(data.get("fen", "START")).strip() or "START"
                    moves = data.get("moves") or []
                    clean_moves = [
                        str(m).strip().lower()
                        for m in moves
                        if isinstance(m, str) and len(m.strip()) == 4 and m.strip().isalnum()
                    ]
                    time_ms = max(100, min(30000, int(data.get("time_ms", 2500))))
                    use_ext = bool(data.get("use_external", True)) and ext_xq is not None

                    if use_ext:
                        try:
                            leg = native.command(f"XQ_LEGAL {fen}")
                            if leg.get("status", 0) != 0 or not leg.get("moves"):
                                self._send_json({
                                    "ok": True, "uci": "0000", "from": None, "to": None,
                                    "cn": "", "score": 0, "depth": 0, "nodes": 0,
                                    "elapsed_ms": 0, "tag": "gameover",
                                    "pv": [], "pv_cn": [], "status": leg.get("status", 0),
                                })
                                return
                            er = ext_xq.search(fen, clean_moves, time_ms)
                            frm, to = uci_to_rc(er["uci"])
                            cn_resp = native.command(f"XQ_CN {er['uci']} {fen}")
                            pv_list = er.get("pv") or ([er["uci"]] if er["uci"] != "0000" else [])
                            pv_cn = []
                            if pv_list:
                                pv_resp = native.command(f"XQ_PV_CN {','.join(pv_list[:8])} {fen}")
                                pv_cn = pv_resp.get("pv_cn") or pv_list
                            er["ok"] = True
                            er["from"] = frm
                            er["to"] = to
                            er["cn"] = cn_resp.get("cn", er["uci"])
                            er["pv_cn"] = pv_cn
                            er["status"] = 0
                            self._send_json(er)
                            return
                        except Exception:
                            pass  # fallback silently to built-in C++ engine

                    mcsv = ",".join(clean_moves) if clean_moves else "NONE"
                    base_fen = "START" if clean_moves else fen
                    res = native.command(f"XQ_SEARCH {time_ms} {mcsv} {base_fen}")
                    res["engine"] = "内置 C++17 引擎"
                    self._send_json(res)
                    return

                if path == "/api/gomoku/info":
                    board = str(data.get("board", ""))
                    renju = 1 if data.get("renju") else 0
                    if len(board) != 225 or any(ch not in "012" for ch in board):
                        self._send_json({"ok": False, "error": "invalid board"}, 400)
                        return
                    res = native.command(f"GM_INFO {renju} {board}")
                    self._send_json(res)
                    return

                if path == "/api/gomoku/search":
                    board = str(data.get("board", ""))
                    side = int(data.get("side", 1))
                    renju = 1 if data.get("renju") else 0
                    time_ms = max(100, min(30000, int(data.get("time_ms", 2500))))
                    if len(board) != 225 or any(ch not in "012" for ch in board) or side not in (1, 2):
                        self._send_json({"ok": False, "error": "invalid params"}, 400)
                        return
                    res = native.command(f"GM_SEARCH {side} {renju} {time_ms} {board}")
                    self._send_json(res)
                    return

                if path == "/api/checkers/legal":
                    board = str(data.get("board", ""))
                    frm = int(data.get("from", -1))
                    lj = 1 if data.get("long_jump") else 0
                    if len(board) != 121 or any(ch not in "012" for ch in board):
                        self._send_json({"ok": False, "error": "invalid board"}, 400)
                        return
                    res = native.command(f"CK_LEGAL {frm} {lj} {board}")
                    self._send_json(res)
                    return

                if path == "/api/checkers/search":
                    board = str(data.get("board", ""))
                    side = int(data.get("side", 1))
                    lj = 1 if data.get("long_jump") else 0
                    time_ms = max(100, min(30000, int(data.get("time_ms", 2000))))
                    pfrom = int(data.get("prev_from", -1))
                    pto = int(data.get("prev_to", -1))
                    if len(board) != 121 or any(ch not in "012" for ch in board) or side not in (1, 2):
                        self._send_json({"ok": False, "error": "invalid params"}, 400)
                        return
                    res = native.command(f"CK_SEARCH {side} {lj} {time_ms} {pfrom} {pto} {board}")
                    self._send_json(res)
                    return

                self._send_json({"ok": False, "error": "not found"}, 404)
            except Exception as exc:
                self._send_json({"ok": False, "error": str(exc)}, 500)

    return BoardHandler


def find_port(preferred: int) -> int:
    for port in range(preferred, preferred + 20):
        with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
            try:
                s.bind(("127.0.0.1", port))
                return port
            except OSError:
                continue
    return 0


def main():
    parser = argparse.ArgumentParser(description="三合一棋类 AI 对弈与复盘服务")
    parser.add_argument("--port", type=int, default=8765, help="监听端口 (默认 8765，传 0 自动分配)")
    parser.add_argument("--no-browser", action="store_true", help="不自动打开浏览器")
    parser.add_argument("--ready-line", action="store_true", help="启动后输出 READY <url> 供桌面外壳读取")
    parser.add_argument("--parent-pid", type=int, default=0, help="父进程退出时自动关闭服务")
    parser.add_argument("--pikafish", type=str, default="", help="可选外部 Pikafish/UCI 象棋引擎路径")
    args = parser.parse_args()

    native = NativeEngine(ENGINE_BIN)
    ck_meta = native.command("CK_META")
    ext_xq = detect_external_xiangqi(args.pikafish)

    port = 0 if args.port == 0 else find_port(args.port)
    handler = make_handler(native, ext_xq, ck_meta)
    server = ThreadingHTTPServer(("127.0.0.1", port), handler)
    actual_port = server.server_address[1]
    url = f"http://127.0.0.1:{actual_port}"

    if args.ready_line:
        print(f"READY {url}", flush=True)

    print("==========================================")
    print(f"  三合一棋类 AI 对弈与复盘工具已启动")
    print(f"  访问地址: {url}")
    print(f"  内置引擎: C++17 Native (-O3) [就绪]")
    if ext_xq:
        print(f"  象棋增强: {ext_xq.name} [已接入]")
    else:
        print("  象棋增强: 未检测到 Pikafish（使用内置高速引擎）")
    print("  按 Ctrl+C 停止服务")
    print("==========================================", flush=True)

    if args.parent_pid > 0:
        def watch_parent():
            while True:
                time.sleep(1.2)
                try:
                    os.kill(args.parent_pid, 0)
                except OSError:
                    server.shutdown()
                    return
                if os.getppid() == 1:
                    server.shutdown()
                    return
        threading.Thread(target=watch_parent, daemon=True).start()

    if not args.no_browser:
        threading.Timer(0.4, lambda: webbrowser.open(url)).start()

    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\n正在关闭服务...")
    finally:
        server.server_close()
        native.close()
        if ext_xq:
            ext_xq.close()


if __name__ == "__main__":
    main()
