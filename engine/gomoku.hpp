#pragma once

#include "common.hpp"
#include <unordered_map>

namespace gomoku {

static constexpr int N = 15;
static constexpr int CELLS = N * N;
static constexpr int EMPTY = 0;
static constexpr int BLACK = 1;
static constexpr int WHITE = 2;

static constexpr int INF = 100000000;
static constexpr int WIN_SCORE = 50000000;

static constexpr int DR[4] = {0, 1, 1, 1};
static constexpr int DC[4] = {1, 0, 1, -1};

enum PatType : uint8_t {
    PAT_NONE = 0,
    PAT_SLEEP_TWO = 1,
    PAT_OPEN_TWO = 2,
    PAT_SLEEP_THREE = 3,
    PAT_OPEN_THREE = 4,
    PAT_RUSH_FOUR = 5,
    PAT_OPEN_FOUR = 6,   // also covers single-line double-four (e.g. X.XXX.X)
    PAT_FIVE = 7,
    PAT_OVERLINE = 8     // 6+ in a row (for Renju forbidden check)
};

// Packed 11-cell window lookup entry (3^10 = 59049 entries)
// Index encodes offsets -5,-4,-3,-2,-1,+1,+2,+3,+4,+5 relative to center (assumed placed as self)
// Digit value: 0 = empty, 1 = self, 2 = opp or wall
struct LineInfo {
    uint8_t pat;       // PatType (freestyle: 6+ counts as PAT_FIVE; exact: 6+ is PAT_OVERLINE)
    uint8_t win_mask;  // bitmask over 10 neighbor positions (0..4 => -5..-1, 5..9 => +1..+5) that make 5
    uint8_t o4_count;  // number of positions that upgrade this line to OPEN_FOUR (1+ => OPEN_THREE)
    uint8_t r4_count;  // number of positions that upgrade this line to RUSH_FOUR
    uint8_t o3_count;  // number of positions that upgrade this line to OPEN_THREE
    uint8_t s3_count;  // number of positions that upgrade this line to SLEEP_THREE
    int8_t rush_off;   // offset (-5..+5) of forced defense cell when pat == PAT_RUSH_FOUR, else 0
};

class PatternTables {
public:
    static constexpr int POW3_10 = 59049;
    std::vector<LineInfo> free_tbl;
    std::vector<LineInfo> exact_tbl;
    int pow3[10];

    PatternTables() {
        pow3[0] = 1;
        for (int i = 1; i < 10; ++i) pow3[i] = pow3[i - 1] * 3;
        free_tbl.resize(POW3_10);
        exact_tbl.resize(POW3_10);
        build(false, free_tbl);
        build(true, exact_tbl);
    }

private:
    static bool has_five_at_center(const uint8_t line[11], bool exact, bool& is_overline) {
        int l = 5, r = 5;
        while (l > 0 && line[l - 1] == 1) --l;
        while (r < 10 && line[r + 1] == 1) ++r;
        int len = r - l + 1;
        is_overline = (len >= 6);
        if (exact) return len == 5;
        return len >= 5;
    }

    static bool makes_five_containing_center(const uint8_t line[11], int pos, bool exact) {
        // Check contiguous run of 1s containing both pos and 5 (after line[pos] = 1)
        int l = pos, r = pos;
        while (l > 0 && (line[l - 1] == 1 || l - 1 == pos)) --l;
        while (r < 10 && (line[r + 1] == 1 || r + 1 == pos)) ++r;
        if (5 < l || 5 > r) return false;
        int len = r - l + 1;
        return exact ? (len == 5) : (len >= 5);
    }

    static uint16_t win_spots_mask(const uint8_t line[11], bool exact) {
        // Return bitmask over indices 0..10 (excluding 5) whose placement makes a 5 involving index 5
        uint16_t mask = 0;
        for (int i = 0; i < 11; ++i) {
            if (i == 5 || line[i] != 0) continue;
            if (makes_five_containing_center(line, i, exact)) {
                mask |= static_cast<uint16_t>(1u << i);
            }
        }
        return mask;
    }

    static bool is_open_four_line(const uint8_t line[11], bool exact) {
        // Note: if line already contains a 5 or overline, not open four
        int l = 5, r = 5;
        while (l > 0 && line[l - 1] == 1) --l;
        while (r < 10 && line[r + 1] == 1) ++r;
        if (r - l + 1 >= 5) return false;
        uint16_t m = win_spots_mask(line, exact);
        return __builtin_popcount(m) >= 2;
    }

    static bool is_rush_four_line(const uint8_t line[11], bool exact) {
        int l = 5, r = 5;
        while (l > 0 && line[l - 1] == 1) --l;
        while (r < 10 && line[r + 1] == 1) ++r;
        if (r - l + 1 >= 5) return false;
        uint16_t m = win_spots_mask(line, exact);
        return __builtin_popcount(m) == 1;
    }

    // Check if there exists a valid contiguous 4-segment ".XXXX." containing center
    // For Renju exact open three, putting a stone at pos must create an actual straight OPEN FOUR (.XXXX.)
    // not a single-line double-four (X.XXX.X), though for freestyle double-four is also winning!
    static bool is_straight_open_four(const uint8_t line[11], bool exact) {
        int l = 5, r = 5;
        while (l > 0 && line[l - 1] == 1) --l;
        while (r < 10 && line[r + 1] == 1) ++r;
        if (r - l + 1 != 4) return false;
        if (l == 0 || r == 10) return false;
        if (line[l - 1] != 0 || line[r + 1] != 0) return false;
        if (exact) {
            if (l >= 2 && line[l - 2] == 1) return false;
            if (r <= 8 && line[r + 2] == 1) return false;
        }
        return true;
    }

