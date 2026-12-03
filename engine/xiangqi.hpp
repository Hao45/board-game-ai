#pragma once

#include "common.hpp"
#include <unordered_map>

namespace xiangqi {

static constexpr int ROWS = 10;
static constexpr int COLS = 9;
static constexpr int SQ_CNT = 90;

static constexpr int RED = 0;
static constexpr int BLACK = 1;

enum PieceType : int8_t {
    PT_NONE = 0,
    PT_KING = 1,
    PT_ADV = 2,
    PT_ELE = 3,
    PT_HORSE = 4,
    PT_ROOK = 5,
    PT_CANNON = 6,
    PT_PAWN = 7
};

static constexpr int INF = 32000;
static constexpr int MATE = 30000;
static constexpr int MAX_PLY = 64;

inline int sq_of(int r, int c) { return r * COLS + c; }
inline int row_of(int sq) { return sq / COLS; }
inline int col_of(int sq) { return sq % COLS; }
inline bool in_board(int r, int c) { return r >= 0 && r < ROWS && c >= 0 && c < COLS; }
inline bool in_palace(int r, int c, int side) {
    if (c < 3 || c > 5) return false;
    return side == RED ? (r >= 7 && r <= 9) : (r >= 0 && r <= 2);
}
inline int ptype(int8_t p) { return p >= 0 ? p : -p; }
inline int pcolor(int8_t p) { return p > 0 ? RED : BLACK; }
inline int8_t make_piece(int side, int pt) {
    return static_cast<int8_t>(side == RED ? pt : -pt);
}

inline uint16_t encode_move(int from, int to) {
    return static_cast<uint16_t>(from | (to << 7));
}
inline int move_from(uint16_t m) { return m & 0x7F; }
inline int move_to(uint16_t m) { return (m >> 7) & 0x7F; }

// Convert internal square to standard UCCI/UCI coordinate (a0 = bottom-left (9,0), i9 = top-right (0,8))
inline std::string sq_to_uci(int sq) {
    int r = row_of(sq), c = col_of(sq);
    std::string s(2, ' ');
    s[0] = static_cast<char>('a' + c);
    s[1] = static_cast<char>('0' + (9 - r));
    return s;
}
inline int uci_to_sq(const std::string& s, size_t off) {
    int c = s[off] - 'a';
    int r = 9 - (s[off + 1] - '0');
    if (!in_board(r, c)) return -1;
    return sq_of(r, c);
}
inline std::string move_to_uci(uint16_t m) {
    if (m == 0) return "0000";
    return sq_to_uci(move_from(m)) + sq_to_uci(move_to(m));
}
inline uint16_t uci_to_move(const std::string& s) {
    if (s.size() < 4) return 0;
    int f = uci_to_sq(s, 0);
    int t = uci_to_sq(s, 2);
    if (f < 0 || t < 0) return 0;
    return encode_move(f, t);
}

// Material values: [pt] (mg, eg)
static constexpr int MAT_MG[8] = {0, 0, 120, 125, 430, 1000, 490, 75};
static constexpr int MAT_EG[8] = {0, 0, 130, 125, 500, 1060, 435, 110};
static constexpr int PHASE_W[8] = {0, 0, 0, 0, 2, 4, 2, 0};  // max = 32
static constexpr int MVV_VAL[8] = {0, 20000, 120, 125, 460, 1020, 490, 100};

// Piece-Square Tables (RED perspective: row 0 = Black back rank, row 9 = Red back rank)
// Carefully symmetric horizontally across col 4!
static constexpr int PST_KING_MG[90] = {
    0,0,0,  0, 0, 0,  0,0,0,
    0,0,0,  0, 0, 0,  0,0,0,
    0,0,0,  0, 0, 0,  0,0,0,
    0,0,0,  0, 0, 0,  0,0,0,
    0,0,0,  0, 0, 0,  0,0,0,
    0,0,0,  0, 0, 0,  0,0,0,
    0,0,0,  0, 0, 0,  0,0,0,
    0,0,0, -18,-14,-18, 0,0,0,
    0,0,0,  -6, -2, -6, 0,0,0,
    0,0,0,   2, 14,  2, 0,0,0,
};
static constexpr int PST_KING_EG[90] = {
    0,0,0,  0, 0, 0,  0,0,0,
    0,0,0,  0, 0, 0,  0,0,0,
    0,0,0,  0, 0, 0,  0,0,0,
    0,0,0,  0, 0, 0,  0,0,0,
    0,0,0,  0, 0, 0,  0,0,0,
    0,0,0,  0, 0, 0,  0,0,0,
    0,0,0,  0, 0, 0,  0,0,0,
    0,0,0,  -4,  2, -4, 0,0,0,
    0,0,0,   2,  8,  2, 0,0,0,
    0,0,0,   4,  8,  4, 0,0,0,
};

static constexpr int PST_ADV[90] = {
    0,0,0,  0, 0, 0,  0,0,0,
    0,0,0,  0, 0, 0,  0,0,0,
    0,0,0,  0, 0, 0,  0,0,0,
    0,0,0,  0, 0, 0,  0,0,0,
    0,0,0,  0, 0, 0,  0,0,0,
    0,0,0,  0, 0, 0,  0,0,0,
    0,0,0,  0, 0, 0,  0,0,0,
    0,0,0, -4, 0,-4,  0,0,0,
    0,0,0,  0,16, 0,  0,0,0,
    0,0,0,  4, 0, 4,  0,0,0,
};

static constexpr int PST_ELE[90] = {
    0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,
    0,0, 4,0, 0,0, 4,0,0,
    0,0, 0,0, 0,0, 0,0,0,
   -6,0, 0,0,20,0, 0,0,-6,
    0,0, 0,0, 0,0, 0,0,0,
    0,0, 6,0, 0,0, 6,0,0,
};

static constexpr int PST_HORSE_MG[90] = {
  -10,  4, 10, 14,  2, 14, 10,  4,-10,
    2, 14, 24, 42, 12, 42, 24, 14,  2,
    6, 20, 48, 44, 34, 44, 48, 20,  6,
    4, 22, 34, 42, 36, 42, 34, 22,  4,
    2, 18, 28, 32, 28, 32, 28, 18,  2,
   -2, 12, 22, 24, 20, 24, 22, 12, -2,
   -8,  8, 16, 16, 14, 16, 16,  8, -8,
  -12,  4, 18, 12,  8, 12, 18,  4,-12,
  -16,  0,  4,  4,-40,  4,  4,  0,-16,
  -20,-12, -6, -8,-14, -8, -6,-12,-20,
};

static constexpr int PST_HORSE_EG[90] = {
   -8,  6, 14, 18,  8, 18, 14,  6, -8,
    4, 16, 28, 44, 22, 44, 28, 16,  4,
   10, 24, 46, 48, 38, 48, 46, 24, 10,
    8, 24, 38, 44, 40, 44, 38, 24,  8,
    4, 20, 30, 36, 32, 36, 30, 20,  4,
    0, 14, 22, 26, 24, 26, 22, 14,  0,
   -6,  8, 16, 18, 16, 18, 16,  8, -6,
  -10,  2, 10, 12,  8, 12, 10,  2,-10,
  -14, -4,  2,  2,-24,  2,  2, -4,-14,
  -18,-10, -6, -6,-10, -6, -6,-10,-18,
};

static constexpr int PST_ROOK_MG[90] = {
   20, 28, 26, 34, 28, 34, 26, 28, 20,
   24, 34, 36, 46, 40, 46, 36, 34, 24,
   14, 26, 28, 38, 34, 38, 28, 26, 14,
   16, 26, 28, 38, 32, 38, 28, 26, 16,
   18, 28, 32, 40, 34, 40, 32, 28, 18,
   12, 24, 24, 34, 28, 34, 24, 24, 12,
    6, 18, 16, 28, 20, 28, 16, 18,  6,
    2, 16, 14, 26, 18, 26, 14, 16,  2,
   -2, 12, 12, 22, 12, 22, 12, 12, -2,
  -16,  4,  6, 18,  4, 18,  6,  4,-16,
};

static constexpr int PST_ROOK_EG[90] = {
   20, 26, 28, 32, 28, 32, 28, 26, 20,
   24, 32, 34, 42, 38, 42, 34, 32, 24,
   18, 24, 26, 34, 32, 34, 26, 24, 18,
   16, 24, 26, 34, 30, 34, 26, 24, 16,
   16, 24, 26, 34, 30, 34, 26, 24, 16,
   12, 20, 22, 28, 24, 28, 22, 20, 12,
    8, 16, 18, 24, 20, 24, 18, 16,  8,
    4, 12, 14, 20, 16, 20, 14, 12,  4,
    2,  8, 10, 16, 10, 16, 10,  8,  2,
   -4,  4,  6, 12,  6, 12,  6,  4, -4,
};

static constexpr int PST_CANNON_MG[90] = {
   12, 14, 18,  8,  4,  8, 18, 14, 12,
    6, 10, 12,  8, 10,  8, 12, 10,  6,
    4,  8, 14, 16, 22, 16, 14,  8,  4,
    2,  6, 10, 12, 20, 12, 10,  6,  2,
    4,  8, 12, 14, 24, 14, 12,  8,  4,
    2,  8, 12, 14, 26, 14, 12,  8,  2,
    0,  6, 10, 10, 22, 10, 10,  6,  0,
    4, 10, 14, 14, 32, 14, 14, 10,  4,
   -2,  2,  4,  6, 10,  6,  4,  2, -2,
   -4,  0,  4,  4,  4,  4,  4,  0, -4,
};

static constexpr int PST_CANNON_EG[90] = {
    8, 10, 12,  6,  6,  6, 12, 10,  8,
    6,  8, 10,  8, 10,  8, 10,  8,  6,
    4,  8, 10, 12, 14, 12, 10,  8,  4,
    2,  6,  8, 10, 14, 10,  8,  6,  2,
    2,  6,  8, 10, 16, 10,  8,  6,  2,
    0,  4,  6,  8, 16,  8,  6,  4,  0,
    0,  4,  6,  8, 14,  8,  6,  4,  0,
    2,  4,  8,  8, 16,  8,  8,  4,  2,
   -2,  0,  2,  4,  8,  4,  2,  0, -2,
   -4, -2,  2,  2,  4,  2,  2, -2, -4,
};

static constexpr int PST_PAWN_MG[90] = {
    4,  8, 14, 20, 24, 20, 14,  8,  4,
   24, 48, 72, 92,104, 92, 72, 48, 24,
   20, 44, 68, 90,106, 90, 68, 44, 20,
   16, 36, 56, 74, 86, 74, 56, 36, 16,
    8, 24, 42, 54, 62, 54, 42, 24,  8,
    2,  0, 14,  0, 20,  0, 14,  0,  2,
   -4,  0,  6,  0, 10,  0,  6,  0, -4,
    0,  0,  0,  0,  0,  0,  0,  0,  0,
    0,  0,  0,  0,  0,  0,  0,  0,  0,
    0,  0,  0,  0,  0,  0,  0,  0,  0,
};

static constexpr int PST_PAWN_EG[90] = {
   10, 14, 22, 28, 32, 28, 22, 14, 10,
   44, 72,102,130,146,130,102, 72, 44,
   38, 66, 96,126,144,126, 96, 66, 38,
   28, 52, 78,104,118,104, 78, 52, 28,
   16, 34, 56, 74, 84, 74, 56, 34, 16,
    4,  0, 18,  0, 24,  0, 18,  0,  4,
   -4,  0,  6,  0, 10,  0,  6,  0, -4,
    0,  0,  0,  0,  0,  0,  0,  0,  0,
    0,  0,  0,  0,  0,  0,  0,  0,  0,
    0,  0,  0,  0,  0,  0,  0,  0,  0,
};

inline int mirror_sq_v(int sq) {
    return (9 - row_of(sq)) * COLS + col_of(sq);
}
inline int mirror_sq_h(int sq) {
    return row_of(sq) * COLS + (8 - col_of(sq));
}

struct TTEntry {
    uint64_t key = 0;
    int16_t score = 0;
    uint16_t move = 0;
    int8_t depth = -1;
    uint8_t flag = 0;  // 0=none, 1=exact, 2=lower, 3=upper
    uint8_t gen = 0;
};

struct SearchResult {
    uint16_t best_move = 0;
    int score = 0;
    int depth = 0;
    uint64_t nodes = 0;
    int elapsed_ms = 0;
    std::string tag;
    std::string cn_move;
    std::vector<uint16_t> pv;
    std::vector<std::string> pv_cn;
    int status = 0;  // 0=ongoing, 1=red_win, 2=black_win, 3=draw
};

class Engine {
public:
    static constexpr size_t TT_SIZE = 1u << 21;  // 2M entries (~32MB)
    static constexpr const char* START_FEN =
        "rnbakabnr/9/1c5c1/p1p1p1p1p/9/9/P1P1P1P1P/1C5C1/9/RNBAKABNR w - - 0 1";

