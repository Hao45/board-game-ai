#!/usr/bin/env python3
"""End-to-end self-play sanity tests and live HTTP server integration tests."""

import json
import os
import random
import subprocess
import sys
import time
import urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tests"))
from test_engines import EngineClient


def test_self_play_and_strength():
    eng = EngineClient()
    try:
        # 1. Xiangqi 12-ply continuous game legality & consistency
        print("=== Self-play: Xiangqi (12 plies) ===")
        moves = []
        fen = "rnbakabnr/9/1c5c1/p1p1p1p1p/9/9/P1P1P1P1P/1C5C1/9/RNBAKABNR w - - 0 1"
        cns = []
        for ply in range(12):
            mcsv = ",".join(moves) if moves else "NONE"
            r = eng.cmd(f"XQ_SEARCH 300 {mcsv} START")
            assert r["ok"] and r["uci"] != "0000", f"Bad xq move at ply {ply}: {r}"
            leg = eng.cmd(f"XQ_LEGAL {fen}")
            legal_ucis = {m["uci"] for m in leg["moves"]}
            assert r["uci"] in legal_ucis, f"Illegal move returned: {r['uci']} not in {legal_ucis}"
            moves.append(r["uci"])
            cns.append(r["cn"])
            # Advance fen manually
            rows = fen.split()[0].split("/")
            board = []
            for row in rows:
                arr = []
                for ch in row:
                    if ch.isdigit():
                        arr.extend([""] * int(ch))
                    else:
                        arr.append(ch)
                board.append(arr)
            fr, fc = r["from"]
            tr, tc = r["to"]
            board[tr][tc] = board[fr][fc]
            board[fr][fc] = ""
            out_rows = []
            for arr in board:
                s = ""
                e = 0
                for ch in arr:
                    if not ch:
                        e += 1
                    else:
                        if e:
                            s += str(e)
                            e = 0
                        s += ch
                if e:
                    s += str(e)
                out_rows.append(s)
            turn = "b" if (ply % 2 == 0) else "w"
            fen = "/".join(out_rows) + f" {turn} - - 0 1"
        print(f"  [PASS] 12 legal Xiangqi plies: {' '.join(cns)}")

        # 2. Gomoku AI (both first & second) vs local random-adjacent opponent (must win fast!)
        print("=== Strength check: Gomoku AI vs nearby-random (Black & White) ===")
        rng = random.Random(42)
        for ai_side in (1, 2):
            board = [0] * 225
            side = 1
            winner = 0
            eng.cmd("CLEAR_TT gomoku")
            for step in range(40):
                bstr = "".join(str(x) for x in board)
                if side == ai_side:
                    r = eng.cmd(f"GM_SEARCH {ai_side} 0 250 {bstr}")
                    assert r["ok"] and r["r"] >= 0 and board[r["r"] * 15 + r["c"]] == 0, r
                    board[r["r"] * 15 + r["c"]] = ai_side
                else:
                    # Pick random empty cell near existing stones
                    cands = []
                    for i in range(225):
                        if board[i] != 0:
                            continue
                        rr, cc = divmod(i, 15)
                        if step == 0 and (rr, cc) == (7, 7):
                            cands = [i]
                            break
                        if any(
                            0 <= rr + dr < 15 and 0 <= cc + dc < 15 and board[(rr + dr) * 15 + (cc + dc)] != 0
                            for dr in (-1, 0, 1) for dc in (-1, 0, 1)
                        ):
                            cands.append(i)
                    pick = rng.choice(cands)
                    board[pick] = side
                info = eng.cmd(f"GM_INFO 0 {''.join(str(x) for x in board)}")
                if info["winner"] != 0:
                    winner = info["winner"]
                    break
                side = 3 - side
            assert winner == ai_side, f"Gomoku AI (side={ai_side}) did not win! winner={winner}"
            print(f"  [PASS] Gomoku AI as {'Black' if ai_side == 1 else 'White'} won in {step + 1} plies")

        # 3. Checkers endgame packing (7 of 10 pieces in goal, finishes cleanly without looping!)
        print("=== Endgame packing: Chinese Checkers (std & long-jump) ===")
        meta = eng.cmd("CK_META")["holes"]
        blue_home = [h["id"] for h in meta if h["zone"] == "blue"]
        red_home = [h["id"] for h in meta if h["zone"] == "red"]
        by_qr = {(h["q"], h["r"]): h["id"] for h in meta}
        for lj in (0, 1):
            b = [0] * 121
            for h in blue_home[:7]:
                b[h] = 1
            # 3 stragglers right outside blue goal
            for qr in [(0, -3), (1, -3), (2, -3)]:
                b[by_qr[qr]] = 1
            for h in red_home[:7]:
                b[h] = 2
            for qr in [(0, 4), (-1, 4), (-2, 4)]:
                b[by_qr[qr]] = 2
            eng.cmd("CLEAR_TT checkers")
            prev_f, prev_t = -1, -1
            won = False
            for turn in range(20):
                r = eng.cmd(f"CK_SEARCH 1 {lj} 200 {prev_f} {prev_t} {''.join(str(x) for x in b)}")
                assert r["ok"] and r["from"] >= 0 and b[r["from"]] == 1 and b[r["to"]] == 0, r
                b[r["to"]] = 1
                b[r["from"]] = 0
                prev_f, prev_t = r["from"], r["to"]
                if all(b[h] == 1 for h in blue_home):
                    won = True
                    print(f"  [PASS] Checkers ({'long-jump' if lj else 'std'}) packed last 3 pieces in {turn + 1} moves")
                    break
            assert won, f"Checkers (lj={lj}) failed to finish packing within 20 moves!"
    finally:
        eng.close()


