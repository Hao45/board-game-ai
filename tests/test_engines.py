#!/usr/bin/env python3
import json
import os
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN = os.path.join(ROOT, "board_engine")


class EngineClient:
    def __init__(self):
        self.proc = subprocess.Popen(
            [BIN],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            bufsize=1,
        )

    def cmd(self, line: str) -> dict:
        self.proc.stdin.write(line + "\n")
        self.proc.stdin.flush()
        resp = self.proc.stdout.readline()
        if not resp:
            err = self.proc.stderr.read()
            raise RuntimeError(f"Engine exited unexpectedly. stderr={err}")
        return json.loads(resp)

    def close(self):
        try:
            self.proc.stdin.write("QUIT\n")
            self.proc.stdin.flush()
        except Exception:
            pass
        self.proc.wait(timeout=5)


def make_gm_board(stones):
    b = ["0"] * 225
    for r, c, col in stones:
        b[r * 15 + c] = str(col)
    return "".join(b)


def test_xiangqi(eng: EngineClient):
    print("\n=== Testing Xiangqi ===")
    # 1. Standard start position must have EXACTLY 44 legal moves (perft(1) = 44)
    r = eng.cmd("XQ_LEGAL START")
    assert r["ok"], r
    assert len(r["moves"]) == 44, f"Expected 44 legal moves, got {len(r['moves'])}"
    assert not r["in_check"]
    assert r["status"] == 0
    print(f"  [PASS] Starting legal moves = {len(r['moves'])} (exact perft(1)=44)")

    # 2. Check Chinese notation for h2e2 -> 炮二平五
    r_cn = eng.cmd(
        "XQ_CN h2e2 rnbakabnr/9/1c5c1/p1p1p1p1p/9/9/P1P1P1P1P/1C5C1/9/RNBAKABNR w - - 0 1"
    )
    assert r_cn["cn"] == "炮二平五", f"Expected 炮二平五, got {r_cn['cn']}"
    print(f"  [PASS] Chinese notation h2e2 = {r_cn['cn']}")

    # 3. Flying general (将帅照面) must prevent moving the only blocker off the center file
    fen_fg = "4k4/9/9/9/4R4/9/9/9/9/4K4 w - - 0 1"
    r = eng.cmd(f"XQ_LEGAL {fen_fg}")
    ucis = {m["uci"] for m in r["moves"]}
    assert "e5d5" not in ucis and "e5f5" not in ucis, "Rook should be pinned by flying general!"
    assert "e5e6" in ucis and "e5e9" in ucis
    print("  [PASS] Flying general pin enforced")

    # 4. Horse leg blocking (蹩马腿)
    fen_h = "4k4/9/9/9/4P4/4N4/9/9/9/3K5 w - - 0 1"
    r = eng.cmd(f"XQ_LEGAL {fen_h}")
    ucis = {m["uci"] for m in r["moves"]}
    assert "e4d6" not in ucis and "e4f6" not in ucis, "Horse upward leg blocked!"
    assert "e4c5" in ucis and "e4g5" in ucis and "e4d2" in ucis
    print("  [PASS] Horse leg blocking enforced")

    # 5. Elephant eye blocking & river restriction
    fen_e = "4k4/9/9/9/9/4B4/3P5/9/9/3K5 w - - 0 1"
    r = eng.cmd(f"XQ_LEGAL {fen_e}")
    ucis = {m["uci"] for m in r["moves"]}
    # Elephant at e4 (r=5, c=4) cannot cross river (to c6/g6), blocked down-left by P at d3 (r=6,c=3), can go g2!
    assert "e4c6" not in ucis and "e4g6" not in ucis, "Elephant crossed river!"
    assert "e4c2" not in ucis, "Elephant jumped over blocked eye!"
    assert "e4g2" in ucis, f"Elephant should move e4g2, got {ucis}"
    print("  [PASS] Elephant eye & river restriction enforced")

    # 6. Cannon double-screen non-capture & zero-screen non-capture
    fen_c = "3k5/9/9/4r4/4p4/4p4/9/4C4/9/4K4 w - - 0 1"
    r = eng.cmd(f"XQ_LEGAL {fen_c}")
    ucis = {m["uci"] for m in r["moves"]}
    assert "e2e4" not in ucis, "Cannon cannot capture adjacent with 0 screens!"
    assert "e2e5" in ucis, "Cannon should capture over 1 screen!"
    assert "e2e6" not in ucis, "Cannon cannot capture over 2 screens!"
    print("  [PASS] Cannon screen capture rule exact")

    # 7. Stalemate (困毙) = loss for side to move!
    # Black king at d9 (0,3), blocked by Red King on d0 (cannot stay on d... wait put Red King on e0 so e-file blocked, Red Rook on c1->c8? Let's pin Black king in corner with no check!)
    fen_stale = "3k5/9/3P5/9/9/9/9/9/9/4K4 b - - 0 1"
    # Black king at (0,3): can go (0,4)? No, Red king on e0! Can go (1,3)? Yes. Put Red Rook on row 1 (a8) so row 1 is attacked!
    fen_stale = "3k5/R8/9/9/9/9/9/9/9/4K4 b - - 0 1"
    r = eng.cmd(f"XQ_LEGAL {fen_stale}")
    assert not r["in_check"], "Should not be in check"
    assert len(r["moves"]) == 0 and r["status"] == 1, f"Stalemate should be Red win (1): {r}"
    print("  [PASS] Stalemate (困毙) correctly scored as loss")

    # 8. Opening book check
    r = eng.cmd("XQ_SEARCH 1000 NONE START")
    assert r["tag"] == "book" and r["cn"] in ("炮二平五", "炮八平五"), r
    print(f"  [PASS] Opening book start: {r['cn']} ({r['uci']})")

    # 9. Tactical puzzle: Mate in 1 (对面笑 / 白脸将)
    fen_m1 = "3k5/9/9/9/9/9/9/9/4R4/3K5 w - - 0 1"
    # Move Red Rook e1->e9 (checkmate with King opposition on d-file? wait k at d9 can't go d8 if... wait Rook e1->e9 covers row 0, k can go d8! Let's make double rook mate: add Rook on row 1 a8!)
    fen_m1 = "3k5/R8/9/9/9/9/9/9/8R/4K4 w - - 0 1"
    r = eng.cmd(f"XQ_SEARCH 1000 NONE {fen_m1}")
    assert r["uci"] == "i1i9" and r["score"] > 29000, f"Missed mate in 1: {r}"
    print(f"  [PASS] Mate-in-1 found: {r['cn']} ({r['uci']}) score={r['score']}")

    # 10. Tactical puzzle: True Mate in 2 (双车错: King at e9 with escape to d9)
    fen_m2 = "4k4/9/8R/9/9/9/9/9/7R1/3K5 w - - 0 1"
    # Note Red Rooks at i7 and h1, Red King d0 blocking d-file! Wait: i7->i9 check, k goes f9, h1->h9? k goes f8 -> mate in 3!
    r = eng.cmd(f"XQ_SEARCH 1500 NONE {fen_m2}")
    assert r["score"] > 29000, f"Missed forced mate: {r}"
    print(f"  [PASS] Forced mate found: {r['cn']} ({r['uci']}) score={r['score']} depth={r['depth']} pv={r['pv_cn']}")

    # 11. Free Rook capture (remove Red e3 pawn so e2 rook attacks hanging e5 black rook)
    fen_cap = "2bakab1r/9/1cn4c1/p1p1p1p1p/4r4/9/P1P3P1P/1C2R2C1/9/1NBAKABNR w - - 0 1"
    r = eng.cmd(f"XQ_SEARCH 1000 NONE {fen_cap}")
    assert r["uci"] == "e2e5", f"Should capture hanging rook e2e5, got {r}"
    print(f"  [PASS] Captures hanging rook: {r['cn']} score={r['score']} depth={r['depth']}")

    # 12. Real middlegame benchmark (2000ms)
    fen_mid = "r1ba1ab1r/4k4/1cn3nc1/p1p1p1p1p/9/2P3P2/P3P3P/1CN1C1N2/9/R1BAKAB1R w - - 0 1"
    eng.cmd("CLEAR_TT xiangqi")
    r = eng.cmd(f"XQ_SEARCH 2000 NONE {fen_mid}")
    nps = int(r["nodes"] * 1000 / max(1, r["elapsed_ms"]))
    print(
        f"  [BENCH] Xiangqi midgame 2s: move={r['cn']} ({r['uci']}) depth={r['depth']} "
        f"nodes={r['nodes']:,} nps={nps:,} time={r['elapsed_ms']}ms score={r['score']} pv={' '.join(r['pv_cn'][:6])}"
    )