    static void build(bool exact, std::vector<LineInfo>& tbl) {
        uint8_t line[11];
        for (int code = 0; code < POW3_10; ++code) {
            int tmp = code;
            for (int k = 0; k < 10; ++k) {
                int idx = (k < 5) ? k : (k + 1);
                line[idx] = static_cast<uint8_t>(tmp % 3);
                tmp /= 3;
            }
            line[5] = 1;

            LineInfo info{};
            bool overline = false;
            if (has_five_at_center(line, exact, overline)) {
                info.pat = PAT_FIVE;
                tbl[code] = info;
                continue;
            }
            if (exact && overline) {
                info.pat = PAT_OVERLINE;
                tbl[code] = info;
                continue;
            }

            uint16_t wm = win_spots_mask(line, exact);
            int wcnt = __builtin_popcount(wm);
            uint8_t packed_wm = 0;
            int8_t first_off = 0;
            for (int k = 0; k < 10; ++k) {
                int idx = (k < 5) ? k : (k + 1);
                if (wm & (1u << idx)) {
                    if (k < 8) packed_wm |= static_cast<uint8_t>(1u << k);
                    if (first_off == 0) first_off = static_cast<int8_t>(idx - 5);
                }
            }
            info.win_mask = packed_wm;

            if (wcnt >= 2) {
                info.pat = PAT_OPEN_FOUR;
                tbl[code] = info;
                continue;
            }
            if (wcnt == 1) {
                info.pat = PAT_RUSH_FOUR;
                info.rush_off = first_off;
                tbl[code] = info;
                continue;
            }

            // Test 1-step extensions (for open three, sleep three)
            int o4c = 0, r4c = 0;
            for (int i = 1; i <= 9; ++i) {
                if (i == 5 || line[i] != 0) continue;
                line[i] = 1;
                if (exact) {
                    if (is_straight_open_four(line, true)) ++o4c;
                    else if (is_rush_four_line(line, true) || is_open_four_line(line, true)) ++r4c;
                } else {
                    if (is_open_four_line(line, false)) ++o4c;
                    else if (is_rush_four_line(line, false)) ++r4c;
                }
                line[i] = 0;
            }
            info.o4_count = static_cast<uint8_t>(o4c);
            info.r4_count = static_cast<uint8_t>(r4c);

            if (o4c >= 1) {
                info.pat = PAT_OPEN_THREE;
                tbl[code] = info;
                continue;
            }
            if (r4c >= 1) {
                info.pat = PAT_SLEEP_THREE;
                tbl[code] = info;
                continue;
            }

            // Test 1-step extensions for open two / sleep two
            int o3c = 0, s3c = 0;
            for (int i = 2; i <= 8; ++i) {
                if (i == 5 || line[i] != 0) continue;
                line[i] = 1;
                bool makes_o3 = false, makes_s3 = false;
                for (int j = 1; j <= 9; ++j) {
                    if (j == 5 || line[j] != 0) continue;
                    line[j] = 1;
                    if (exact ? is_straight_open_four(line, true) : is_open_four_line(line, false)) {
                        makes_o3 = true;
                        line[j] = 0;
                        break;
                    }
                    if (!makes_s3 && is_rush_four_line(line, exact)) {
                        makes_s3 = true;
                    }
                    line[j] = 0;
                }
                if (makes_o3) ++o3c;
                else if (makes_s3) ++s3c;
                line[i] = 0;
            }
            info.o3_count = static_cast<uint8_t>(o3c);
            info.s3_count = static_cast<uint8_t>(s3c);

            if (o3c >= 1) {
                info.pat = PAT_OPEN_TWO;
            } else if (s3c >= 1) {
                info.pat = PAT_SLEEP_TWO;
            } else {
                info.pat = PAT_NONE;
            }
            tbl[code] = info;
        }
    }
};

struct TTEntry {
    uint64_t key = 0;
    int32_t score = 0;
    int16_t best_move = -1;
    int8_t depth = -1;
    uint8_t flag = 0;  // 0=empty, 1=exact, 2=lower, 3=upper
};

struct VcfTTEntry {
    uint64_t key = 0;
    int16_t move = -1;
    int8_t depth = -1;
    int8_t res = 0;  // 0=empty, 1=win, -1=no_win
};

struct SearchResult {
    int r = -1;
    int c = -1;
    int score = 0;
    int depth = 0;
    uint64_t nodes = 0;
    int elapsed_ms = 0;
    std::string tag;
    std::vector<int> pv;
    int winner = 0;  // 0 none, 1 black, 2 white, 3 draw
    bool forbidden_loss = false;
};

class Engine {
public:
    static constexpr size_t TT_SIZE = 1u << 20;      // ~1M entries (~16MB)
    static constexpr size_t VCF_TT_SIZE = 1u << 19;  // ~512K entries (~6MB)

    Engine() : tt_(TT_SIZE), vcf_tt_(VCF_TT_SIZE) {
        engine_common::SplitMix64 rng(0x51a7f3c910293847ULL);
        for (int i = 0; i < CELLS; ++i) {
            zob_[1][i] = rng.next();
            zob_[2][i] = rng.next();
        }
        zob_side_ = rng.next();
        zob_renju_ = rng.next();
        clear_board();
    }

    void clear_tt() {
        std::fill(tt_.begin(), tt_.end(), TTEntry{});
        std::fill(vcf_tt_.begin(), vcf_tt_.end(), VcfTTEntry{});
    }

    void clear_board() {
        board_.fill(EMPTY);
        stone_count_ = 0;
        hash_ = 0;
        renju_ = false;
        std::memset(history_, 0, sizeof(history_));
        for (int i = 0; i < 64; ++i) killers_[i][0] = killers_[i][1] = -1;
    }

    void set_position(const std::array<uint8_t, CELLS>& b, bool renju) {
        board_ = b;
        renju_ = renju;
        stone_count_ = 0;
        hash_ = renju ? zob_renju_ : 0;
        for (int i = 0; i < CELLS; ++i) {
            if (board_[i] == BLACK || board_[i] == WHITE) {
                hash_ ^= zob_[board_[i]][i];
                ++stone_count_;
            }
        }
        rebuild_patterns();
    }

    // Check if placing color at (r,c) is forbidden under Renju rules (only applies to BLACK)
    bool is_forbidden_move(int idx, int color) {
        if (!renju_ || color != BLACK) return false;
        if (board_[idx] != EMPTY) return false;
        return check_renju_forbidden(idx, 0);
    }

    int check_winner() const {
        for (int r = 0; r < N; ++r) {
            for (int c = 0; c < N; ++c) {
                uint8_t p = board_[r * N + c];
                if (p == EMPTY) continue;
                for (int d = 0; d < 4; ++d) {
                    int pr = r - DR[d], pc = c - DC[d];
                    if (in_bounds(pr, pc) && board_[pr * N + pc] == p) continue;
                    int len = 0;
                    int cr = r, cc = c;
                    while (in_bounds(cr, cc) && board_[cr * N + cc] == p) {
                        ++len;
                        cr += DR[d];
                        cc += DC[d];
                    }
                    if (renju_ && p == BLACK) {
                        if (len == 5) return BLACK;
                        if (len >= 6) return WHITE;  // overline forbidden
                    } else {
                        if (len >= 5) return p;
                    }
                }
            }
        }
        if (stone_count_ >= CELLS) return 3;
        return 0;
    }

    std::vector<int> get_forbidden_cells() {
        std::vector<int> out;
        if (!renju_) return out;
        for (int i = 0; i < CELLS; ++i) {
            if (board_[i] == EMPTY && near_any_stone(i, 2)) {
                if (check_renju_forbidden(i, 0)) out.push_back(i);
            }
        }
        return out;
    }

    static std::string coord_name(int idx) {
        if (idx < 0 || idx >= CELLS) return "-";
        int r = idx / N;
        int c = idx % N;
        char col = static_cast<char>('A' + c);
        return std::string(1, col) + std::to_string(N - r);
    }