    Engine() : tt_(TT_SIZE) {
        engine_common::SplitMix64 rng(0x13579bdf2468ace0ULL);
        for (int s = 0; s < 2; ++s) {
            for (int pt = 1; pt <= 7; ++pt) {
                for (int sq = 0; sq < SQ_CNT; ++sq) {
                    zob_[s][pt][sq] = rng.next();
                }
            }
        }
        zob_side_ = rng.next();
        build_opening_book();
        load_fen(START_FEN);
    }

    void clear_tt() {
        std::fill(tt_.begin(), tt_.end(), TTEntry{});
        tt_gen_ = 0;
    }

    bool load_fen(const std::string& fen) {
        board_.fill(0);
        king_sq_[RED] = -1;
        king_sq_[BLACK] = -1;
        side_ = RED;
        hash_ = 0;
        rep_stack_.clear();

        int r = 0, c = 0;
        size_t i = 0;
        for (; i < fen.size() && fen[i] != ' '; ++i) {
            char ch = fen[i];
            if (ch == '/') {
                ++r;
                c = 0;
            } else if (ch >= '1' && ch <= '9') {
                c += (ch - '0');
            } else {
                if (!in_board(r, c)) return false;
                int8_t p = char_to_piece(ch);
                if (p == 0) return false;
                int sq = sq_of(r, c);
                board_[sq] = p;
                if (ptype(p) == PT_KING) king_sq_[pcolor(p)] = sq;
                hash_ ^= zob_[pcolor(p)][ptype(p)][sq];
                ++c;
            }
        }
        while (i < fen.size() && fen[i] == ' ') ++i;
        if (i < fen.size() && (fen[i] == 'b' || fen[i] == 'B')) {
            side_ = BLACK;
            hash_ ^= zob_side_;
        }
        if (king_sq_[RED] < 0 || king_sq_[BLACK] < 0) return false;
        rep_stack_.push_back(hash_);
        return true;
    }

    void set_history_hashes(const std::vector<std::string>& uci_moves, const std::string& base_fen = START_FEN) {
        load_fen(base_fen);
        for (const auto& u : uci_moves) {
            uint16_t m = uci_to_move(u);
            if (m != 0 && is_legal_move(m)) {
                do_move_raw(m);
                rep_stack_.push_back(hash_);
            }
        }
    }

    std::string to_fen() const {
        std::string out;
        for (int r = 0; r < ROWS; ++r) {
            int empty = 0;
            for (int c = 0; c < COLS; ++c) {
                int8_t p = board_[sq_of(r, c)];
                if (p == 0) {
                    ++empty;
                } else {
                    if (empty > 0) {
                        out.push_back(static_cast<char>('0' + empty));
                        empty = 0;
                    }
                    out.push_back(piece_to_char(p));
                }
            }
            if (empty > 0) out.push_back(static_cast<char>('0' + empty));
            if (r < 9) out.push_back('/');
        }
        out += (side_ == RED ? " w - - 0 1" : " b - - 0 1");
        return out;
    }