def http_get(url):
    with urllib.request.urlopen(url, timeout=5) as r:
        return r.status, r.read()


def http_post(url, data):
    req = urllib.request.Request(
        url,
        data=json.dumps(data).encode("utf-8"),
        headers={"Content-Type": "application/json"},
        method="POST",
    )
    with urllib.request.urlopen(req, timeout=10) as r:
        return r.status, json.loads(r.read().decode("utf-8"))


def test_http_server():
    print("\n=== Testing HTTP Server API ===")
    port = 18765
    proc = subprocess.Popen(
        [sys.executable, os.path.join(ROOT, "server.py"), "--port", str(port), "--no-browser"],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    try:
        base = f"http://127.0.0.1:{port}"
        ready = False
        for _ in range(30):
            try:
                st, body = http_get(base + "/api/status")
                if st == 200:
                    ready = True
                    info = json.loads(body.decode("utf-8"))
                    assert info["ok"] and len(info["checkers_holes"]) == 121
                    break
            except Exception:
                if proc.poll() is not None:
                    raise RuntimeError(f"Server exited early: {proc.stderr.read()}")
                time.sleep(0.1)
        assert ready, "Server failed to become ready"
        print(f"  [PASS] GET /api/status (121 checkers holes loaded)")

        for asset in ("/", "/style.css", "/app.js"):
            st, body = http_get(base + asset)
            assert st == 200 and len(body) > 500, f"Asset {asset} failed"
        print("  [PASS] Static assets /, /style.css, /app.js served cleanly")

        st, res = http_post(base + "/api/xiangqi/legal", {"fen": "START"})
        assert st == 200 and len(res["moves"]) == 44
        st, res = http_post(base + "/api/xiangqi/search", {"fen": "START", "moves": ["h2e2"], "time_ms": 400})
        assert st == 200 and res["ok"] and res["cn"]
        print(f"  [PASS] Xiangqi API search after 炮二平五 -> {res['cn']} ({res['tag']})")

        b_gm = ["0"] * 225
        b_gm[7 * 15 + 7] = "1"
        st, res = http_post(base + "/api/gomoku/search", {"board": "".join(b_gm), "side": 2, "renju": False, "time_ms": 400})
        assert st == 200 and res["ok"] and res["r"] >= 0
        print(f"  [PASS] Gomoku API search after H8 -> {res['coord']} ({res['tag']})")

        st, info = http_post(base + "/api/gomoku/info", {"board": "".join(b_gm), "renju": True})
        assert st == 200 and info["winner"] == 0

        status_data = json.loads(http_get(base + "/api/status")[1].decode("utf-8"))
        b_ck = ["0"] * 121
        first_red = None
        for h in status_data["checkers_holes"]:
            if h["zone"] == "red":
                b_ck[h["id"]] = "1"
                if first_red is None:
                    first_red = h["id"]
            elif h["zone"] == "blue":
                b_ck[h["id"]] = "2"
        st, leg = http_post(base + "/api/checkers/legal", {"board": "".join(b_ck), "from": first_red, "long_jump": False})
        assert st == 200 and leg["ok"] and len(leg["targets"]) >= 2
        st, res = http_post(base + "/api/checkers/search", {"board": "".join(b_ck), "side": 1, "long_jump": True, "time_ms": 400})
        assert st == 200 and res["ok"] and len(res["path"]) >= 2
        print(f"  [PASS] Checkers API search (long-jump) -> {res['from_label']}->{res['to_label']} depth={res['depth']}")

        st, res = http_post(base + "/api/clear_tt", {"game": "all"})
        assert st == 200 and res["ok"]
        print("  [PASS] POST /api/clear_tt")
    finally:
        proc.terminate()
        try:
            proc.wait(timeout=3)
        except Exception:
            proc.kill()


if __name__ == "__main__":
    test_self_play_and_strength()
    test_http_server()
    print("\nALL END-TO-END TESTS PASSED!")