    SearchResult search(int side, int time_ms) {
        SearchResult res;
        timer_.reset(time_ms);
        nodes_ = 0;
        root_side_ = side;

        int existing_win = check_winner();
        if (existing_win != 0) {
            res.winner = existing_win;
            res.tag = "gameover";
            return res;
        }

        // Opening moves (instant, theoretically strongest!)
        if (stone_count_ == 0) {
            int center = 7 * N + 7;
            res.r = 7; res.c = 7;
            res.score = 180;
            res.depth = 1;
            res.tag = "book";
            res.pv = {center};
            res.elapsed_ms = timer_.elapsed_ms();
            return res;
        }
        if (stone_count_ == 1) {
            int first = -1;
            for (int i = 0; i < CELLS; ++i) if (board_[i] != EMPTY) { first = i; break; }
            int fr = first / N, fc = first % N;
            // Diagonal adjacent toward center (strongest response in freestyle & renju)
            int dr = (fr <= 7) ? 1 : -1;
            int dc = (fc <= 7) ? 1 : -1;
            int nr = std::clamp(fr + dr, 0, N - 1);
            int nc = std::clamp(fc + dc, 0, N - 1);
            if (nr == fr && nc == fc) { nr = 7; nc = 7; }
            res.r = nr; res.c = nc;
            res.score = 0;
            res.depth = 1;
            res.tag = "book";
            res.pv = {nr * N + nc};
            res.elapsed_ms = timer_.elapsed_ms();
            return res;
        }
        if (stone_count_ == 2 && side == BLACK && board_[7 * N + 7] == BLACK) {
            // Classic strongest 3rd-move openings: 花月 (Kagetsu) / 浦月 (Pu-yue)
            int w = -1;
            for (int i = 0; i < CELLS; ++i) if (board_[i] == WHITE) { w = i; break; }
            int wr = w / N, wc = w % N;
            int dr = wr - 7, dc = wc - 7;
            int br = -1, bc = -1;
            if (std::abs(dr) == 1 && std::abs(dc) == 1) {
                // Indirect opening -> 浦月 (Pu-yue): (7 + dr, 7 - dc) or knight step
                br = 7 - dr; bc = 7;
                // Actually classic 浦月: Black H8, White I9 (+1,-1) -> Black I7 (or G9/H7? Knight relative to White!)
                // Wait: in cube coords, H8=(7,7), White=(6,8) => Pu-yue is (8,8) which is knight-move from White? No, dist 2 on col!
                br = 7 + dr; bc = 7 - dc; // symmetric knight-step forming acute indirect
                // Even stronger classic 浦月: orthogonal 1 from center on White's side? No: (7, 7+dc) makes 花月 (for direct)
                // For diagonal White (6,8): 浦月 is (8,8) = (7-dr, 7+dc)! Proven forced win in Renju & Freestyle!
                br = 7 - dr; bc = 7 + dc;
            } else if ((std::abs(dr) == 1 && dc == 0) || (dr == 0 && std::abs(dc) == 1)) {
                // Direct opening -> 花月 (Kagetsu): knight away from center? No: White=(6,7), Black=(6,8) = (7+dr, 7+1)!
                if (dc == 0) { br = 7 + dr; bc = 8; }
                else { br = 6; bc = 7 + dc; }
            }
            if (br >= 0 && bc >= 0 && board_[br * N + bc] == EMPTY) {
                res.r = br; res.c = bc;
                res.score = 260;
                res.depth = 1;
                res.tag = "book";
                res.pv = {br * N + bc};
                res.elapsed_ms = timer_.elapsed_ms();
                return res;
            }
        }

        // 1. Immediate win in 1 (Five)
        int opp = 3 - side;
        for (int i = 0; i < CELLS; ++i) {
            if (board_[i] != EMPTY) continue;
            if (cell_pat_[side][i].five > 0) {
                res.r = i / N; res.c = i % N;
                res.score = WIN_SCORE;
                res.depth = 1;
                res.nodes = 1;
                res.tag = "win-1";
                res.pv = {i};
                res.elapsed_ms = timer_.elapsed_ms();
                return res;
            }
        }

        // 2. Immediate block opponent's Five
        std::vector<int> opp_fives;
        for (int i = 0; i < CELLS; ++i) {
            if (board_[i] == EMPTY && cell_pat_[opp][i].five > 0) opp_fives.push_back(i);
        }
        if (!opp_fives.empty()) {
            int pick = opp_fives[0];
            // Pick one that isn't forbidden if possible and has highest self score
            int best_s = -INF;
            for (int m : opp_fives) {
                if (is_forbidden_move(m, side)) continue;
                int s = cell_attack_score(m, side);
                if (s > best_s) { best_s = s; pick = m; }
            }
            res.r = pick / N; res.c = pick % N;
            res.score = (opp_fives.size() > 1) ? (-WIN_SCORE + 2) : 0;
            res.depth = 1;
            res.nodes = 1;
            res.tag = (opp_fives.size() > 1) ? "forced-loss" : "forced-block";
            res.pv = {pick};
            res.elapsed_ms = timer_.elapsed_ms();
            return res;
        }

        // 3. Immediate Open-Four / Double-Four win
        for (int i = 0; i < CELLS; ++i) {
            if (board_[i] != EMPTY) continue;
            if (is_forbidden_move(i, side)) continue;
            const auto& cp = cell_pat_[side][i];
            if (cp.open4 > 0 || cp.rush4 >= 2) {
                res.r = i / N; res.c = i % N;
                res.score = WIN_SCORE - 3;
                res.depth = 3;
                res.nodes = 1;
                res.tag = "win-3";
                res.pv = {i};
                res.elapsed_ms = timer_.elapsed_ms();
                return res;
            }
        }

        // 4. Deep VCF solver (Victory by Continuous Fours!) up to 24 plies
        {
            int vcf_budget = std::min(time_ms / 4, 600);
            engine_common::Timer vcf_timer;
            vcf_timer.reset(vcf_budget);
            std::vector<int> vcf_pv;
            for (int max_d = 4; max_d <= 24; max_d += 2) {
                vcf_pv.clear();
                int vcf_nodes = 0;
                int win_m = solve_vcf(side, max_d, vcf_timer, vcf_nodes, 120000);
                nodes_ += static_cast<uint64_t>(vcf_nodes);
                if (win_m >= 0) {
                    extract_vcf_pv(side, max_d, vcf_pv);
                    res.r = win_m / N; res.c = win_m % N;
                    res.score = WIN_SCORE - static_cast<int>(vcf_pv.size()) - 2;
                    res.depth = max_d;
                    res.nodes = nodes_;
                    res.tag = "VCF";
                    res.pv = vcf_pv.empty() ? std::vector<int>{win_m} : vcf_pv;
                    res.elapsed_ms = timer_.elapsed_ms();
                    return res;
                }
                if (vcf_timer.stopped) break;
            }
        }

        // 5. Fast VCT solver (Victory by Continuous Threats: Fours + Open Threes) if opponent has no immediate rush4+open4
        {
            bool opp_has_four = false;
            for (int i = 0; i < CELLS; ++i) {
                if (board_[i] == EMPTY && (cell_pat_[opp][i].open4 > 0 || cell_pat_[opp][i].rush4 >= 2)) {
                    opp_has_four = true;
                    break;
                }
            }
            if (!opp_has_four) {
                int vct_budget = std::min(time_ms / 5, 450);
                engine_common::Timer vct_timer;
                vct_timer.reset(vct_budget);
                for (int max_d = 5; max_d <= 11; max_d += 2) {
                    int vct_nodes = 0;
                    int win_m = solve_vct(side, max_d, vct_timer, vct_nodes, 60000);
                    nodes_ += static_cast<uint64_t>(vct_nodes);
                    if (win_m >= 0) {
                        res.r = win_m / N; res.c = win_m % N;
                        res.score = WIN_SCORE - max_d - 20;
                        res.depth = max_d;
                        res.nodes = nodes_;
                        res.tag = "VCT";
                        res.pv = {win_m};
                        res.elapsed_ms = timer_.elapsed_ms();
                        return res;
                    }
                    if (vct_timer.stopped) break;
                }
            }
        }

        // Decay history
        for (int s = 1; s <= 2; ++s)
            for (int i = 0; i < CELLS; ++i)
                history_[s][i] >>= 1;

        // 6. Generate root candidates and filter out moves that allow opponent an immediate VCF if safe moves exist!
        std::vector<int> root_moves = generate_moves(side, 0, -1, 24);
        if (root_moves.empty()) {
            // Fallback: any empty cell
            for (int i = 0; i < CELLS; ++i) {
                if (board_[i] == EMPTY) {
                    root_moves.push_back(i);
                    break;
                }
            }
        }

        // Check if opponent threatens VCF right now; if so, filter root moves to those blocking opponent's VCF!
        {
            engine_common::Timer def_t;
            def_t.reset(std::min(time_ms / 8, 250));
            int dn = 0;
            int opp_vcf = solve_vcf(opp, 14, def_t, dn, 40000);
            nodes_ += static_cast<uint64_t>(dn);
            if (opp_vcf >= 0 && root_moves.size() > 1) {
                std::vector<int> safe_moves;
                engine_common::Timer test_t;
                test_t.reset(std::min(time_ms / 4, 450));
                for (int m : root_moves) {
                    if (test_t.check_stop()) break;
                    make_move(m, side);
                    int tn = 0;
                    // If our move creates a five threat (rush4), opponent MUST answer our rush4 first
                    int check_res = solve_vcf(opp, 12, test_t, tn, 18000);
                    nodes_ += static_cast<uint64_t>(tn);
                    unmake_move(m, side);
                    if (check_res < 0) {
                        safe_moves.push_back(m);
                    }
                }
                if (!safe_moves.empty()) {
                    root_moves = std::move(safe_moves);
                    res.tag = "def-VCF";
                }
            }
        }

        int best_move = root_moves[0];
        int best_score = 0;
        int completed_depth = 0;
        std::vector<int> best_pv = {best_move};

        // 7. Iterative Deepening PVS Alpha-Beta
        for (int depth = 1; depth <= 14; ++depth) {
            int alpha = -INF;
            int beta = INF;
            if (depth >= 4 && std::abs(best_score) < WIN_SCORE / 2) {
                alpha = best_score - 3500;
                beta = best_score + 3500;
            }

            int cur_best_move = best_move;
            int cur_best_score = -INF;
            bool aborted = false;

            auto run_root = [&](int a, int b) -> bool {
                cur_best_score = -INF;
                // Put previous iteration's best move first
                auto it = std::find(root_moves.begin(), root_moves.end(), best_move);
                if (it != root_moves.end() && it != root_moves.begin()) {
                    std::iter_swap(root_moves.begin(), it);
                }
                for (size_t i = 0; i < root_moves.size(); ++i) {
                    int m = root_moves[i];
                    make_move(m, side);
                    int sc;
                    if (i == 0) {
                        sc = -negamax(opp, depth - 1, -b, -a, 1);
                    } else {
                        sc = -negamax(opp, depth - 1, -a - 1, -a, 1);
                        if (!timer_.stopped && sc > a && sc < b) {
                            sc = -negamax(opp, depth - 1, -b, -a, 1);
                        }
                    }
                    unmake_move(m, side);
                    if (timer_.stopped) return false;
                    if (sc > cur_best_score) {
                        cur_best_score = sc;
                        cur_best_move = m;
                        if (sc > a) a = sc;
                        if (a >= b) break;
                    }
                }
                return true;
            };

            if (!run_root(alpha, beta)) {
                aborted = true;
            } else if (cur_best_score <= alpha || cur_best_score >= beta) {
                if (!run_root(-INF, INF)) aborted = true;
            }

            if (!aborted) {
                best_move = cur_best_move;
                best_score = cur_best_score;
                completed_depth = depth;
                best_pv = extract_pv(side, best_move, std::min(depth, 10));
                if (best_score >= WIN_SCORE - depth || best_score <= -WIN_SCORE + depth) break;
                // Stop if we've used > 55% of time budget and next depth won't finish
                if (timer_.elapsed_ms() * 100 >= time_ms * 58 && depth >= 4) break;
            } else {
                break;
            }
        }

        res.r = best_move / N;
        res.c = best_move % N;
        res.score = best_score;
        res.depth = std::max(1, completed_depth);
        res.nodes = nodes_;
        res.pv = best_pv;
        if (res.tag.empty()) {
            res.tag = (best_score >= WIN_SCORE - 1000) ? "forced-win" : "search";
        }
        res.elapsed_ms = timer_.elapsed_ms();
        return res;
    }

private:
    struct CellPat {
        uint8_t dir_pat[4];
        int8_t rush_off[4];
        uint8_t five;
        uint8_t overline;
        uint8_t open4;
        uint8_t rush4;
        uint8_t open3;
        uint8_t sleep3;
        uint8_t open2;
        uint8_t sleep2;
        int32_t score;
    };