def test_gomoku(eng: EngineClient):
    print("\n=== Testing Gomoku ===")
    # 1. Empty board -> H8 (7,7)
    r = eng.cmd(f"GM_SEARCH 1 0 1000 {make_gm_board([])}")
    assert (r["r"], r["c"]) == (7, 7) and r["coord"] == "H8", r
    print(f"  [PASS] Empty board opening = {r['coord']}")

    # 2. Win in 1 (split four XX.XX)
    b = make_gm_board([(7, 5, 1), (7, 6, 1), (7, 8, 1), (7, 9, 1), (6, 5, 2), (6, 6, 2), (6, 7, 2), (6, 8, 2)])
    r = eng.cmd(f"GM_SEARCH 1 0 1000 {b}")
    assert (r["r"], r["c"]) == (7, 7) and r["tag"] == "win-1", r
    print(f"  [PASS] Split-four win-in-1 = {r['coord']} ({r['tag']})")

    # 3. Must block opponent immediate four
    b = make_gm_board([(7, 5, 2), (7, 6, 2), (7, 7, 2), (7, 8, 2), (7, 4, 1), (5, 5, 1), (5, 6, 1), (5, 7, 1)])
    r = eng.cmd(f"GM_SEARCH 1 0 1000 {b}")
    assert (r["r"], r["c"]) == (7, 9), f"Failed to block opp four: {r}"
    print(f"  [PASS] Blocks opponent rush-four = {r['coord']}")

    # 4. Airtight 5-ply forced VCF puzzle (no shortcut win-3!)
    # Step 1: B(7,8) makes rush4 on row 7 -> W forced (7,9)
    # Step 2: B(8,8) makes rush4 on col 8 -> W forced (9,8)
    # Step 3: B(8,5) makes DOUBLE-FOUR (row 8 win at (8,9) AND col 5 win at (6,5))!
    vcf_stones = [
        (7, 4, 2), (7, 5, 1), (7, 6, 1), (7, 7, 1),   # row 7: W B B B _ _
        (4, 8, 2), (5, 8, 1), (6, 8, 1),               # col 8: W B B _ _ _
        (8, 4, 2), (8, 6, 1), (8, 7, 1),               # row 8: W _ B B _ _ (needs B(8,8) before B(8,5) is a 4!)
        (9, 5, 1), (10, 5, 1), (11, 5, 2),             # col 5: _ B(7,5) _ B(9,5) B(10,5) W(11,5) -> B(8,5) is rush4 (not open4!)
        (5, 9, 2), (10, 4, 2),                         # block accidental anti-diagonal (9,5)-(6,8)
        # Give White threatening open-3s far away so Black MUST execute VCF
        (13, 2, 2), (13, 3, 2), (13, 4, 2),
        (14, 2, 2), (14, 3, 2), (14, 4, 2),
    ]
    # Also block accidental (8,5)-(7,6)-(6,7)-(5,8) open-four at (4,9)
    vcf_stones.append((4, 9, 2))
    r = eng.cmd(f"GM_SEARCH 1 0 1500 {make_gm_board(vcf_stones)}")
    assert r["tag"] == "VCF" and len(r["pv"]) >= 3, f"Expected multi-step VCF, got {r}"
    print(f"  [PASS] Multi-step VCF solved! move={r['coord']} tag={r['tag']} pv={r['pv_coords']} time={r['elapsed_ms']}ms")

    # 5. Renju forbidden detection (3-3, 4-4, overline 6+)
    # Double-three at (7,7): B(7,6),(7,8) and B(6,7),(8,7)
    b_33 = make_gm_board([(7, 6, 1), (7, 8, 1), (6, 7, 1), (8, 7, 1)])
    info = eng.cmd(f"GM_INFO 1 {b_33}")
    assert [7, 7] in info["forbidden"], f"Expected (7,7) forbidden 3-3: {info}"
    # Overline at (7,7): B(7,4),(7,5),(7,6),(7,8),(7,9) -> 6 in a row!
    b_ol = make_gm_board([(7, 4, 1), (7, 5, 1), (7, 6, 1), (7, 8, 1), (7, 9, 1)])
    info = eng.cmd(f"GM_INFO 1 {b_ol}")
    assert [7, 7] in info["forbidden"], f"Expected (7,7) forbidden overline: {info}"
    # Exact 5 overrides 3-3!
    b_5 = make_gm_board([(7, 5, 1), (7, 6, 1), (7, 8, 1), (7, 9, 1), (6, 7, 1), (8, 7, 1), (6, 6, 1), (8, 8, 1)])
    info = eng.cmd(f"GM_INFO 1 {b_5}")
    assert [7, 7] not in info["forbidden"], f"Exact 5 should NOT be forbidden: {info}"
    print("  [PASS] Renju forbidden rules (3-3, overline, exact-5 exception) verified")

    # 6. Defend against opponent Open-Three
    b_def = make_gm_board([(7, 7, 1), (6, 6, 2), (7, 6, 2), (8, 6, 2), (5, 8, 1), (9, 8, 1)])
    r = eng.cmd(f"GM_SEARCH 1 0 1500 {b_def}")
    assert (r["r"], r["c"]) in ((5, 6), (9, 6)), f"Should block White open-3 on col 6: {r}"
    print(f"  [PASS] Blocks opponent open-3 at {r['coord']} depth={r['depth']} nodes={r['nodes']:,} time={r['elapsed_ms']}ms")

    # 7. Midgame benchmark (2000ms, balanced non-immediate position)
    mid = [
        (7, 7, 1), (6, 8, 2), (8, 8, 1), (7, 8, 2),
        (8, 6, 1), (8, 7, 2), (6, 6, 1), (5, 5, 2),
        (9, 7, 1), (6, 7, 2), (10, 8, 1), (10, 6, 2),
    ]
    eng.cmd("CLEAR_TT gomoku")
    r = eng.cmd(f"GM_SEARCH 1 0 2000 {make_gm_board(mid)}")
    nps = int(r["nodes"] * 1000 / max(1, r["elapsed_ms"]))
    print(
        f"  [BENCH] Gomoku midgame 2s: move={r['coord']} tag={r['tag']} depth={r['depth']} "
        f"nodes={r['nodes']:,} nps={nps:,} time={r['elapsed_ms']}ms score={r['score']} pv={r['pv_coords'][:6]}"
    )