    int side_to_move() const { return side_; }
    uint64_t hash() const { return hash_; }

    bool is_in_check(int side) const {
        int ksq = king_sq_[side];
        if (ksq < 0) return true;
        int kr = row_of(ksq), kc = col_of(ksq);
        int opp = side ^ 1;
        int8_t opp_k = make_piece(opp, PT_KING);
        int8_t opp_r = make_piece(opp, PT_ROOK);
        int8_t opp_c = make_piece(opp, PT_CANNON);
        int8_t opp_h = make_piece(opp, PT_HORSE);
        int8_t opp_p = make_piece(opp, PT_PAWN);

        // 1. Orthogonal rays (facing king, rook, cannon)
        static constexpr int ODR[4] = {-1, 1, 0, 0};
        static constexpr int ODC[4] = {0, 0, -1, 1};
        for (int d = 0; d < 4; ++d) {
            int dr = ODR[d], dc = ODC[d];
            int r = kr + dr, c = kc + dc;
            bool screen = false;
            while (in_board(r, c)) {
                int8_t p = board_[sq_of(r, c)];
                if (p != 0) {
                    if (!screen) {
                        if (p == opp_r || (d < 2 && p == opp_k)) return true;
                        screen = true;
                    } else {
                        if (p == opp_c) return true;
                        break;
                    }
                }
                r += dr;
                c += dc;
            }
        }

        // 2. Enemy horses (check horse's blocking leg!)
        static constexpr int HDR[8] = {-2, -2, 2, 2, -1, -1, 1, 1};
        static constexpr int HDC[8] = {-1, 1, -1, 1, -2, 2, -2, 2};
        static constexpr int LDR[8] = {-1, -1, 1, 1, -1, -1, 1, 1};
        static constexpr int LDC[8] = {-1, 1, -1, 1, -1, 1, -1, 1};
        for (int i = 0; i < 8; ++i) {
            int hr = kr + HDR[i], hc = kc + HDC[i];
            if (in_board(hr, hc) && board_[sq_of(hr, hc)] == opp_h) {
                int lr = kr + LDR[i], lc = kc + LDC[i];
                if (board_[sq_of(lr, lc)] == 0) return true;
            }
        }

        // 3. Enemy pawns
        int pfr = (side == RED) ? (kr - 1) : (kr + 1);
        if (in_board(pfr, kc) && board_[sq_of(pfr, kc)] == opp_p) return true;
        if (kc > 0 && board_[sq_of(kr, kc - 1)] == opp_p) return true;
        if (kc < 8 && board_[sq_of(kr, kc + 1)] == opp_p) return true;

        return false;
    }

    std::vector<uint16_t> legal_moves() {
        uint16_t buf[128];
        int cnt = gen_pseudo_moves(buf, false);
        std::vector<uint16_t> out;
        out.reserve(cnt);
        int us = side_;
        for (int i = 0; i < cnt; ++i) {
            uint16_t m = buf[i];
            int8_t cap = do_move_raw(m);
            if (!is_in_check(us)) out.push_back(m);
            undo_move_raw(m, cap);
        }
        return out;
    }

    bool is_legal_move(uint16_t m) {
        auto ms = legal_moves();
        return std::find(ms.begin(), ms.end(), m) != ms.end();
    }

    bool is_insufficient_material() const {
        for (int sq = 0; sq < SQ_CNT; ++sq) {
            int pt = ptype(board_[sq]);
            if (pt == PT_ROOK || pt == PT_HORSE || pt == PT_CANNON || pt == PT_PAWN) return false;
        }
        return true;
    }

    // Standard Chinese Xiangqi 4-char algebraic notation (e.g. 炮二平五, 马8进7)
    std::string format_cn_move(uint16_t m) const {
        if (m == 0) return "-";
        int f = move_from(m), t = move_to(m);
        int8_t p = board_[f];
        if (p == 0) return move_to_uci(m);
        int side = pcolor(p);
        int pt = ptype(p);
        int fr = row_of(f), fc = col_of(f);
        int tr = row_of(t), tc = col_of(t);

        static const char* RED_NUM[10] = {"", "一", "二", "三", "四", "五", "六", "七", "八", "九"};
        static const char* BLK_NUM[10] = {"", "１", "２", "３", "４", "５", "６", "７", "８", "９"};
        static const char* BLK_ASC[10] = {"", "1", "2", "3", "4", "5", "6", "7", "8", "9"};
        (void)BLK_NUM;
        static const char* RED_NAME[8] = {"", "帅", "仕", "相", "马", "车", "炮", "兵"};
        static const char* BLK_NAME[8] = {"", "将", "士", "象", "马", "车", "炮", "卒"};

        auto file_str = [&](int col) -> std::string {
            int idx = (side == RED) ? (9 - col) : (col + 1);
            return side == RED ? RED_NUM[idx] : BLK_ASC[idx];
        };
        auto dist_str = [&](int d) -> std::string {
            return side == RED ? RED_NUM[d] : BLK_ASC[d];
        };

        std::string pname = (side == RED ? RED_NAME[pt] : BLK_NAME[pt]);

        // Disambiguation if another identical piece shares the same file
        std::vector<int> same_file;
        if (pt == PT_ROOK || pt == PT_HORSE || pt == PT_CANNON || pt == PT_PAWN) {
            for (int r = 0; r < ROWS; ++r) {
                if (board_[sq_of(r, fc)] == p) same_file.push_back(r);
            }
        }
        std::string head;
        if (same_file.size() >= 2) {
            // Order from front (closest to opponent) to back
            if (side == BLACK) std::reverse(same_file.begin(), same_file.end());
            int pos = 0;
            for (size_t i = 0; i < same_file.size(); ++i) {
                if (same_file[i] == fr) { pos = static_cast<int>(i); break; }
            }
            if (same_file.size() == 2) {
                head = (pos == 0 ? "前" : "后") + pname;
            } else if (same_file.size() == 3) {
                static const char* T3[3] = {"前", "中", "后"};
                head = std::string(T3[pos]) + pname;
            } else {
                head = dist_str(pos + 1) + pname;
            }
        } else {
            head = pname + file_str(fc);
        }

        std::string action, tail;
        if (fr == tr) {
            action = "平";
            tail = file_str(tc);
        } else {
            bool forward = (side == RED) ? (tr < fr) : (tr > fr);
            action = forward ? "进" : "退";
            if (fc == tc) {
                tail = dist_str(std::abs(tr - fr));
            } else {
                tail = file_str(tc);
            }
        }
        return head + action + tail;
    }

    // Public wrapper to translate a UCI PV sequence into Chinese notation
    std::vector<std::string> translate_uci_pv(const std::vector<std::string>& ucis) {
        std::vector<uint16_t> mv;
        mv.reserve(ucis.size());
        for (const auto& u : ucis) {
            uint16_t m = uci_to_move(u);
            if (m == 0) break;
            mv.push_back(m);
        }
        return format_pv_cn(mv);
    }

    int game_status() {
        if (is_insufficient_material()) return 3;
        if (legal_moves().empty()) {
            // In Xiangqi, BOTH checkmate and stalemate (困毙) lose!
            return (side_ == RED) ? 2 : 1;
        }
        return 0;
    }