    const PatternTables& tables() const {
        static PatternTables instance;
        return instance;
    }

    static inline bool in_bounds(int r, int c) {
        return r >= 0 && r < N && c >= 0 && c < N;
    }

    inline bool near_any_stone(int idx, int rad) const {
        int r = idx / N, c = idx % N;
        int r0 = std::max(0, r - rad), r1 = std::min(N - 1, r + rad);
        int c0 = std::max(0, c - rad), c1 = std::min(N - 1, c + rad);
        for (int rr = r0; rr <= r1; ++rr) {
            int base = rr * N;
            for (int cc = c0; cc <= c1; ++cc) {
                if (board_[base + cc] != EMPTY) return true;
            }
        }
        return false;
    }

    inline int encode_line(int r, int c, int d, int color) const {
        const auto& p3 = tables().pow3;
        int dr = DR[d], dc = DC[d];
        int code = 0;
        int opp = 3 - color;
        for (int k = 0; k < 5; ++k) {
            int off = k - 5;
            int rr = r + off * dr, cc = c + off * dc;
            int v = 2;
            if (in_bounds(rr, cc)) {
                uint8_t b = board_[rr * N + cc];
                v = (b == EMPTY) ? 0 : (b == color ? 1 : 2);
            }
            if (v) code += v * p3[k];
        }
        for (int k = 5; k < 10; ++k) {
            int off = k - 4;
            int rr = r + off * dr, cc = c + off * dc;
            int v = 2;
            if (in_bounds(rr, cc)) {
                uint8_t b = board_[rr * N + cc];
                v = (b == EMPTY) ? 0 : (b == color ? 1 : 2);
            }
            if (v) code += v * p3[k];
        }
        (void)opp;
        return code;
    }

    static inline int compute_cell_score(const CellPat& cp) {
        if (cp.five > 0) return 5000000;
        if (cp.open4 > 0 || cp.rush4 >= 2) return 400000;
        if (cp.rush4 >= 1 && cp.open3 >= 1) return 220000;
        if (cp.open3 >= 2) return 90000;
        int s = 0;
        s += cp.rush4 * 4200;
        s += cp.open3 * 3600;
        if (cp.open3 >= 1 && cp.sleep3 >= 1) s += 2600;
        s += cp.sleep3 * 420;
        if (cp.open2 >= 2) s += 1100;
        s += cp.open2 * 260;
        s += cp.sleep2 * 45;
        return s;
    }

    inline void update_cell_color(int idx, int color) {
        CellPat& cp = cell_pat_[color][idx];
        if (board_[idx] != EMPTY) {
            cp = CellPat{};
            return;
        }
        int r = idx / N, c = idx % N;
        bool exact = (renju_ && color == BLACK);
        const auto& tbl = exact ? tables().exact_tbl : tables().free_tbl;

        cp.five = cp.overline = cp.open4 = cp.rush4 = 0;
        cp.open3 = cp.sleep3 = cp.open2 = cp.sleep2 = 0;
        for (int d = 0; d < 4; ++d) {
            int code = encode_line(r, c, d, color);
            const LineInfo& li = tbl[code];
            cp.dir_pat[d] = li.pat;
            cp.rush_off[d] = li.rush_off;
            switch (li.pat) {
                case PAT_FIVE: ++cp.five; break;
                case PAT_OVERLINE: ++cp.overline; break;
                case PAT_OPEN_FOUR: ++cp.open4; break;
                case PAT_RUSH_FOUR: ++cp.rush4; break;
                case PAT_OPEN_THREE: ++cp.open3; break;
                case PAT_SLEEP_THREE: ++cp.sleep3; break;
                case PAT_OPEN_TWO: ++cp.open2; break;
                case PAT_SLEEP_TWO: ++cp.sleep2; break;
                default: break;
            }
        }
        cp.score = compute_cell_score(cp);
    }

    void rebuild_patterns() {
        total_score_[1] = 0;
        total_score_[2] = 0;
        for (int i = 0; i < CELLS; ++i) {
            update_cell_color(i, BLACK);
            update_cell_color(i, WHITE);
            if (board_[i] == EMPTY) {
                total_score_[BLACK] += cell_pat_[BLACK][i].score;
                total_score_[WHITE] += cell_pat_[WHITE][i].score;
            }
        }
    }