def test_checkers(eng: EngineClient):
    print("\n=== Testing Chinese Checkers ===")
    meta = eng.cmd("CK_META")
    holes = meta["holes"]
    assert len(holes) == 121, f"Expected 121 holes, got {len(holes)}"
    red_home = [h["id"] for h in holes if h["zone"] == "red"]
    blue_home = [h["id"] for h in holes if h["zone"] == "blue"]
    assert len(red_home) == 10 and len(blue_home) == 10
    by_qr = {(h["q"], h["r"]): h["id"] for h in holes}
    print(f"  [PASS] Star geometry exact: 121 holes (10 red, 10 blue, 101 mid)")

    # 1. Standard adjacent multi-hop jump chain test
    # Piece at (q=0, r=4), bridges at (0,3) -> land (0,2), then bridge at (0,1) -> land (0,0)!
    b = ["0"] * 121
    src = by_qr[(0, 4)]
    b[src] = "1"
    b[by_qr[(0, 3)]] = "2"
    b[by_qr[(0, 1)]] = "1"
    r = eng.cmd(f"CK_LEGAL {src} 0 {''.join(b)}")
    tmap = {t["to"]: t["path"] for t in r["targets"]}
    dst = by_qr[(0, 0)]
    assert dst in tmap and len(tmap[dst]) == 3, f"Expected 2-hop jump to (0,0): {tmap}"
    print(f"  [PASS] Standard adjacent multi-hop chain path = {tmap[dst]}")

    # 2. Symmetric long jump (QQ/Super rules) test
    # Piece at (0, 4), single piece at (0, 1) (distance k=3), empty in between -> lands at (0, -2)!
    b2 = ["0"] * 121
    b2[by_qr[(0, 4)]] = "1"
    b2[by_qr[(0, 1)]] = "2"
    r_std = eng.cmd(f"CK_LEGAL {src} 0 {''.join(b2)}")
    r_lj = eng.cmd(f"CK_LEGAL {src} 1 {''.join(b2)}")
    dst_lj = by_qr[(0, -2)]
    assert dst_lj not in {t["to"] for t in r_std["targets"]}, "Standard jump shouldn't long-jump!"
    assert dst_lj in {t["to"] for t in r_lj["targets"]}, "Long jump missed symmetric target!"
    # Adding a second blocker at (0, -1) MUST block the long jump!
    b2[by_qr[(0, -1)]] = "1"
    r_lj2 = eng.cmd(f"CK_LEGAL {src} 1 {''.join(b2)}")
    assert dst_lj not in {t["to"] for t in r_lj2["targets"]}, "Long jump jumped over 2 pieces!"
    print("  [PASS] Symmetric long-jump (QQ rules) exact")

    # 3. Win in 1
    bw = ["0"] * 121
    for i, hid in enumerate(blue_home):
        if i > 0:
            bw[hid] = "1"
    # Place last red piece adjacent to blue_home[0]
    target_h = holes[blue_home[0]]
    # blue_home[0] is (4, -8) apex; wait put blue_home[-1] empty (r=-5) and piece at r=-4 adjacent
    bw = ["0"] * 121
    for hid in blue_home[:-1]:
        bw[hid] = "1"
    last_goal = holes[blue_home[-1]]
    adj_src = by_qr[(last_goal["q"], last_goal["r"] + 1)]
    bw[adj_src] = "1"
    for hid in red_home[:-1]:
        bw[hid] = "2"
    bw[by_qr[(0, 4)]] = "2"  # one blue piece still outside red_home so blue hasn't won yet!
    r = eng.cmd(f"CK_SEARCH 1 0 1000 -1 -1 {''.join(bw)}")
    assert r["from"] == adj_src and r["to"] == blue_home[-1] and r["tag"] == "win-1", r
    print(f"  [PASS] Win-in-1 detected: {r['from_label']} -> {r['to_label']}")

    # 4. Opening search benchmarks (standard & long-jump, 1500ms)
    b_init = ["0"] * 121
    for h in red_home:
        b_init[h] = "1"
    for h in blue_home:
        b_init[h] = "2"
    b_str = "".join(b_init)

    eng.cmd("CLEAR_TT checkers")
    r1 = eng.cmd(f"CK_SEARCH 1 0 1500 -1 -1 {b_str}")
    nps1 = int(r1["nodes"] * 1000 / max(1, r1["elapsed_ms"]))
    print(
        f"  [BENCH] Checkers std 1.5s: {r1['from_label']}->{r1['to_label']} depth={r1['depth']} "
        f"nodes={r1['nodes']:,} nps={nps1:,} time={r1['elapsed_ms']}ms path_hops={len(r1['path'])-1}"
    )

    eng.cmd("CLEAR_TT checkers")
    r2 = eng.cmd(f"CK_SEARCH 1 1 1500 -1 -1 {b_str}")
    nps2 = int(r2["nodes"] * 1000 / max(1, r2["elapsed_ms"]))
    print(
        f"  [BENCH] Checkers long-jump 1.5s: {r2['from_label']}->{r2['to_label']} depth={r2['depth']} "
        f"nodes={r2['nodes']:,} nps={nps2:,} time={r2['elapsed_ms']}ms path_hops={len(r2['path'])-1}"
    )


def main():
    eng = EngineClient()
    try:
        assert eng.cmd("PING")["pong"] is True
        test_xiangqi(eng)
        test_gomoku(eng)
        test_checkers(eng)
        print("\nALL ENGINE TESTS PASSED!")
    finally:
        eng.close()


if __name__ == "__main__":
    main()