    SearchResult search(int time_ms) {
        SearchResult res;
        timer_.reset(time_ms);
        nodes_ = 0;
        ++tt_gen_;

        int st = game_status();
        if (st != 0) {
            res.status = st;
            res.tag = "gameover";
            return res;
        }

        // 1. Opening book probe (with deterministic highest-weight master move)
        auto bit = book_.find(hash_);
        if (bit != book_.end() && !bit->second.empty()) {
            uint16_t bm = bit->second[0];
            if (is_legal_move(bm)) {
                res.best_move = bm;
                res.score = (side_ == RED ? 25 : -10);
                res.depth = 1;
                res.nodes = 1;
                res.tag = "book";
                res.cn_move = format_cn_move(bm);
                res.pv = {bm};
                res.pv_cn = {res.cn_move};
                res.elapsed_ms = timer_.elapsed_ms();
                return res;
            }
        }

        auto root_legal = legal_moves();
        if (root_legal.size() == 1) {
            uint16_t bm = root_legal[0];
            res.best_move = bm;
            res.score = evaluate(side_);
            res.depth = 1;
            res.nodes = 1;
            res.tag = "only-move";
            res.cn_move = format_cn_move(bm);
            res.pv = {bm};
            res.pv_cn = {res.cn_move};
            res.elapsed_ms = timer_.elapsed_ms();
            return res;
        }

        // Decay history
        for (int s = 0; s < 2; ++s)
            for (int f = 0; f < SQ_CNT; ++f)
                for (int t = 0; t < SQ_CNT; ++t)
                    history_[s][f][t] >>= 2;
        for (int p = 0; p < MAX_PLY; ++p) killers_[p][0] = killers_[p][1] = 0;
        std::memset(countermove_, 0, sizeof(countermove_));

        uint16_t best_move = root_legal[0];
        int best_score = 0;
        int completed_depth = 0;
        std::vector<uint16_t> best_pv = {best_move};

        // Initial static ordering for root
        uint16_t tt_mv = 0;
        {
            const TTEntry& e = tt_[hash_ & (TT_SIZE - 1)];
            if (e.key == hash_ && e.flag != 0) tt_mv = e.move;
        }
        std::sort(root_legal.begin(), root_legal.end(), [&](uint16_t a, uint16_t b) {
            return score_move(a, 0, tt_mv, 0) > score_move(b, 0, tt_mv, 0);
        });

        for (int depth = 1; depth <= 28; ++depth) {
            int alpha = -INF;
            int beta = INF;
            int delta = 55;
            if (depth >= 4 && std::abs(best_score) < MATE - 200) {
                alpha = std::max(-INF, best_score - delta);
                beta = std::min(INF, best_score + delta);
            }

            uint16_t cur_best = best_move;
            int cur_score = -INF;
            bool ok = true;

            while (true) {
                cur_score = -INF;
                int a = alpha;
                auto it = std::find(root_legal.begin(), root_legal.end(), best_move);
                if (it != root_legal.end() && it != root_legal.begin()) {
                    std::iter_swap(root_legal.begin(), it);
                }
                for (size_t i = 0; i < root_legal.size(); ++i) {
                    uint16_t m = root_legal[i];
                    int8_t cap = do_move_raw(m);
                    rep_stack_.push_back(hash_);
                    int sc;
                    if (i == 0) {
                        sc = -negamax(depth - 1, -beta, -a, 1, true, m);
                    } else {
                        sc = -negamax(depth - 1, -a - 1, -a, 1, true, m);
                        if (!timer_.stopped && sc > a && sc < beta) {
                            sc = -negamax(depth - 1, -beta, -a, 1, true, m);
                        }
                    }
                    rep_stack_.pop_back();
                    undo_move_raw(m, cap);
                    if (timer_.stopped) { ok = false; break; }

                    if (sc > cur_score) {
                        cur_score = sc;
                        cur_best = m;
                        if (sc > a) a = sc;
                        if (a >= beta) break;
                    }
                }
                if (!ok) break;
                if (cur_score <= alpha) {
                    beta = (alpha + beta) / 2;
                    alpha = std::max(-INF, cur_score - delta);
                    delta = delta * 2 + 40;
                } else if (cur_score >= beta) {
                    beta = std::min(INF, cur_score + delta);
                    delta = delta * 2 + 40;
                } else {
                    break;
                }
                if (delta > 1500) { alpha = -INF; beta = INF; }
            }

            if (ok) {
                best_move = cur_best;
                best_score = cur_score;
                completed_depth = depth;
                // Store root TT entry
                TTEntry& e = tt_[hash_ & (TT_SIZE - 1)];
                e = {hash_, static_cast<int16_t>(best_score), best_move,
                     static_cast<int8_t>(depth), 1, tt_gen_};
                best_pv = extract_pv(best_move, std::min(depth, 10));
                if (best_score >= MATE - depth || best_score <= -MATE + depth) break;
                if (timer_.elapsed_ms() * 100 >= time_ms * 58 && depth >= 5) break;
            } else {
                break;
            }
        }

        res.best_move = best_move;
        res.score = best_score;
        res.depth = std::max(1, completed_depth);
        res.nodes = nodes_;
        res.cn_move = format_cn_move(best_move);
        res.pv = best_pv;
        res.pv_cn = format_pv_cn(best_pv);
        if (best_score >= MATE - 100) res.tag = "mate";
        else if (best_score <= -MATE + 100) res.tag = "mated";
        else res.tag = "search";
        res.elapsed_ms = timer_.elapsed_ms();
        return res;
    }

private:
    static int8_t char_to_piece(char ch) {
        switch (ch) {
            case 'K': return PT_KING;
            case 'A': return PT_ADV;
            case 'B': case 'E': return PT_ELE;
            case 'N': case 'H': return PT_HORSE;
            case 'R': return PT_ROOK;
            case 'C': return PT_CANNON;
            case 'P': return PT_PAWN;
            case 'k': return -PT_KING;
            case 'a': return -PT_ADV;
            case 'b': case 'e': return -PT_ELE;
            case 'n': case 'h': return -PT_HORSE;
            case 'r': return -PT_ROOK;
            case 'c': return -PT_CANNON;
            case 'p': return -PT_PAWN;
            default: return 0;
        }
    }

    static char piece_to_char(int8_t p) {
        static constexpr char R[8] = {'.', 'K', 'A', 'B', 'N', 'R', 'C', 'P'};
        static constexpr char B[8] = {'.', 'k', 'a', 'b', 'n', 'r', 'c', 'p'};
        return p >= 0 ? R[p] : B[-p];
    }

    inline int8_t do_move_raw(uint16_t m) {
        int f = move_from(m), t = move_to(m);
        int8_t p = board_[f];
        int8_t cap = board_[t];
        int us = side_;
        int pt = ptype(p);

        hash_ ^= zob_[us][pt][f];
        hash_ ^= zob_[us][pt][t];
        if (cap != 0) {
            int opp = us ^ 1;
            int cpt = ptype(cap);
            hash_ ^= zob_[opp][cpt][t];
            if (cpt == PT_KING) king_sq_[opp] = -1;
        }
        board_[t] = p;
        board_[f] = 0;
        if (pt == PT_KING) king_sq_[us] = t;
        side_ ^= 1;
        hash_ ^= zob_side_;
        return cap;
    }

    inline void undo_move_raw(uint16_t m, int8_t cap) {
        side_ ^= 1;
        hash_ ^= zob_side_;
        int us = side_;
        int f = move_from(m), t = move_to(m);
        int8_t p = board_[t];
        int pt = ptype(p);

        hash_ ^= zob_[us][pt][t];
        hash_ ^= zob_[us][pt][f];
        if (cap != 0) {
            int opp = us ^ 1;
            int cpt = ptype(cap);
            hash_ ^= zob_[opp][cpt][t];
            if (cpt == PT_KING) king_sq_[opp] = t;
        }
        board_[f] = p;
        board_[t] = cap;
        if (pt == PT_KING) king_sq_[us] = f;
    }

    inline void do_null_move() {
        side_ ^= 1;
        hash_ ^= zob_side_;
    }