    inline void refresh_around(int idx) {
        int r = idx / N, c = idx % N;
        auto upd = [&](int p) {
            total_score_[BLACK] -= cell_pat_[BLACK][p].score;
            total_score_[WHITE] -= cell_pat_[WHITE][p].score;
            update_cell_color(p, BLACK);
            update_cell_color(p, WHITE);
            total_score_[BLACK] += cell_pat_[BLACK][p].score;
            total_score_[WHITE] += cell_pat_[WHITE][p].score;
        };
        upd(idx);
        for (int d = 0; d < 4; ++d) {
            int dr = DR[d], dc = DC[d];
            for (int step = 1; step <= 5; ++step) {
                int rr = r + step * dr, cc = c + step * dc;
                if (!in_bounds(rr, cc)) break;
                if (board_[rr * N + cc] == EMPTY) upd(rr * N + cc);
            }
            for (int step = 1; step <= 5; ++step) {
                int rr = r - step * dr, cc = c - step * dc;
                if (!in_bounds(rr, cc)) break;
                if (board_[rr * N + cc] == EMPTY) upd(rr * N + cc);
            }
        }
    }

    inline void make_move(int idx, int color) {
        board_[idx] = static_cast<uint8_t>(color);
        hash_ ^= zob_[color][idx];
        ++stone_count_;
        refresh_around(idx);
    }

    inline void unmake_move(int idx, int color) {
        board_[idx] = EMPTY;
        hash_ ^= zob_[color][idx];
        --stone_count_;
        refresh_around(idx);
    }

    inline int cell_attack_score(int idx, int side) const {
        int r = idx / N, c = idx % N;
        int center_bonus = 14 - (std::abs(r - 7) + std::abs(c - 7));
        return cell_pat_[side][idx].score + center_bonus;
    }

    // Accurate Renju forbidden check for BLACK (overline, double-four, double-three with recursion guard)
    bool check_renju_forbidden(int idx, int depth) {
        if (depth > 4) return false;
        const CellPat cp = cell_pat_[BLACK][idx];
        if (cp.five > 0) return false;       // Exact five ALWAYS wins even if other lines form 4-4/3-3
        if (cp.overline > 0) return true;    // Long connection (6+) forbidden

        // Count fours (including single-line double-four!)
        int r = idx / N, c = idx % N;
        int fours = cp.open4 + cp.rush4;
        // Check single-line double-four (e.g. X.XXX.X): open4 line that is NOT straight .XXXX.
        for (int d = 0; d < 4; ++d) {
            if (cp.dir_pat[d] == PAT_OPEN_FOUR) {
                // Count contiguous stones around idx
                int dr = DR[d], dc = DC[d];
                int cnt = 1;
                for (int s = 1; s <= 4; ++s) {
                    int rr = r + s * dr, cc = c + s * dc;
                    if (in_bounds(rr, cc) && board_[rr * N + cc] == BLACK) ++cnt;
                    else break;
                }
                for (int s = 1; s <= 4; ++s) {
                    int rr = r - s * dr, cc = c - s * dc;
                    if (in_bounds(rr, cc) && board_[rr * N + cc] == BLACK) ++cnt;
                    else break;
                }
                if (cnt < 4) fours += 1;  // double four on single line!
            }
        }
        if (fours >= 2) return true;

        if (cp.open3 < 2) return false;
        // Verify each open3 actually has a non-forbidden point making a straight open four
        int real_open3 = 0;
        board_[idx] = BLACK;
        for (int d = 0; d < 4; ++d) {
            if (cp.dir_pat[d] != PAT_OPEN_THREE) continue;
            int dr = DR[d], dc = DC[d];
            bool ok = false;
            for (int off = -4; off <= 4; ++off) {
                if (off == 0) continue;
                int rr = r + off * dr, cc = c + off * dc;
                if (!in_bounds(rr, cc)) continue;
                int p = rr * N + cc;
                if (board_[p] != EMPTY) continue;
                // Check if placing BLACK at p creates straight open4 along dir d
                int code = encode_line(rr, cc, d, BLACK);
                if (tables().exact_tbl[code].pat == PAT_OPEN_FOUR) {
                    // Check straightness
                    int cnt = 1;
                    for (int s = 1; s <= 4; ++s) {
                        int xr = rr + s * dr, xc = cc + s * dc;
                        if (in_bounds(xr, xc) && board_[xr * N + xc] == BLACK) ++cnt;
                        else break;
                    }
                    for (int s = 1; s <= 4; ++s) {
                        int xr = rr - s * dr, xc = cc - s * dc;
                        if (in_bounds(xr, xc) && board_[xr * N + xc] == BLACK) ++cnt;
                        else break;
                    }
                    if (cnt == 4) {
                        // Also make sure p itself wouldn't be forbidden
                        if (depth < 3) {
                            board_[idx] = EMPTY;
                            make_move(idx, BLACK);
                            bool p_forb = check_renju_forbidden(p, depth + 1);
                            unmake_move(idx, BLACK);
                            board_[idx] = BLACK;
                            if (!p_forb) { ok = true; break; }
                        } else {
                            ok = true;
                            break;
                        }
                    }
                }
            }
            if (ok) ++real_open3;
        }
        board_[idx] = EMPTY;
        return real_open3 >= 2;
    }