    int gen_pseudo_moves(uint16_t* out, bool caps_only) const {
        int cnt = 0;
        int us = side_;
        auto is_friend = [&](int8_t p) { return us == RED ? (p > 0) : (p < 0); };
        auto is_enemy = [&](int8_t p) { return us == RED ? (p < 0) : (p > 0); };

        for (int sq = 0; sq < SQ_CNT; ++sq) {
            int8_t p = board_[sq];
            if (!is_friend(p)) continue;
            int r = row_of(sq), c = col_of(sq);
            int pt = ptype(p);

            switch (pt) {
                case PT_KING: {
                    static constexpr int DR[4] = {-1, 1, 0, 0};
                    static constexpr int DC[4] = {0, 0, -1, 1};
                    for (int d = 0; d < 4; ++d) {
                        int nr = r + DR[d], nc = c + DC[d];
                        if (!in_palace(nr, nc, us)) continue;
                        int nsq = sq_of(nr, nc);
                        int8_t tp = board_[nsq];
                        if (is_friend(tp)) continue;
                        if (!caps_only || tp != 0) out[cnt++] = encode_move(sq, nsq);
                    }
                    break;
                }
                case PT_ADV: {
                    static constexpr int DR[4] = {-1, -1, 1, 1};
                    static constexpr int DC[4] = {-1, 1, -1, 1};
                    for (int d = 0; d < 4; ++d) {
                        int nr = r + DR[d], nc = c + DC[d];
                        if (!in_palace(nr, nc, us)) continue;
                        int nsq = sq_of(nr, nc);
                        int8_t tp = board_[nsq];
                        if (is_friend(tp)) continue;
                        if (!caps_only || tp != 0) out[cnt++] = encode_move(sq, nsq);
                    }
                    break;
                }
                case PT_ELE: {
                    static constexpr int DR[4] = {-2, -2, 2, 2};
                    static constexpr int DC[4] = {-2, 2, -2, 2};
                    for (int d = 0; d < 4; ++d) {
                        int nr = r + DR[d], nc = c + DC[d];
                        if (!in_board(nr, nc)) continue;
                        // Cannot cross river
                        if (us == RED ? (nr < 5) : (nr > 4)) continue;
                        // Check elephant eye
                        int er = r + DR[d] / 2, ec = c + DC[d] / 2;
                        if (board_[sq_of(er, ec)] != 0) continue;
                        int nsq = sq_of(nr, nc);
                        int8_t tp = board_[nsq];
                        if (is_friend(tp)) continue;
                        if (!caps_only || tp != 0) out[cnt++] = encode_move(sq, nsq);
                    }
                    break;
                }
                case PT_HORSE: {
                    static constexpr int LDR[4] = {-1, 1, 0, 0};
                    static constexpr int LDC[4] = {0, 0, -1, 1};
                    static constexpr int TDR[4][2] = {{-2, -2}, {2, 2}, {-1, 1}, {-1, 1}};
                    static constexpr int TDC[4][2] = {{-1, 1}, {-1, 1}, {-2, -2}, {2, 2}};
                    for (int d = 0; d < 4; ++d) {
                        int lr = r + LDR[d], lc = c + LDC[d];
                        if (!in_board(lr, lc) || board_[sq_of(lr, lc)] != 0) continue;
                        for (int k = 0; k < 2; ++k) {
                            int nr = r + TDR[d][k], nc = c + TDC[d][k];
                            if (!in_board(nr, nc)) continue;
                            int nsq = sq_of(nr, nc);
                            int8_t tp = board_[nsq];
                            if (is_friend(tp)) continue;
                            if (!caps_only || tp != 0) out[cnt++] = encode_move(sq, nsq);
                        }
                    }
                    break;
                }
                case PT_ROOK: {
                    static constexpr int DR[4] = {-1, 1, 0, 0};
                    static constexpr int DC[4] = {0, 0, -1, 1};
                    for (int d = 0; d < 4; ++d) {
                        int nr = r + DR[d], nc = c + DC[d];
                        while (in_board(nr, nc)) {
                            int nsq = sq_of(nr, nc);
                            int8_t tp = board_[nsq];
                            if (tp == 0) {
                                if (!caps_only) out[cnt++] = encode_move(sq, nsq);
                            } else {
                                if (is_enemy(tp)) out[cnt++] = encode_move(sq, nsq);
                                break;
                            }
                            nr += DR[d];
                            nc += DC[d];
                        }
                    }
                    break;
                }
                case PT_CANNON: {
                    static constexpr int DR[4] = {-1, 1, 0, 0};
                    static constexpr int DC[4] = {0, 0, -1, 1};
                    for (int d = 0; d < 4; ++d) {
                        int nr = r + DR[d], nc = c + DC[d];
                        bool jumped = false;
                        while (in_board(nr, nc)) {
                            int nsq = sq_of(nr, nc);
                            int8_t tp = board_[nsq];
                            if (!jumped) {
                                if (tp == 0) {
                                    if (!caps_only) out[cnt++] = encode_move(sq, nsq);
                                } else {
                                    jumped = true;
                                }
                            } else {
                                if (tp != 0) {
                                    if (is_enemy(tp)) out[cnt++] = encode_move(sq, nsq);
                                    break;
                                }
                            }
                            nr += DR[d];
                            nc += DC[d];
                        }
                    }
                    break;
                }
                case PT_PAWN: {
                    int fr = (us == RED) ? (r - 1) : (r + 1);
                    if (in_board(fr, c)) {
                        int nsq = sq_of(fr, c);
                        int8_t tp = board_[nsq];
                        if (!is_friend(tp) && (!caps_only || tp != 0))
                            out[cnt++] = encode_move(sq, nsq);
                    }
                    bool crossed = (us == RED) ? (r <= 4) : (r >= 5);
                    if (crossed) {
                        if (c > 0) {
                            int nsq = sq_of(r, c - 1);
                            int8_t tp = board_[nsq];
                            if (!is_friend(tp) && (!caps_only || tp != 0))
                                out[cnt++] = encode_move(sq, nsq);
                        }
                        if (c < 8) {
                            int nsq = sq_of(r, c + 1);
                            int8_t tp = board_[nsq];
                            if (!is_friend(tp) && (!caps_only || tp != 0))
                                out[cnt++] = encode_move(sq, nsq);
                        }
                    }
                    break;
                }
            }
        }
        return cnt;
    }

    int score_move(uint16_t m, int ply, uint16_t tt_mv, uint16_t prev_mv) const {
        if (m == tt_mv) return 10000000;
        int f = move_from(m), t = move_to(m);
        int8_t cap = board_[t];
        int8_t p = board_[f];
        if (cap != 0) {
            return 1000000 + MVV_VAL[ptype(cap)] * 16 - MVV_VAL[ptype(p)];
        }
        if (ply < MAX_PLY) {
            if (m == killers_[ply][0]) return 900000;
            if (m == killers_[ply][1]) return 890000;
        }
        if (prev_mv != 0 && m == countermove_[side_][move_from(prev_mv)][move_to(prev_mv)]) {
            return 880000;
        }
        return history_[side_][f][t];
    }

    int evaluate(int side) const {
        int mg[2] = {0, 0};
        int eg[2] = {0, 0};
        int phase = 0;
        int total_pieces = 0;
        int cnt[2][8]{};
        int rooks[2][2]{}, rcnt[2] = {0, 0};
        int cannons[2][2]{}, ccnt[2] = {0, 0};
        int horses[2][2]{}, hcnt[2] = {0, 0};

        for (int sq = 0; sq < SQ_CNT; ++sq) {
            int8_t p = board_[sq];
            if (p == 0) continue;
            ++total_pieces;
            int s = pcolor(p);
            int pt = ptype(p);
            int rsq = (s == RED) ? sq : mirror_sq_v(sq);
            ++cnt[s][pt];
            phase += PHASE_W[pt];
            mg[s] += MAT_MG[pt];
            eg[s] += MAT_EG[pt];

            switch (pt) {
                case PT_KING:
                    mg[s] += PST_KING_MG[rsq];
                    eg[s] += PST_KING_EG[rsq];
                    break;
                case PT_ADV:
                    mg[s] += PST_ADV[rsq];
                    eg[s] += PST_ADV[rsq];
                    break;
                case PT_ELE:
                    mg[s] += PST_ELE[rsq];
                    eg[s] += PST_ELE[rsq];
                    break;
                case PT_HORSE:
                    mg[s] += PST_HORSE_MG[rsq];
                    eg[s] += PST_HORSE_EG[rsq];
                    if (hcnt[s] < 2) horses[s][hcnt[s]++] = sq;
                    break;
                case PT_ROOK:
                    mg[s] += PST_ROOK_MG[rsq];
                    eg[s] += PST_ROOK_EG[rsq];
                    if (rcnt[s] < 2) rooks[s][rcnt[s]++] = sq;
                    break;
                case PT_CANNON:
                    mg[s] += PST_CANNON_MG[rsq];
                    eg[s] += PST_CANNON_EG[rsq];
                    if (ccnt[s] < 2) cannons[s][ccnt[s]++] = sq;
                    break;
                case PT_PAWN: {
                    mg[s] += PST_PAWN_MG[rsq];
                    eg[s] += PST_PAWN_EG[rsq];
                    int r = row_of(sq), c = col_of(sq);
                    bool crossed = (s == RED) ? (r <= 4) : (r >= 5);
                    if (crossed && c < 8 && board_[sq + 1] == p) {
                        // Connected passed pawns!
                        mg[s] += 22;
                        eg[s] += 36;
                    }
                    break;
                }
            }
        }

        // Dynamic piece synergy (Cannon likes crowded board; Horse likes open board)
        int crowd = total_pieces - 18;
        for (int s = 0; s < 2; ++s) {
            int opp = s ^ 1;
            mg[s] += cnt[s][PT_CANNON] * crowd * 4;
            eg[s] += cnt[s][PT_HORSE] * (-crowd) * 3;

            // King safety: advisor + elephant pairs matter hugely vs opponent heavy pieces!
            int opp_heavy = cnt[opp][PT_ROOK] * 3 + cnt[opp][PT_CANNON] * 2 + cnt[opp][PT_HORSE] * 2;
            if (opp_heavy >= 3) {
                if (cnt[s][PT_ADV] == 2 && cnt[s][PT_ELE] == 2) mg[s] += 42;
                else if (cnt[s][PT_ADV] == 2) mg[s] += 18;
                else if (cnt[s][PT_ADV] == 0) mg[s] -= 32 + opp_heavy * 5;
                if (cnt[s][PT_ELE] == 0 && cnt[opp][PT_ROOK] > 0) mg[s] -= 22;
            }
            // Advisors especially important vs enemy Horses; Elephants vs enemy Rooks/Cannons
            if (cnt[opp][PT_CANNON] > 0 && cnt[s][PT_ADV] == 2) eg[s] += 14;
            if (cnt[s][PT_CANNON] == 2 && cnt[s][PT_ROOK] > 0) mg[s] += 20;

            // Rook mobility & tactical file control
            for (int i = 0; i < rcnt[s]; ++i) {
                int rsq = rooks[s][i];
                int r = row_of(rsq), c = col_of(rsq);
                int mob = 0;
                for (int rr = r - 1; rr >= 0; --rr) { ++mob; if (board_[sq_of(rr, c)] != 0) break; }
                for (int rr = r + 1; rr < ROWS; ++rr) { ++mob; if (board_[sq_of(rr, c)] != 0) break; }
                for (int cc = c - 1; cc >= 0; --cc) { ++mob; if (board_[sq_of(r, cc)] != 0) break; }
                for (int cc = c + 1; cc < COLS; ++cc) { ++mob; if (board_[sq_of(r, cc)] != 0) break; }
                mg[s] += (mob - 7) * 5;
                eg[s] += (mob - 7) * 6;
                // Trapped corner rook penalty
                if ((s == RED && r == 9 && (c == 0 || c == 8)) ||
                    (s == BLACK && r == 0 && (c == 0 || c == 8))) {
                    if (mob <= 3) mg[s] -= 28;
                }
                // Attacking enemy palace file bonus (肋道)
                if (c == 3 || c == 5) {
                    bool enemy_half = (s == RED) ? (r <= 4) : (r >= 5);
                    if (enemy_half) { mg[s] += 16; eg[s] += 14; }
                }
            }

            // Horse mobility (detects 蹩马腿 / trapped horses!)
            static constexpr int LDR[4] = {-1, 1, 0, 0};
            static constexpr int LDC[4] = {0, 0, -1, 1};
            static constexpr int TDR[4][2] = {{-2, -2}, {2, 2}, {-1, 1}, {-1, 1}};
            static constexpr int TDC[4][2] = {{-1, 1}, {-1, 1}, {-2, -2}, {2, 2}};
            for (int i = 0; i < hcnt[s]; ++i) {
                int hsq = horses[s][i];
                int r = row_of(hsq), c = col_of(hsq);
                int mob = 0;
                for (int d = 0; d < 4; ++d) {
                    int lr = r + LDR[d], lc = c + LDC[d];
                    if (!in_board(lr, lc) || board_[sq_of(lr, lc)] != 0) continue;
                    for (int k = 0; k < 2; ++k) {
                        int nr = r + TDR[d][k], nc = c + TDC[d][k];
                        if (!in_board(nr, nc)) continue;
                        int8_t tp = board_[sq_of(nr, nc)];
                        if (tp == 0 || pcolor(tp) != s) ++mob;
                    }
                }
                mg[s] += (mob - 4) * 7;
                eg[s] += (mob - 4) * 8;
                if (mob == 0) { mg[s] -= 45; eg[s] -= 45; }
            }

            // Cannon threats: 空头炮 (Hollow cannon) & 镇中炮 (Central pin) & 沉底炮
            int eksq = king_sq_[opp];
            int ekr = row_of(eksq), ekc = col_of(eksq);
            for (int i = 0; i < ccnt[s]; ++i) {
                int csq = cannons[s][i];
                int r = row_of(csq), c = col_of(csq);
                if (c == ekc) {
                    int r0 = std::min(r, ekr) + 1, r1 = std::max(r, ekr) - 1;
                    int between = 0;
                    for (int rr = r0; rr <= r1; ++rr) {
                        if (board_[sq_of(rr, c)] != 0) ++between;
                    }
                    if (between == 0 && (cnt[s][PT_ROOK] > 0 || cnt[s][PT_HORSE] > 0 || cnt[s][PT_CANNON] >= 2)) {
                        mg[s] += 125;  // Deadly 空头炮!
                        eg[s] += 70;
                    } else if (between == 1) {
                        mg[s] += 36;
                    } else if (between == 2) {
                        mg[s] += 24;   // 镇中炮 / 担子炮 pressure
                    }
                }
                // 沉底炮 on enemy back rank with low blocker count
                if (r == ekr) {
                    int c0 = std::min(c, ekc) + 1, c1 = std::max(c, ekc) - 1;
                    int between = 0;
                    for (int cc = c0; cc <= c1; ++cc)
                        if (board_[sq_of(r, cc)] != 0) ++between;
                    if (between == 0 && (cnt[s][PT_ROOK] > 0 || cnt[s][PT_HORSE] > 0)) {
                        mg[s] += 40;
                    }
                }
            }
        }

        if (phase > 32) phase = 32;
        int red_mg = mg[RED] - mg[BLACK];
        int red_eg = eg[RED] - eg[BLACK];
        int red_eval = (red_mg * phase + red_eg * (32 - phase)) / 32;
        return (side == RED ? red_eval : -red_eval) + 14;  // tempo bonus
    }

    int count_repetition() const {
        int c = 0;
        int n = static_cast<int>(rep_stack_.size());
        // Current position is rep_stack_.back()
        for (int i = n - 3; i >= 0; i -= 2) {
            if (rep_stack_[i] == hash_) ++c;
        }
        return c;
    }

    bool has_non_pawn_material(int side) const {
        for (int sq = 0; sq < SQ_CNT; ++sq) {
            int8_t p = board_[sq];
            if (p != 0 && pcolor(p) == side) {
                int pt = ptype(p);
                if (pt == PT_ROOK || pt == PT_HORSE || pt == PT_CANNON) return true;
            }
        }
        return false;
    }