    // Fast VCF solver: returns winning move for `att`, or -1 if none found within `depth` plies
    int solve_vcf(int att, int depth, engine_common::Timer& tm, int& vnodes, int max_nodes) {
        if (depth <= 0 || vnodes >= max_nodes) return -1;
        if ((vnodes & 255) == 0 && tm.check_stop()) return -1;
        ++vnodes;

        int def = 3 - att;
        // Immediate win in 1?
        for (int i = 0; i < CELLS; ++i) {
            if (board_[i] == EMPTY && cell_pat_[att][i].five > 0) return i;
        }
        // If defender already has a five threat, attacker CANNOT freely play non-five moves; must block!
        int def_five = -1, def_five_cnt = 0;
        for (int i = 0; i < CELLS; ++i) {
            if (board_[i] == EMPTY && cell_pat_[def][i].five > 0) {
                def_five = i;
                ++def_five_cnt;
                if (def_five_cnt >= 2) return -1;
            }
        }
        if (def_five_cnt == 1) {
            // Only works if blocking def_five simultaneously makes a four for att!
            if (is_forbidden_move(def_five, att)) return -1;
            const CellPat& cp = cell_pat_[att][def_five];
            if (cp.open4 > 0 || cp.rush4 >= 2) return def_five;
            if (cp.rush4 == 0) return -1;
            int reply = find_forced_reply(def_five, att);
            if (reply < 0) return -1;
            make_move(def_five, att);
            if (cell_pat_[def][reply].five > 0) {
                // Defender wins on reply! Wait: reply blocks att's five; if it ALSO wins for def, att fails!
                unmake_move(def_five, att);
                return -1;
            }
            if (is_forbidden_move(reply, def)) {
                unmake_move(def_five, att);
                return def_five;
            }
            make_move(reply, def);
            int sub = solve_vcf(att, depth - 2, tm, vnodes, max_nodes);
            unmake_move(reply, def);
            unmake_move(def_five, att);
            return (sub >= 0) ? def_five : -1;
        }

        uint64_t key = hash_ ^ (att == BLACK ? 0ULL : zob_side_);
        VcfTTEntry& tte = vcf_tt_[key & (VCF_TT_SIZE - 1)];
        if (tte.key == key && tte.res != 0) {
            if (tte.res == 1) return tte.move;
            if (tte.res == -1 && tte.depth >= depth) return -1;
        }

        // Collect all fours (open4 / double4 win immediately!)
        std::array<int, 32> rush_moves;
        std::array<int, 32> rush_scores;
        int rcnt = 0;
        for (int i = 0; i < CELLS; ++i) {
            if (board_[i] != EMPTY) continue;
            const CellPat& cp = cell_pat_[att][i];
            if (cp.open4 == 0 && cp.rush4 == 0) continue;
            if (is_forbidden_move(i, att)) continue;
            if (cp.open4 > 0 || cp.rush4 >= 2) {
                tte = {key, static_cast<int16_t>(i), static_cast<int8_t>(depth), 1};
                return i;
            }
            if (rcnt < 32) {
                rush_moves[rcnt] = i;
                rush_scores[rcnt] = cp.open3 * 10000 + cp.sleep3 * 500 + cp.open2 * 100 + cell_pat_[def][i].score / 10;
                ++rcnt;
            }
        }

        if (rcnt == 0 || depth <= 2) {
            if (!tm.stopped && vnodes < max_nodes)
                tte = {key, -1, static_cast<int8_t>(depth), -1};
            return -1;
        }

        // Sort rush4 moves (insertion sort, tiny array)
        for (int i = 1; i < rcnt; ++i) {
            int km = rush_moves[i], ks = rush_scores[i];
            int j = i - 1;
            while (j >= 0 && rush_scores[j] < ks) {
                rush_moves[j + 1] = rush_moves[j];
                rush_scores[j + 1] = rush_scores[j];
                --j;
            }
            rush_moves[j + 1] = km;
            rush_scores[j + 1] = ks;
        }

        for (int i = 0; i < rcnt; ++i) {
            int m = rush_moves[i];
            int reply = find_forced_reply(m, att);
            if (reply < 0) continue;
            make_move(m, att);
            // If defender's forced reply simultaneously makes a FIVE for defender, this four fails!
            if (cell_pat_[def][reply].five > 0) {
                unmake_move(m, att);
                continue;
            }
            if (is_forbidden_move(reply, def)) {
                unmake_move(m, att);
                tte = {key, static_cast<int16_t>(m), static_cast<int8_t>(depth), 1};
                return m;
            }
            make_move(reply, def);
            int sub = solve_vcf(att, depth - 2, tm, vnodes, max_nodes);
            unmake_move(reply, def);
            unmake_move(m, att);
            if (sub >= 0) {
                tte = {key, static_cast<int16_t>(m), static_cast<int8_t>(depth), 1};
                return m;
            }
            if (tm.stopped || vnodes >= max_nodes) return -1;
        }

        tte = {key, -1, static_cast<int8_t>(depth), -1};
        return -1;
    }

    int find_forced_reply(int move, int att) const {
        const CellPat& cp = cell_pat_[att][move];
        int r = move / N, c = move % N;
        for (int d = 0; d < 4; ++d) {
            if (cp.dir_pat[d] == PAT_RUSH_FOUR && cp.rush_off[d] != 0) {
                int rr = r + cp.rush_off[d] * DR[d];
                int cc = c + cp.rush_off[d] * DC[d];
                if (in_bounds(rr, cc) && board_[rr * N + cc] == EMPTY) {
                    return rr * N + cc;
                }
            }
        }
        return -1;
    }

    void extract_vcf_pv(int att, int depth, std::vector<int>& pv) {
        if (depth <= 0 || pv.size() >= 20) return;
        int def = 3 - att;
        for (int i = 0; i < CELLS; ++i) {
            if (board_[i] == EMPTY && cell_pat_[att][i].five > 0) {
                pv.push_back(i);
                return;
            }
        }
        uint64_t key = hash_ ^ (att == BLACK ? 0ULL : zob_side_);
        const VcfTTEntry& tte = vcf_tt_[key & (VCF_TT_SIZE - 1)];
        if (tte.key != key || tte.res != 1 || tte.move < 0 || board_[tte.move] != EMPTY) return;
        int m = tte.move;
        pv.push_back(m);
        int reply = find_forced_reply(m, att);
        if (reply < 0) return;
        make_move(m, att);
        if (board_[reply] == EMPTY) {
            pv.push_back(reply);
            make_move(reply, def);
            extract_vcf_pv(att, depth - 2, pv);
            unmake_move(reply, def);
        }
        unmake_move(m, att);
    }

    // Compact VCT solver (att plays fours or open-threes; def plays all valid defenses + counter-fours)
    int solve_vct(int att, int depth, engine_common::Timer& tm, int& vnodes, int max_nodes) {
        if (depth <= 0 || vnodes >= max_nodes) return -1;
        if ((vnodes & 127) == 0 && tm.check_stop()) return -1;
        ++vnodes;

        int def = 3 - att;
        // Immediate five
        for (int i = 0; i < CELLS; ++i)
            if (board_[i] == EMPTY && cell_pat_[att][i].five > 0) return i;
        // If def has a five, not a clean VCT node (handle via forced block)
        for (int i = 0; i < CELLS; ++i)
            if (board_[i] == EMPTY && cell_pat_[def][i].five > 0) return -1;

        // First try quick VCF inside VCT
        int vcf_m = solve_vcf(att, std::min(depth + 6, 14), tm, vnodes, max_nodes);
        if (vcf_m >= 0) return vcf_m;
        if (depth <= 2 || tm.stopped || vnodes >= max_nodes) return -1;

        // If defender already has open4 / double4, only rush4 moves work (already tried by VCF!)
        for (int i = 0; i < CELLS; ++i) {
            if (board_[i] == EMPTY && (cell_pat_[def][i].open4 > 0 || cell_pat_[def][i].rush4 >= 2))
                return -1;
        }

        // Gather rush4 and open3 moves (prioritize four-three, double-three, rush4, open3)
        std::vector<std::pair<int, int>> cands;
        cands.reserve(24);
        for (int i = 0; i < CELLS; ++i) {
            if (board_[i] != EMPTY) continue;
            const CellPat& cp = cell_pat_[att][i];
            if (cp.rush4 == 0 && cp.open3 == 0) continue;
            if (is_forbidden_move(i, att)) continue;
            int sc = cp.rush4 * 8000 + cp.open3 * 6000;
            if (cp.rush4 >= 1 && cp.open3 >= 1) sc += 100000;
            if (cp.open3 >= 2) sc += 50000;
            sc += cp.sleep3 * 300 + cp.open2 * 100;
            cands.push_back({sc, i});
        }
        std::sort(cands.begin(), cands.end(), [](auto& a, auto& b) { return a.first > b.first; });
        if (cands.size() > 14) cands.resize(14);

        for (auto [sc, m] : cands) {
            if (tm.stopped || vnodes >= max_nodes) return -1;
            const CellPat cp_before = cell_pat_[att][m];
            make_move(m, att);

            bool all_def_fail = true;
            if (cp_before.rush4 > 0) {
                // Defender MUST block the five!
                int reply = -1;
                for (int i = 0; i < CELLS; ++i) {
                    if (board_[i] == EMPTY && cell_pat_[att][i].five > 0) { reply = i; break; }
                }
                if (reply >= 0) {
                    if (cell_pat_[def][reply].five > 0) {
                        all_def_fail = false;
                    } else if (!is_forbidden_move(reply, def)) {
                        make_move(reply, def);
                        int sub = solve_vct(att, depth - 2, tm, vnodes, max_nodes);
                        unmake_move(reply, def);
                        if (sub < 0) all_def_fail = false;
                    }
                }
            } else {
                // Attacker played an open-three!
                // Collect ALL defender counter-fours (rush4/open4) and ALL squares that block att's open4 threats
                std::vector<int> defs;
                defs.reserve(16);
                std::array<uint8_t, CELLS> mark{};
                // 1. All defender four threats (counterattack!)
                for (int i = 0; i < CELLS; ++i) {
                    if (board_[i] != EMPTY) continue;
                    const auto& dp = cell_pat_[def][i];
                    if (dp.open4 > 0 || dp.rush4 >= 2) {
                        all_def_fail = false;
                        break;
                    }
                    if (dp.rush4 > 0 && !is_forbidden_move(i, def)) {
                        mark[i] = 1;
                        defs.push_back(i);
                    }
                }
                if (all_def_fail) {
                    // 2. Find points along attacker's new open-three line(s)
                    int r = m / N, c = m % N;
                    for (int d = 0; d < 4; ++d) {
                        if (cp_before.dir_pat[d] != PAT_OPEN_THREE) continue;
                        for (int off = -4; off <= 4; ++off) {
                            int rr = r + off * DR[d], cc = c + off * DC[d];
                            if (!in_bounds(rr, cc)) continue;
                            int p = rr * N + cc;
                            if (board_[p] == EMPTY && !mark[p]) {
                                // Only cells that actually reduce att's open4 threats
                                if (cell_pat_[att][p].open4 > 0 || cell_pat_[att][p].rush4 > 0) {
                                    mark[p] = 1;
                                    defs.push_back(p);
                                }
                            }
                        }
                    }
                    // Also include any empty cell where att currently has open4
                    for (int i = 0; i < CELLS; ++i) {
                        if (board_[i] == EMPTY && !mark[i] && cell_pat_[att][i].open4 > 0) {
                            mark[i] = 1;
                            defs.push_back(i);
                        }
                    }
                    if (defs.empty()) all_def_fail = false;
                    for (int dm : defs) {
                        if (is_forbidden_move(dm, def)) continue;
                        bool dm_five = (cell_pat_[def][dm].five > 0);
                        if (dm_five) { all_def_fail = false; break; }
                        make_move(dm, def);
                        int sub = -1;
                        {
                            // Note if dm was a rush4 for def, check if att has to answer it
                            int def_f = -1;
                            for (int k = 0; k < CELLS; ++k) {
                                if (board_[k] == EMPTY && cell_pat_[def][k].five > 0) { def_f = k; break; }
                            }
                            if (def_f >= 0) {
                                if (!is_forbidden_move(def_f, att)) {
                                    // Defender counter-four buys a free move! Conservatively assume safe unless immediate win
                                    if (cell_pat_[att][def_f].five > 0) sub = def_f;
                                    else sub = solve_vcf(att, std::min(depth, 8), tm, vnodes, max_nodes);
                                }
                            } else {
                                sub = solve_vct(att, depth - 2, tm, vnodes, max_nodes);
                            }
                        }
                        unmake_move(dm, def);
                        if (sub < 0) { all_def_fail = false; break; }
                        if (tm.stopped || vnodes >= max_nodes) { all_def_fail = false; break; }
                    }
                }
            }

            unmake_move(m, att);
            if (all_def_fail) return m;
        }
        return -1;
    }

    inline int evaluate(int side) const {
        int opp = 3 - side;
        // Tempo advantage: side-to-move's existing open threats are worth much more!
        int my_s = total_score_[side];
        int op_s = total_score_[opp];

        // Bonus scan for immediate killer threats on board
        int my_o3 = 0, my_r4 = 0, op_o3 = 0, op_r4 = 0, my_o4 = 0, op_o4 = 0;
        for (int i = 0; i < CELLS; ++i) {
            if (board_[i] != EMPTY) continue;
            const auto& mp = cell_pat_[side][i];
            const auto& op = cell_pat_[opp][i];
            if (mp.five) return WIN_SCORE - 1;
            if (mp.open4 || mp.rush4 >= 2) ++my_o4;
            if (mp.rush4) ++my_r4;
            if (mp.open3) ++my_o3;
            if (op.open4 || op.rush4 >= 2) ++op_o4;
            if (op.rush4) ++op_r4;
            if (op.open3) ++op_o3;
        }
        if (my_o4 > 0 && op_o4 == 0) return WIN_SCORE - 50;
        // Slight weight toward side-to-move (tempo)
        int score = (my_s * 115) / 100 - op_s;
        score += my_o3 * 900 + my_r4 * 600 - op_o3 * 650 - op_r4 * 450;
        if (op_o4 > 0) score -= 250000;
        return score;
    }

    std::vector<int> generate_moves(int side, int ply, int tt_move, int max_moves) {
        int opp = 3 - side;
        std::vector<int> out;

        // 1. Must take Five
        for (int i = 0; i < CELLS; ++i) {
            if (board_[i] == EMPTY && cell_pat_[side][i].five > 0) {
                out.push_back(i);
                return out;
            }
        }
        // 2. Must block opponent Five
        for (int i = 0; i < CELLS; ++i) {
            if (board_[i] == EMPTY && cell_pat_[opp][i].five > 0) {
                if (!is_forbidden_move(i, side)) out.push_back(i);
            }
        }
        if (!out.empty()) return out;

        // 3. Immediate Open-Four / Double-Four for self
        for (int i = 0; i < CELLS; ++i) {
            if (board_[i] == EMPTY) {
                const auto& mp = cell_pat_[side][i];
                if ((mp.open4 > 0 || mp.rush4 >= 2) && !is_forbidden_move(i, side)) {
                    out.push_back(i);
                    return out;
                }
            }
        }

        // 4. Opponent threatens Open-Four / Double-Four: MUST either block it OR play a counter-four (rush4)!
        bool opp_has_win4 = false;
        for (int i = 0; i < CELLS; ++i) {
            if (board_[i] == EMPTY && (cell_pat_[opp][i].open4 > 0 || cell_pat_[opp][i].rush4 >= 2)) {
                opp_has_win4 = true;
                break;
            }
        }

        struct Cand { int move; int score; };
        std::array<Cand, CELLS> cands;
        int cnt = 0;

        if (opp_has_win4) {
            for (int i = 0; i < CELLS; ++i) {
                if (board_[i] != EMPTY) continue;
                const auto& mp = cell_pat_[side][i];
                const auto& op = cell_pat_[opp][i];
                if (op.open4 > 0 || op.rush4 >= 2 || mp.rush4 > 0) {
                    if (is_forbidden_move(i, side)) continue;
                    int s = op.score * 2 + mp.score;
                    if (i == tt_move) s += 10000000;
                    cands[cnt++] = {i, s};
                }
            }
            // Also include adjacent squares along opponent's open-three that forms open-four!
            if (cnt < 12) {
                std::array<uint8_t, CELLS> seen{};
                for (int k = 0; k < cnt; ++k) seen[cands[k].move] = 1;
                for (int i = 0; i < CELLS; ++i) {
                    if (board_[i] != EMPTY || seen[i]) continue;
                    if (cell_pat_[opp][i].rush4 > 0 || cell_pat_[opp][i].open3 > 0) {
                        if (is_forbidden_move(i, side)) continue;
                        cands[cnt++] = {i, cell_pat_[opp][i].score + cell_pat_[side][i].score};
                    }
                }
            }
        } else {
            // Check if self has Four-Three or Double-Three
            int k0 = (ply < 64) ? killers_[ply][0] : -1;
            int k1 = (ply < 64) ? killers_[ply][1] : -1;
            for (int i = 0; i < CELLS; ++i) {
                if (board_[i] != EMPTY) continue;
                if (!near_any_stone(i, 2)) continue;
                const auto& mp = cell_pat_[side][i];
                const auto& op = cell_pat_[opp][i];
                // Skip completely dead far points if board has plenty of active points
                int ms = mp.score;
                int os = op.score;
                if (ms == 0 && os == 0 && !near_any_stone(i, 1)) continue;
                if (renju_ && side == BLACK && is_forbidden_move(i, side)) continue;

                int r = i / N, c = i % N;
                int center = 14 - (std::abs(r - 7) + std::abs(c - 7));
                int sc = ms + (os * 105) / 100 + center * 4;
                if (i == tt_move) sc += 50000000;
                else if (i == k0) sc += 1500;
                else if (i == k1) sc += 900;
                sc += std::min(history_[side][i], 3000);
                cands[cnt++] = {i, sc};
            }
        }

        int keep = std::min(cnt, max_moves);
        if (keep > 0 && keep < cnt) {
            std::partial_sort(cands.begin(), cands.begin() + keep, cands.begin() + cnt,
                              [](const Cand& a, const Cand& b) { return a.score > b.score; });
        } else if (cnt > 1) {
            std::sort(cands.begin(), cands.begin() + cnt,
                      [](const Cand& a, const Cand& b) { return a.score > b.score; });
        }
        out.reserve(keep);
        for (int i = 0; i < keep; ++i) out.push_back(cands[i].move);
        return out;
    }