    int qsearch(int alpha, int beta, int ply) {
        if ((nodes_ & 2047) == 0 && timer_.check_stop()) return 0;
        ++nodes_;

        if (ply >= MAX_PLY - 1) return evaluate(side_);

        bool in_chk = is_in_check(side_);
        if (!in_chk) {
            int stand = evaluate(side_);
            if (stand >= beta) return stand;
            if (stand > alpha) alpha = stand;
        }

        uint16_t moves[128];
        int scores[128];
        // When in check, search ALL evasions (otherwise misses mates in qsearch!)
        int cnt = gen_pseudo_moves(moves, !in_chk);
        for (int i = 0; i < cnt; ++i) {
            int t = move_to(moves[i]);
            int f = move_from(moves[i]);
            int8_t cap = board_[t];
            scores[i] = cap != 0
                ? (100000 + MVV_VAL[ptype(cap)] * 16 - MVV_VAL[ptype(board_[f])])
                : history_[side_][f][t];
        }

        int us = side_;
        int legal_cnt = 0;
        int best = in_chk ? (-MATE + ply) : alpha;

        for (int i = 0; i < cnt; ++i) {
            // Selection sort next best move
            int bi = i;
            for (int j = i + 1; j < cnt; ++j)
                if (scores[j] > scores[bi]) bi = j;
            if (bi != i) {
                std::swap(moves[i], moves[bi]);
                std::swap(scores[i], scores[bi]);
            }
            uint16_t m = moves[i];

            int8_t cap = do_move_raw(m);
            if (is_in_check(us)) {
                undo_move_raw(m, cap);
                continue;
            }
            ++legal_cnt;
            int sc = -qsearch(-beta, -alpha, ply + 1);
            undo_move_raw(m, cap);
            if (timer_.stopped) return 0;

            if (sc > best) {
                best = sc;
                if (sc > alpha) {
                    alpha = sc;
                    if (alpha >= beta) return beta;
                }
            }
        }

        if (in_chk && legal_cnt == 0) return -MATE + ply;
        return best;
    }

    int negamax(int depth, int alpha, int beta, int ply, bool allow_null, uint16_t prev_mv) {
        if ((nodes_ & 2047) == 0 && timer_.check_stop()) return 0;

        if (ply >= MAX_PLY - 1) return evaluate(side_);

        // Repetition check (strongly discourage perpetual check!)
        if (ply > 0 && count_repetition() >= 1) {
            bool in_chk = is_in_check(side_);
            // If opponent just gave check repeatedly, that's slightly positive for us (opponent violates 长将)
            if (in_chk) return 60;
            // If WE are repeating without advantage, return draw-ish score
            return -20;
        }

        bool is_pv = (beta - alpha) > 1;
        bool in_chk = is_in_check(side_);

        // Check extension (critical for Xiangqi forcing mate nets!)
        if (in_chk && ply < 24) ++depth;

        if (depth <= 0) {
            return qsearch(alpha, beta, ply);
        }

        ++nodes_;

        // Mate distance pruning
        alpha = std::max(alpha, -MATE + ply);
        beta = std::min(beta, MATE - ply - 1);
        if (alpha >= beta) return alpha;

        // TT probe
        TTEntry& tte = tt_[hash_ & (TT_SIZE - 1)];
        uint16_t tt_mv = 0;
        if (tte.key == hash_ && tte.flag != 0) {
            tt_mv = tte.move;
            if (!is_pv && tte.depth >= depth) {
                int s = tte.score;
                if (s > MATE - 200) s -= ply;
                else if (s < -MATE + 200) s += ply;
                if (tte.flag == 1) return s;
                if (tte.flag == 2 && s >= beta) return s;
                if (tte.flag == 3 && s <= alpha) return s;
            }
        }

        int static_eval = in_chk ? -INF : evaluate(side_);

        // Reverse futility pruning (conservative margin for Xiangqi's high piece values)
        if (!is_pv && !in_chk && depth <= 2 && std::abs(beta) < MATE - 200) {
            int margin = 260 * depth;
            if (static_eval - margin >= beta) return static_eval - margin;
        }

        // Null-Move Pruning
        if (allow_null && !is_pv && !in_chk && depth >= 3 && has_non_pawn_material(side_) &&
            static_eval >= beta) {
            int R = (depth >= 6) ? 3 : 2;
            do_null_move();
            rep_stack_.push_back(hash_);
            int nsc = -negamax(depth - 1 - R, -beta, -beta + 1, ply + 1, false, 0);
            rep_stack_.pop_back();
            do_null_move();
            if (timer_.stopped) return 0;
            if (nsc >= beta) {
                return (nsc >= MATE - 200) ? beta : nsc;
            }
        }

        // Internal Iterative Deepening when missing TT move in PV
        if (is_pv && tt_mv == 0 && depth >= 5) {
            negamax(depth - 2, alpha, beta, ply, false, prev_mv);
            if (timer_.stopped) return 0;
            if (tte.key == hash_ && tte.flag != 0) tt_mv = tte.move;
        }

        uint16_t moves[128];
        int scores[128];
        int cnt = gen_pseudo_moves(moves, false);
        for (int i = 0; i < cnt; ++i) {
            scores[i] = score_move(moves[i], ply, tt_mv, prev_mv);
        }

        int us = side_;
        int orig_alpha = alpha;
        int best_score = -INF;
        uint16_t best_move = 0;
        int legal_cnt = 0;

        for (int i = 0; i < cnt; ++i) {
            int bi = i;
            for (int j = i + 1; j < cnt; ++j)
                if (scores[j] > scores[bi]) bi = j;
            if (bi != i) {
                std::swap(moves[i], moves[bi]);
                std::swap(scores[i], scores[bi]);
            }

            uint16_t m = moves[i];
            bool is_cap = (board_[move_to(m)] != 0);

            int8_t cap = do_move_raw(m);
            if (is_in_check(us)) {
                undo_move_raw(m, cap);
                continue;
            }
            ++legal_cnt;
            bool gives_chk = is_in_check(side_);
            rep_stack_.push_back(hash_);

            // Futility pruning on quiet non-checking late moves near leaves
            if (!is_pv && !in_chk && !is_cap && !gives_chk && depth <= 2 && legal_cnt > 6) {
                int fut = static_eval + (depth == 1 ? 180 : 340);
                if (fut <= alpha) {
                    rep_stack_.pop_back();
                    undo_move_raw(m, cap);
                    continue;
                }
            }

            int sc;
            if (legal_cnt == 1) {
                sc = -negamax(depth - 1, -beta, -alpha, ply + 1, true, m);
            } else {
                int red = 0;
                if (depth >= 3 && legal_cnt >= 4 && !in_chk && !is_cap && !gives_chk) {
                    red = 1;
                    if (depth >= 6 && legal_cnt >= 10) red = 2;
                    if (is_pv) red = std::max(0, red - 1);
                    if (m == killers_[ply][0] || m == killers_[ply][1]) red = std::max(0, red - 1);
                }
                sc = -negamax(depth - 1 - red, -alpha - 1, -alpha, ply + 1, true, m);
                if (!timer_.stopped && red > 0 && sc > alpha) {
                    sc = -negamax(depth - 1, -alpha - 1, -alpha, ply + 1, true, m);
                }
                if (!timer_.stopped && sc > alpha && sc < beta) {
                    sc = -negamax(depth - 1, -beta, -alpha, ply + 1, true, m);
                }
            }

            rep_stack_.pop_back();
            undo_move_raw(m, cap);
            if (timer_.stopped) return 0;

            if (sc > best_score) {
                best_score = sc;
                best_move = m;
                if (sc > alpha) {
                    alpha = sc;
                    if (alpha >= beta) {
                        if (!is_cap) {
                            if (ply < MAX_PLY && killers_[ply][0] != m) {
                                killers_[ply][1] = killers_[ply][0];
                                killers_[ply][0] = m;
                            }
                            if (prev_mv != 0) {
                                countermove_[us][move_from(prev_mv)][move_to(prev_mv)] = m;
                            }
                            int bonus = std::min(depth * depth * 16, 4000);
                            int& h = history_[us][move_from(m)][move_to(m)];
                            h = std::min(h + bonus, 800000);
                        }
                        break;
                    }
                }
            }
        }

        if (legal_cnt == 0) {
            return -MATE + ply;  // Checkmate OR Stalemate (困毙) both lose in Xiangqi!
        }

        int store_sc = best_score;
        if (store_sc > MATE - 200) store_sc += ply;
        else if (store_sc < -MATE + 200) store_sc -= ply;

        uint8_t flag = 1;
        if (best_score <= orig_alpha) flag = 3;
        else if (best_score >= beta) flag = 2;

        if (tte.key != hash_ || tte.gen != tt_gen_ || tte.depth <= depth) {
            tte.key = hash_;
            tte.score = static_cast<int16_t>(store_sc);
            tte.move = best_move;
            tte.depth = static_cast<int8_t>(depth);
            tte.flag = flag;
            tte.gen = tt_gen_;
        }
        return best_score;
    }