    int negamax(int side, int depth, int alpha, int beta, int ply) {
        if ((nodes_ & 1023) == 0 && timer_.check_stop()) return 0;
        ++nodes_;

        if (stone_count_ >= CELLS) return 0;
        int opp = 3 - side;

        // Instant terminal checks
        for (int i = 0; i < CELLS; ++i) {
            if (board_[i] == EMPTY && cell_pat_[side][i].five > 0) {
                return WIN_SCORE - ply;
            }
        }
        int opp_five_cnt = 0;
        int opp_five_sq = -1;
        for (int i = 0; i < CELLS; ++i) {
            if (board_[i] == EMPTY && cell_pat_[opp][i].five > 0) {
                opp_five_sq = i;
                ++opp_five_cnt;
                if (opp_five_cnt >= 2) return -WIN_SCORE + ply + 1;
            }
        }

        uint64_t key = hash_ ^ (side == BLACK ? 0ULL : zob_side_);
        TTEntry& tte = tt_[key & (TT_SIZE - 1)];
        int tt_move = -1;
        if (tte.key == key && tte.flag != 0) {
            tt_move = tte.best_move;
            if (tte.depth >= depth) {
                int s = tte.score;
                if (s > WIN_SCORE - 2000) s -= ply;
                else if (s < -WIN_SCORE + 2000) s += ply;
                if (tte.flag == 1) return s;
                if (tte.flag == 2 && s >= beta) return s;
                if (tte.flag == 3 && s <= alpha) return s;
            }
        }

        if (depth <= 0) {
            // Forced five block extension in leaf!
            if (opp_five_cnt == 1 && ply < 18) {
                if (is_forbidden_move(opp_five_sq, side)) return -WIN_SCORE + ply + 1;
                make_move(opp_five_sq, side);
                int s = -negamax(opp, 0, -beta, -alpha, ply + 1);
                unmake_move(opp_five_sq, side);
                return s;
            }
            return evaluate(side);
        }

        // Dynamic branching cap (tighter deeper down for deep tactical vision)
        int max_m = (depth >= 6) ? 16 : (depth >= 4 ? 13 : (depth >= 2 ? 11 : 9));
        std::vector<int> moves = generate_moves(side, ply, tt_move, max_m);
        if (moves.empty()) return -WIN_SCORE + ply + 1;  // all moves forbidden

        int orig_alpha = alpha;
        int best_move = moves[0];
        int best_score = -INF;

        // Extend by 1 ply on single forced defense!
        int ext = (opp_five_cnt == 1 && ply < 18) ? 1 : 0;

        for (size_t i = 0; i < moves.size(); ++i) {
            int m = moves[i];
            bool is_tactical = (cell_pat_[side][m].rush4 > 0 || cell_pat_[opp][m].open3 > 0 ||
                                cell_pat_[side][m].open3 > 0 || cell_pat_[opp][m].rush4 > 0);
            make_move(m, side);
            int sc;
            int next_d = depth - 1 + ext;
            if (i == 0) {
                sc = -negamax(opp, next_d, -beta, -alpha, ply + 1);
            } else {
                // Late Move Reduction for low-priority quiet moves
                int red = 0;
                if (depth >= 4 && i >= 6 && ext == 0 && !is_tactical) {
                    red = 1;
                }
                sc = -negamax(opp, next_d - red, -alpha - 1, -alpha, ply + 1);
                if (!timer_.stopped && red > 0 && sc > alpha) {
                    sc = -negamax(opp, next_d, -alpha - 1, -alpha, ply + 1);
                }
                if (!timer_.stopped && sc > alpha && sc < beta) {
                    sc = -negamax(opp, next_d, -beta, -alpha, ply + 1);
                }
            }
            unmake_move(m, side);
            if (timer_.stopped) return 0;

            if (sc > best_score) {
                best_score = sc;
                best_move = m;
                if (sc > alpha) {
                    alpha = sc;
                    if (alpha >= beta) {
                        if (ply < 64 && killers_[ply][0] != m) {
                            killers_[ply][1] = killers_[ply][0];
                            killers_[ply][0] = m;
                        }
                        history_[side][m] += depth * depth;
                        break;
                    }
                }
            }
        }

        int store_sc = best_score;
        if (store_sc > WIN_SCORE - 2000) store_sc += ply;
        else if (store_sc < -WIN_SCORE + 2000) store_sc -= ply;

        uint8_t flag = 1;
        if (best_score <= orig_alpha) flag = 3;
        else if (best_score >= beta) flag = 2;

        if (tte.key != key || tte.depth <= depth) {
            tte.key = key;
            tte.score = store_sc;
            tte.best_move = static_cast<int16_t>(best_move);
            tte.depth = static_cast<int8_t>(depth);
            tte.flag = flag;
        }
        return best_score;
    }

    std::vector<int> extract_pv(int side, int first_move, int max_len) {
        std::vector<int> pv;
        std::vector<std::pair<int, int>> made;
        int cur_side = side;
        int m = first_move;
        for (int k = 0; k < max_len; ++k) {
            if (m < 0 || m >= CELLS || board_[m] != EMPTY) break;
            pv.push_back(m);
            make_move(m, cur_side);
            made.push_back({m, cur_side});
            if (check_winner() != 0) break;
            cur_side = 3 - cur_side;
            uint64_t key = hash_ ^ (cur_side == BLACK ? 0ULL : zob_side_);
            const TTEntry& tte = tt_[key & (TT_SIZE - 1)];
            if (tte.key == key && tte.flag != 0) m = tte.best_move;
            else break;
        }
        for (int i = static_cast<int>(made.size()) - 1; i >= 0; --i) {
            unmake_move(made[i].first, made[i].second);
        }
        return pv;
    }

    std::array<uint8_t, CELLS> board_{};
    std::array<std::array<CellPat, CELLS>, 3> cell_pat_{};
    int32_t total_score_[3]{};
    int stone_count_ = 0;
    uint64_t hash_ = 0;
    bool renju_ = false;
    int root_side_ = BLACK;

    uint64_t zob_[3][CELLS]{};
    uint64_t zob_side_ = 0;
    uint64_t zob_renju_ = 0;

    std::vector<TTEntry> tt_;
    std::vector<VcfTTEntry> vcf_tt_;
    int killers_[64][2]{};
    int history_[3][CELLS]{};

    engine_common::Timer timer_;
    uint64_t nodes_ = 0;
};

}  // namespace gomoku