    std::vector<uint16_t> extract_pv(uint16_t first_move, int max_len) {
        std::vector<uint16_t> pv;
        std::vector<std::pair<uint16_t, int8_t>> made;
        uint16_t m = first_move;
        for (int i = 0; i < max_len; ++i) {
            if (m == 0 || !is_legal_move(m)) break;
            pv.push_back(m);
            int8_t cap = do_move_raw(m);
            made.push_back({m, cap});
            const TTEntry& e = tt_[hash_ & (TT_SIZE - 1)];
            if (e.key == hash_ && e.flag != 0) m = e.move;
            else break;
        }
        for (int i = static_cast<int>(made.size()) - 1; i >= 0; --i) {
            undo_move_raw(made[i].first, made[i].second);
        }
        return pv;
    }

    std::vector<std::string> format_pv_cn(const std::vector<uint16_t>& pv) {
        std::vector<std::string> out;
        std::vector<std::pair<uint16_t, int8_t>> made;
        for (uint16_t m : pv) {
            if (m == 0 || !is_legal_move(m)) break;
            out.push_back(format_cn_move(m));
            int8_t cap = do_move_raw(m);
            made.push_back({m, cap});
        }
        for (int i = static_cast<int>(made.size()) - 1; i >= 0; --i) {
            undo_move_raw(made[i].first, made[i].second);
        }
        return out;
    }

    // Add an opening line AND its exact horizontal mirror image to the Zobrist book
    void add_book_line(const std::vector<std::string>& uci_line) {
        for (int mirror = 0; mirror < 2; ++mirror) {
            load_fen(START_FEN);
            for (const auto& u : uci_line) {
                uint16_t m = uci_to_move(u);
                if (m == 0) break;
                if (mirror) {
                    m = encode_move(mirror_sq_h(move_from(m)), mirror_sq_h(move_to(m)));
                }
                if (!is_legal_move(m)) break;
                auto& vec = book_[hash_];
                if (std::find(vec.begin(), vec.end(), m) == vec.end()) {
                    vec.push_back(m);
                }
                do_move_raw(m);
            }
        }
    }

    void build_opening_book() {
        // Note UCCI coords: a0=(9,0) Red bottom-left, i0=(9,8) Red bottom-right
        // Red Cannons start at b2 (炮八) and h2 (炮二); Black Cannons at b7 (炮2) and h7 (炮8)
        // Red Horses at b0 (马八), h0 (马二); Black Horses at b9 (马2), h9 (马8)
        // Red Rooks at a0 (车九), i0 (车一); Black Rooks at a9 (车1), i9 (车9)
        // Red Pawns at a3,c3,e3,g3,i3; Black Pawns at a6,c6,e6,g6,i6

        // 1. 中炮过河车对屏风马 (Central Cannon vs Screen Horses - classical mainline)
        add_book_line({"h2e2", "h9g7", "h0g2", "i9h9", "i0h0", "b9c7", "g3g4", "g6g5", "h0h6", "h7i7", "b0c2"});
        // 2. 中炮对屏风马平炮兑车
        add_book_line({"h2e2", "h9g7", "h0g2", "g6g5", "i0h0", "i9h9", "b0c2", "b9c7", "g3g4", "h7i7"});
        // 3. 中炮对屏风马进3卒 (挺3卒)
        add_book_line({"h2e2", "h9g7", "h0g2", "c6c5", "i0h0", "b9c7", "b0c2", "i9h9", "c3c4", "a9b9"});
        // 4. 中炮对屏风马左马盘河 / 双炮过河
        add_book_line({"h2e2", "b9c7", "h0g2", "a9b9", "i0h0", "h9g7", "c3c4", "c6c5", "b0c2", "i9h9"});
        // 5. 中炮对顺炮直车对横车
        add_book_line({"h2e2", "h7e7", "h0g2", "h9g7", "i0h0", "i9i8", "b0c2", "i8d8", "g3g4", "b9a7"});
        // 6. 中炮对顺炮横车对直车
        add_book_line({"h2e2", "h7e7", "h0g2", "h9g7", "i0h0", "i9h9", "h0h6", "b9c7", "b0c2", "h9h5"});
        // 7. 中炮对列炮
        add_book_line({"h2e2", "b7e7", "h0g2", "h9g7", "i0h0", "b9c7", "b0c2", "a9b9", "g3g4", "i9h9"});
        // 8. 中炮对反宫马
        add_book_line({"h2e2", "b9c7", "h0g2", "h7f7", "i0h0", "h9g7", "g3g4", "g6g5", "b0c2", "i9h9"});
        // 9. 中炮对单提马
        add_book_line({"h2e2", "b9a7", "h0g2", "h9g7", "i0h0", "c6c5", "b0c2", "i9h9"});
        // 10. 中炮对飞象/士角炮
        add_book_line({"h2e2", "c9e7", "h0g2", "h9g7", "i0h0", "b9c7", "b0c2"});
        add_book_line({"h2e2", "b7d7", "h0g2", "h9g7", "i0h0", "b9c7", "b0c2"});

        // 11. 仙人指路对卒底炮 (Pawn opening vs Cannon behind pawn)
        add_book_line({"c3c4", "b7c7", "b2e2", "h9g7", "b0c2", "i9h9", "h0g2", "b9d8"});
        add_book_line({"g3g4", "h7g7", "h2e2", "b9c7", "h0g2", "a9b9", "b0c2", "h9f8"});
        // 12. 飞相局对过宫炮 / 左中炮
        add_book_line({"c0e2", "b7f7", "b0c2", "h9g7", "a0b0", "i9h9", "h0i2"});
        add_book_line({"g0e2", "h7d7", "h0g2", "b9c7", "i0h0", "a9b9", "b0a2"});
        add_book_line({"c0e2", "h7e7", "h0g2", "h9g7", "i0h0", "i9h9", "b0c2"});
        // 13. 起马局对挺卒
        add_book_line({"h0g2", "g6g5", "b2e2", "h9g7", "b0c2", "b9c7", "i0h0"});
        add_book_line({"b0c2", "c6c5", "h2e2", "b9c7", "h0g2", "h9g7", "a0b0"});
        // 14. 过宫炮
        add_book_line({"h2d2", "h9g7", "h0g2", "i9h9", "i0h0", "g6g5", "b0c2"});
        // 15. 士角炮
        add_book_line({"h2f2", "h9g7", "h0g2", "g6g5", "i0h0", "b9c7", "b0c2"});
    }

    std::array<int8_t, SQ_CNT> board_{};
    int king_sq_[2]{-1, -1};
    int side_ = RED;
    uint64_t hash_ = 0;
    std::vector<uint64_t> rep_stack_;

    uint64_t zob_[2][8][SQ_CNT]{};
    uint64_t zob_side_ = 0;

    std::vector<TTEntry> tt_;
    uint8_t tt_gen_ = 0;
    uint16_t killers_[MAX_PLY][2]{};
    uint16_t countermove_[2][SQ_CNT][SQ_CNT]{};
    int history_[2][SQ_CNT][SQ_CNT]{};

    std::unordered_map<uint64_t, std::vector<uint16_t>> book_;

    engine_common::Timer timer_;
    uint64_t nodes_ = 0;
};

}  // namespace xiangqi
