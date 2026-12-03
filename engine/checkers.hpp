#pragma once

#include "common.hpp"
#include <queue>

namespace checkers {

// Exact 121-hole Chinese Checkers 6-pointed star using axial/cube coordinates (q, r, s=-q-r)
// Valid hole iff at least two of |q|, |r|, |s| <= 4 AND the third <= 8.
// RED (player 1): starts at bottom triangle (r >= 5, 10 holes), targets top triangle (r <= -5, 10 holes)
// BLUE (player 2): starts at top triangle (r <= -5, 10 holes), targets bottom triangle (r >= 5, 10 holes)

static constexpr int HOLES = 121;
static constexpr int EMPTY = 0;
static constexpr int RED = 1;
static constexpr int BLUE = 2;
static constexpr int INF = 10000000;
static constexpr int WIN_SCORE = 5000000;

static constexpr int DQ[6] = {1, -1, 0, 0, 1, -1};
static constexpr int DR[6] = {0, 0, 1, -1, -1, 1};

struct HoleCoord {
    int q;
    int r;
    int s;
    double x;  // q + r * 0.5 (symmetric around 0!)
};

class StarBoardMeta {
public:
    std::array<HoleCoord, HOLES> coords{};
    std::array<std::array<int8_t, 6>, HOLES> adj{};
    int8_t grid[17][17]{};  // indexed by [q+8][r+8]
    std::vector<int> red_home;   // r >= 5 (10 holes)
    std::vector<int> blue_home;  // r <= -5 (10 holes)
    std::array<bool, HOLES> is_red_goal{};   // r <= -5
    std::array<bool, HOLES> is_blue_goal{};  // r >= 5

    StarBoardMeta() {
        std::memset(grid, -1, sizeof(grid));
        int idx = 0;
        for (int r = -8; r <= 8; ++r) {
            for (int q = -8; q <= 8; ++q) {
                int s = -q - r;
                int aq = std::abs(q), ar = std::abs(r), as = std::abs(s);
                int small = (aq <= 4) + (ar <= 4) + (as <= 4);
                int big = std::max({aq, ar, as});
                if (small >= 2 && big <= 8) {
                    coords[idx] = {q, r, s, q + r * 0.5};
                    grid[q + 8][r + 8] = static_cast<int8_t>(idx);
                    if (r >= 5) {
                        red_home.push_back(idx);
                        is_blue_goal[idx] = true;
                    }
                    if (r <= -5) {
                        blue_home.push_back(idx);
                        is_red_goal[idx] = true;
                    }
                    ++idx;
                }
            }
        }
        // Precompute 6 direct neighbors for every hole
        for (int i = 0; i < HOLES; ++i) {
            for (int d = 0; d < 6; ++d) {
                int nq = coords[i].q + DQ[d];
                int nr = coords[i].r + DR[d];
                if (nq >= -8 && nq <= 8 && nr >= -8 && nr <= 8) {
                    adj[i][d] = grid[nq + 8][nr + 8];
                } else {
                    adj[i][d] = -1;
                }
            }
        }
    }

    inline int lookup(int q, int r) const {
        if (q < -8 || q > 8 || r < -8 || r > 8) return -1;
        return grid[q + 8][r + 8];
    }

    static inline int hex_dist(const HoleCoord& a, const HoleCoord& b) {
        return (std::abs(a.q - b.q) + std::abs(a.r - b.r) + std::abs(a.s - b.s)) / 2;
    }
};

inline const StarBoardMeta& meta() {
    static StarBoardMeta instance;
    return instance;
}

struct Move {
    uint8_t from;
    uint8_t to;
    bool operator==(const Move& o) const { return from == o.from && to == o.to; }
};

struct TTEntry {
    uint64_t key = 0;
    int32_t score = 0;
    uint8_t from = 255;
    uint8_t to = 255;
    int8_t depth = -1;
    uint8_t flag = 0;  // 0=none, 1=exact, 2=lower, 3=upper
};

struct SearchResult {
    int from = -1;
    int to = -1;
    std::vector<int> path;
    int score = 0;
    int depth = 0;
    uint64_t nodes = 0;
    int elapsed_ms = 0;
    std::string tag;
    int winner = 0;
    std::vector<Move> pv;
};

class Engine {
public:
    static constexpr size_t TT_SIZE = 1u << 20;  // 1M entries (~16MB)

    Engine() : tt_(TT_SIZE) {
        engine_common::SplitMix64 rng(0xabcdef0123456789ULL);
        for (int p = 1; p <= 2; ++p)
            for (int i = 0; i < HOLES; ++i)
                zob_[p][i] = rng.next();
        zob_side_ = rng.next();
        zob_long_ = rng.next();
        reset(false);
    }

    void clear_tt() {
        std::fill(tt_.begin(), tt_.end(), TTEntry{});
    }

    void reset(bool long_jump) {
        board_.fill(EMPTY);
        long_jump_ = long_jump;
        for (int i : meta().red_home) board_[i] = RED;
        for (int i : meta().blue_home) board_[i] = BLUE;
        rebuild_hash();
        recent_hashes_.clear();
    }

    void set_position(const std::array<uint8_t, HOLES>& b, bool long_jump,
                      const std::vector<std::pair<int, int>>& recent_moves = {}) {
        board_ = b;
        long_jump_ = long_jump;
        rebuild_hash();
        recent_hashes_.clear();
        // Record previous immediate reverse move penalty info
        last_opp_from_ = -1;
        last_opp_to_ = -1;
        if (!recent_moves.empty()) {
            last_opp_from_ = recent_moves.back().first;
            last_opp_to_ = recent_moves.back().second;
        }
    }

    int check_winner() const {
        const auto& m = meta();
        bool red_win = true;
        for (int h : m.blue_home) {
            if (board_[h] != RED) { red_win = false; break; }
        }
        if (red_win) return RED;

        bool blue_win = true;
        for (int h : m.red_home) {
            if (board_[h] != BLUE) { blue_win = false; break; }
        }
        if (blue_win) return BLUE;
        return 0;
    }

    // Reconstruct shortest hop-by-hop path from `from` to `to` for UI visualization!
    std::vector<int> find_path(int from, int to) const {
        if (from < 0 || from >= HOLES || to < 0 || to >= HOLES || from == to) return {};
        const auto& m = meta();
        // Direct step?
        for (int d = 0; d < 6; ++d) {
            if (m.adj[from][d] == to && board_[to] == EMPTY) {
                return {from, to};
            }
        }
        // BFS over jumps (temporarily treating `from` as empty during hop chain!)
        int8_t parent[HOLES];
        std::memset(parent, -1, sizeof(parent));
        uint8_t visited[HOLES]{};
        int queue[HOLES];
        int qh = 0, qt = 0;
        visited[from] = 1;
        queue[qt++] = from;

        auto occ = [&](int h) -> bool {
            return h != from && board_[h] != EMPTY;
        };

        while (qh < qt) {
            int cur = queue[qh++];
            if (cur == to) {
                std::vector<int> path;
                for (int x = to; x != -1; x = parent[x]) path.push_back(x);
                std::reverse(path.begin(), path.end());
                return path;
            }
            if (!long_jump_) {
                for (int d = 0; d < 6; ++d) {
                    int mid = m.adj[cur][d];
                    if (mid < 0 || !occ(mid)) continue;
                    int dst = m.adj[mid][d];
                    if (dst < 0 || occ(dst) || visited[dst]) continue;
                    visited[dst] = 1;
                    parent[dst] = static_cast<int8_t>(cur);
                    queue[qt++] = dst;
                }
            } else {
                // Symmetric long jump (QQ / Super Chinese Checkers rules):
                // Jump along ray over EXACTLY 1 piece at distance k to empty hole at distance 2k
                int cq = m.coords[cur].q, cr = m.coords[cur].r;
                for (int d = 0; d < 6; ++d) {
                    int dq = DQ[d], dr = DR[d];
                    int k = 1;
                    int mid = -1;
                    while (true) {
                        int h = m.lookup(cq + k * dq, cr + k * dr);
                        if (h < 0) break;
                        if (occ(h)) { mid = h; break; }
                        ++k;
                    }
                    if (mid < 0) continue;
                    // Check k-1 empty holes after mid, and landing hole at 2k empty
                    bool clear = true;
                    for (int j = 1; j <= k; ++j) {
                        int h = m.lookup(cq + (k + j) * dq, cr + (k + j) * dr);
                        if (h < 0 || occ(h)) { clear = false; break; }
                    }
                    if (clear) {
                        int dst = m.lookup(cq + 2 * k * dq, cr + 2 * k * dr);
                        if (dst >= 0 && !visited[dst]) {
                            visited[dst] = 1;
                            parent[dst] = static_cast<int8_t>(cur);
                            queue[qt++] = dst;
                        }
                    }
                }
            }
        }
        return {};
    }

    std::vector<int> legal_targets(int from) const {
        std::vector<int> out;
        if (from < 0 || from >= HOLES || board_[from] == EMPTY) return out;
        uint8_t visited[HOLES]{};
        int queue[HOLES];
        int qh = 0, qt = 0;
        const auto& m = meta();

        visited[from] = 1;
        // 1. Direct adjacent steps (cannot continue jumping after a direct step)
        for (int d = 0; d < 6; ++d) {
            int n = m.adj[from][d];
            if (n >= 0 && board_[n] == EMPTY) {
                visited[n] = 1;
                out.push_back(n);
            }
        }

        // 2. Jump chains (BFS)
        uint8_t jvis[HOLES]{};
        jvis[from] = 1;
        queue[qt++] = from;
        auto occ = [&](int h) -> bool { return h != from && board_[h] != EMPTY; };

        while (qh < qt) {
            int cur = queue[qh++];
            if (!long_jump_) {
                for (int d = 0; d < 6; ++d) {
                    int mid = m.adj[cur][d];
                    if (mid < 0 || !occ(mid)) continue;
                    int dst = m.adj[mid][d];
                    if (dst < 0 || occ(dst) || jvis[dst]) continue;
                    jvis[dst] = 1;
                    queue[qt++] = dst;
                    if (!visited[dst]) {
                        visited[dst] = 1;
                        out.push_back(dst);
                    }
                }
            } else {
                int cq = m.coords[cur].q, cr = m.coords[cur].r;
                for (int d = 0; d < 6; ++d) {
                    int dq = DQ[d], dr = DR[d];
                    int k = 1, mid = -1;
                    while (true) {
                        int h = m.lookup(cq + k * dq, cr + k * dr);
                        if (h < 0) break;
                        if (occ(h)) { mid = h; break; }
                        ++k;
                    }
                    if (mid < 0) continue;
                    bool clear = true;
                    for (int j = 1; j <= k; ++j) {
                        int h = m.lookup(cq + (k + j) * dq, cr + (k + j) * dr);
                        if (h < 0 || occ(h)) { clear = false; break; }
                    }
                    if (clear) {
                        int dst = m.lookup(cq + 2 * k * dq, cr + 2 * k * dr);
                        if (dst >= 0 && !jvis[dst]) {
                            jvis[dst] = 1;
                            queue[qt++] = dst;
                            if (!visited[dst]) {
                                visited[dst] = 1;
                                out.push_back(dst);
                            }
                        }
                    }
                }
            }
        }
        return out;
    }

    static std::string hole_label(int h) {
        if (h < 0 || h >= HOLES) return "-";
        const auto& c = meta().coords[h];
        int row = c.r + 9;  // 1 (top apex) .. 17 (bottom apex)
        // Column index from left within that row
        int col = 1;
        for (int i = 0; i < h; ++i) {
            if (meta().coords[i].r == c.r) ++col;
        }
        return std::to_string(row) + "行" + std::to_string(col) + "列";
    }

    SearchResult search(int side, int time_ms) {
        SearchResult res;
        timer_.reset(time_ms);
        nodes_ = 0;

        int w = check_winner();
        if (w != 0) {
            res.winner = w;
            res.tag = "gameover";
            return res;
        }

        // Check immediate win in 1
        auto all_moves = generate_all_moves(side, 255, 255, 200);
        if (all_moves.empty()) {
            res.tag = "no-moves";
            return res;
        }
        for (const auto& mv : all_moves) {
            do_move(mv, side);
            bool won = (check_winner() == side);
            undo_move(mv, side);
            if (won) {
                res.from = mv.from;
                res.to = mv.to;
                res.path = find_path(mv.from, mv.to);
                res.score = WIN_SCORE;
                res.depth = 1;
                res.nodes = 1;
                res.tag = "win-1";
                res.pv = {mv};
                res.elapsed_ms = timer_.elapsed_ms();
                return res;
            }
        }

        // Fast endgame single-player race solver when all pieces are near goal (>= 7 in goal)
        int in_goal = count_in_goal(side);
        int opp = 3 - side;

        // Keep top root candidates (more generous in endgame when maneuvering inside triangle!)
        int root_cap = (in_goal >= 7) ? 60 : (long_jump_ ? 34 : 28);
        if (static_cast<int>(all_moves.size()) > root_cap) {
            all_moves.resize(root_cap);
        }

        // Decay history
        for (int s = 1; s <= 2; ++s)
            for (int f = 0; f < HOLES; ++f)
                for (int t = 0; t < HOLES; ++t)
                    history_[s][f][t] >>= 2;

        Move best_mv = all_moves[0];
        int best_score = 0;
        int completed_depth = 0;

        for (int depth = 1; depth <= 14; ++depth) {
            int alpha = -INF;
            int beta = INF;
            Move cur_best = best_mv;
            int cur_score = -INF;
            bool ok = true;

            auto it = std::find(all_moves.begin(), all_moves.end(), best_mv);
            if (it != all_moves.end() && it != all_moves.begin()) {
                std::iter_swap(all_moves.begin(), it);
            }

            for (size_t i = 0; i < all_moves.size(); ++i) {
                const Move& mv = all_moves[i];
                do_move(mv, side);
                int sc;
                if (i == 0) {
                    sc = -negamax(opp, depth - 1, -beta, -alpha, 1);
                } else {
                    sc = -negamax(opp, depth - 1, -alpha - 1, -alpha, 1);
                    if (!timer_.stopped && sc > alpha && sc < beta) {
                        sc = -negamax(opp, depth - 1, -beta, -alpha, 1);
                    }
                }
                undo_move(mv, side);
                if (timer_.stopped) { ok = false; break; }

                // Prevent repeating previous move (for mate scores, break ties toward shorter non-repeating wins)
                if (mv.from == last_opp_to_ && mv.to == last_opp_from_ && all_moves.size() > 1) {
                    sc -= (std::abs(sc) >= WIN_SCORE - 500) ? 2 : 260;
                }

                if (sc > cur_score) {
                    cur_score = sc;
                    cur_best = mv;
                    if (sc > alpha) alpha = sc;
                }
            }

            if (ok) {
                best_mv = cur_best;
                best_score = cur_score;
                completed_depth = depth;
                uint64_t key = hash_ ^ (side == RED ? 0ULL : zob_side_);
                tt_[key & (TT_SIZE - 1)] = {key, best_score, best_mv.from, best_mv.to,
                                            static_cast<int8_t>(depth), 1};
                if (best_score >= WIN_SCORE - depth || best_score <= -WIN_SCORE + depth) break;
                if (timer_.elapsed_ms() * 100 >= time_ms * 55 && depth >= 3) break;
            } else {
                break;
            }
        }

        res.from = best_mv.from;
        res.to = best_mv.to;
        res.path = find_path(best_mv.from, best_mv.to);
        res.score = best_score;
        res.depth = std::max(1, completed_depth);
        res.nodes = nodes_;
        res.tag = (best_score >= WIN_SCORE - 500) ? "forced-win" : "search";
        res.pv = extract_pv(side, best_mv, std::min(completed_depth, 8));
        res.elapsed_ms = timer_.elapsed_ms();
        return res;
    }

private:
    void rebuild_hash() {
        hash_ = long_jump_ ? zob_long_ : 0ULL;
        for (int i = 0; i < HOLES; ++i) {
            if (board_[i] == RED || board_[i] == BLUE) {
                hash_ ^= zob_[board_[i]][i];
            }
        }
    }

    inline void do_move(const Move& m, int side) {
        board_[m.from] = EMPTY;
        board_[m.to] = static_cast<uint8_t>(side);
        hash_ ^= zob_[side][m.from] ^ zob_[side][m.to];
    }

    inline void undo_move(const Move& m, int side) {
        board_[m.to] = EMPTY;
        board_[m.from] = static_cast<uint8_t>(side);
        hash_ ^= zob_[side][m.from] ^ zob_[side][m.to];
    }

    int count_in_goal(int side) const {
        const auto& goals = (side == RED) ? meta().blue_home : meta().red_home;
        int c = 0;
        for (int h : goals) if (board_[h] == side) ++c;
        return c;
    }

    // Distance/progress evaluation for one side (higher is better!)
    int side_eval(int side) const {
        const auto& m = meta();
        int pieces[10];
        int pc = 0;
        for (int i = 0; i < HOLES && pc < 10; ++i) {
            if (board_[i] == side) pieces[pc++] = i;
        }
        if (pc == 0) return 0;

        int sum_prog = 0;         // progress: 0 (own apex) .. 16 (enemy apex)
        int min_prog = 16;        // slowest straggler!
        int second_min_prog = 16;
        int max_prog = 0;
        double center_pen = 0.0;
        int in_goal = 0;
        int deep_goal = 0;

        for (int i = 0; i < pc; ++i) {
            int h = pieces[i];
            int r = m.coords[h].r;
            double ax = std::abs(m.coords[h].x);
            int prog = (side == RED) ? (8 - r) : (8 + r);  // 0..16
            sum_prog += prog;
            if (prog < min_prog) {
                second_min_prog = min_prog;
                min_prog = prog;
            } else if (prog < second_min_prog) {
                second_min_prog = prog;
            }
            if (prog > max_prog) max_prog = prog;

            bool ig = (side == RED) ? m.is_red_goal[h] : m.is_blue_goal[h];
            if (ig) {
                ++in_goal;
                // Extra bonus for filling deepest corners first (prog 16, 15, 14)
                if (prog >= 15) deep_goal += (prog - 13) * 18;
                else if (prog == 14) deep_goal += 12;
            } else {
                // Penalize drifting far into side wings (bad connectivity!)
                double wing = ax * ax;
                // Slightly relax penalty inside own home/near target triangle
                if (prog >= 12 || prog <= 3) wing *= 0.6;
                center_pen += wing;
            }
        }

        // Main forward progress score (strictly continuous across all game phases!)
        int score = sum_prog * 145;
        score += min_prog * 45 + second_min_prog * 20;
        score += in_goal * 180 + deep_goal;

        // Smooth pack cohesion & wing penalty (scales down smoothly to 0 as pieces enter goal)
        int outside_cnt = pc - in_goal;
        if (outside_cnt > 0) {
            double mean = sum_prog / 10.0;
            double var = 0.0;
            for (int i = 0; i < pc; ++i) {
                int r = m.coords[pieces[i]].r;
                int prog = (side == RED) ? (8 - r) : (8 + r);
                if (prog < mean) {
                    double d = mean - prog;
                    var += d * d;
                }
            }
            double pack_w = outside_cnt / 10.0;
            score -= static_cast<int>(var * (long_jump_ ? 4.5 : 8.0) * pack_w);
            int spread = max_prog - min_prog;
            if (spread > 9 && !long_jump_ && outside_cnt >= 4) {
                score -= (spread - 9) * 24;
            }
            score -= static_cast<int>(center_pen * (long_jump_ ? 6.0 : 11.0) * pack_w);

            // Continuous exact empty-goal assignment penalty once >= 5 pieces are in goal (no threshold jump!)
            // Wait: use (max_possible_dist - dist) * weight as a POSITIVE bonus? Even better, apply to ALL outside_cnt <= 5
            // and clamp to exact optimal matching so entering the 5th goal hole gives a strictly positive bonus!
            if (outside_cnt <= 5) {
                const auto& goals = (side == RED) ? m.blue_home : m.red_home;
                int empty_goals[10], egc = 0;
                for (int g : goals) {
                    if (board_[g] != side) empty_goals[egc++] = g;
                }
                int out_pieces[10], opc = 0;
                for (int i = 0; i < pc; ++i) {
                    int h = pieces[i];
                    bool ig = (side == RED) ? m.is_red_goal[h] : m.is_blue_goal[h];
                    if (!ig) out_pieces[opc++] = h;
                }
                int k = std::min(opc, egc);
                // Exact minimum-weight matching for k <= 5 (at most 5! = 120 perms, tiny!)
                int perm[5] = {0, 1, 2, 3, 4};
                int best_dist = 9999;
                if (k > 0) {
                    do {
                        int dsum = 0;
                        for (int i = 0; i < k; ++i) {
                            dsum += StarBoardMeta::hex_dist(
                                m.coords[out_pieces[i]], m.coords[empty_goals[perm[i]]]);
                        }
                        if (dsum < best_dist) best_dist = dsum;
                    } while (std::next_permutation(perm, perm + k));
                    // Positive bonus scaled so smaller distance => strictly higher score, and entering goal (+1) never drops!
                    int bonus = std::max(0, (5 * 16 - best_dist)) * 95;
                    score += bonus;
                }
            }
        } else {
            // All 10 pieces inside goal triangle!
            score += 5 * 16 * 95 + 10000;
        }

        // Vertical alignment / bridge bonus in standard Chinese checkers (2-step ladder spacing)
        if (in_goal < 7 && !long_jump_) {
            int bridges = 0;
            int dr2 = (side == RED) ? -2 : 2;
            int dq2 = (side == RED) ? 2 : -2;
            for (int i = 0; i < pc; ++i) {
                int h = pieces[i];
                int r = m.coords[h].r;
                int q = m.coords[h].q;
                int h1 = m.lookup(q, r + dr2);
                int h2 = m.lookup(q + dq2, r + dr2);
                if (h1 >= 0 && board_[h1] != EMPTY) ++bridges;
                if (h2 >= 0 && board_[h2] != EMPTY) ++bridges;
            }
            score += bridges * 11;
        }

        return score;
    }

    inline int evaluate(int side) const {
        int opp = 3 - side;
        int s = side_eval(side) - side_eval(opp);
        return s + 18;  // tempo bonus
    }

    std::vector<Move> generate_all_moves(int side, uint8_t tt_from, uint8_t tt_to, int max_moves) const {
        const auto& m = meta();
        struct ScoredMove { Move mv; int score; };
        std::vector<ScoredMove> cands;
        cands.reserve(96);

        int in_goal = count_in_goal(side);
        bool endgame = (in_goal >= 6);

        // Compute slowest piece for straggler priority
        int min_prog = 16;
        for (int i = 0; i < HOLES; ++i) {
            if (board_[i] == side) {
                int prog = (side == RED) ? (8 - m.coords[i].r) : (8 + m.coords[i].r);
                if (prog < min_prog) min_prog = prog;
            }
        }

        for (int from = 0; from < HOLES; ++from) {
            if (board_[from] != side) continue;
            int fr = m.coords[from].r;
            double fax = std::abs(m.coords[from].x);
            int fprog = (side == RED) ? (8 - fr) : (8 + fr);
            bool f_in_goal = (side == RED) ? m.is_red_goal[from] : m.is_blue_goal[from];

            auto targets = legal_targets(from);
            for (int to : targets) {
                int tr = m.coords[to].r;
                double tax = std::abs(m.coords[to].x);
                int tprog = (side == RED) ? (8 - tr) : (8 + tr);
                int dprog = tprog - fprog;
                bool t_in_goal = (side == RED) ? m.is_red_goal[to] : m.is_blue_goal[to];

                // Prune clearly useless backward moves in opening/midgame (allow in endgame for packing!)
                if (!endgame && dprog < -1) continue;
                // Don't leave target triangle during opening/midgame; allow rearranging in tight endgame
                if (f_in_goal && !t_in_goal && in_goal < 6) continue;

                int sc = dprog * 140;
                // Moving toward center is good
                sc += static_cast<int>((fax * fax - tax * tax) * (long_jump_ ? 8.0 : 14.0));
                // Reward advancing trailing pieces strongly
                if (fprog <= min_prog + 1 && dprog > 0) sc += 75 + dprog * 20;
                // Reward entering goal triangle
                if (!f_in_goal && t_in_goal) sc += 220 + (tprog - 12) * 35;
                if (f_in_goal && t_in_goal && dprog > 0) sc += 110;
                // TT & history ordering
                if (from == tt_from && to == tt_to) sc += 1000000;
                sc += std::min(history_[side][from][to], 400);
                cands.push_back({{static_cast<uint8_t>(from), static_cast<uint8_t>(to)}, sc});
            }
        }

        // If pruning removed everything (rare trapped endgame), include all legal moves
        if (cands.empty()) {
            for (int from = 0; from < HOLES; ++from) {
                if (board_[from] != side) continue;
                for (int to : legal_targets(from)) {
                    cands.push_back({{static_cast<uint8_t>(from), static_cast<uint8_t>(to)}, 0});
                }
            }
        }

        int keep = std::min(static_cast<int>(cands.size()), max_moves);
        if (keep < static_cast<int>(cands.size())) {
            std::partial_sort(cands.begin(), cands.begin() + keep, cands.end(),
                              [](const ScoredMove& a, const ScoredMove& b) { return a.score > b.score; });
        } else {
            std::sort(cands.begin(), cands.end(),
                      [](const ScoredMove& a, const ScoredMove& b) { return a.score > b.score; });
        }

        std::vector<Move> out;
        out.reserve(keep);
        for (int i = 0; i < keep; ++i) out.push_back(cands[i].mv);
        return out;
    }

    int negamax(int side, int depth, int alpha, int beta, int ply) {
        if ((nodes_ & 511) == 0 && timer_.check_stop()) return 0;
        ++nodes_;

        int w = check_winner();
        if (w != 0) {
            return (w == side) ? (WIN_SCORE - ply) : (-WIN_SCORE + ply);
        }
        if (depth <= 0) return evaluate(side);

        uint64_t key = hash_ ^ (side == RED ? 0ULL : zob_side_);
        TTEntry& tte = tt_[key & (TT_SIZE - 1)];
        uint8_t tt_f = 255, tt_t = 255;
        if (tte.key == key && tte.flag != 0) {
            tt_f = tte.from;
            tt_t = tte.to;
            if (tte.depth >= depth) {
                int s = tte.score;
                if (s > WIN_SCORE - 500) s -= ply;
                else if (s < -WIN_SCORE + 500) s += ply;
                if (tte.flag == 1) return s;
                if (tte.flag == 2 && s >= beta) return s;
                if (tte.flag == 3 && s <= alpha) return s;
            }
        }

        int beam = (depth >= 4) ? 16 : (depth >= 2 ? 14 : 11);
        if (count_in_goal(side) >= 7) beam += 8;
        auto moves = generate_all_moves(side, tt_f, tt_t, beam);
        if (moves.empty()) return evaluate(side);

        int opp = 3 - side;
        int orig_alpha = alpha;
        int best_score = -INF;
        Move best_mv = moves[0];

        for (size_t i = 0; i < moves.size(); ++i) {
            const Move& mv = moves[i];
            do_move(mv, side);
            int sc;
            if (i == 0) {
                sc = -negamax(opp, depth - 1, -beta, -alpha, ply + 1);
            } else {
                int red = (depth >= 3 && i >= 6) ? 1 : 0;
                sc = -negamax(opp, depth - 1 - red, -alpha - 1, -alpha, ply + 1);
                if (!timer_.stopped && red > 0 && sc > alpha) {
                    sc = -negamax(opp, depth - 1, -alpha - 1, -alpha, ply + 1);
                }
                if (!timer_.stopped && sc > alpha && sc < beta) {
                    sc = -negamax(opp, depth - 1, -beta, -alpha, ply + 1);
                }
            }
            undo_move(mv, side);
            if (timer_.stopped) return 0;

            if (sc > best_score) {
                best_score = sc;
                best_mv = mv;
                if (sc > alpha) {
                    alpha = sc;
                    if (alpha >= beta) {
                        history_[side][mv.from][mv.to] += depth * depth * 4;
                        break;
                    }
                }
            }
        }

        int store_sc = best_score;
        if (store_sc > WIN_SCORE - 500) store_sc += ply;
        else if (store_sc < -WIN_SCORE + 500) store_sc -= ply;
        uint8_t flag = (best_score <= orig_alpha) ? 3 : (best_score >= beta ? 2 : 1);

        if (tte.key != key || tte.depth <= depth) {
            tte = {key, store_sc, best_mv.from, best_mv.to, static_cast<int8_t>(depth), flag};
        }
        return best_score;
    }

    std::vector<Move> extract_pv(int side, Move first_mv, int max_len) {
        std::vector<Move> pv;
        std::vector<std::pair<Move, int>> made;
        Move mv = first_mv;
        int cur = side;
        for (int i = 0; i < max_len; ++i) {
            if (mv.from >= HOLES || mv.to >= HOLES || board_[mv.from] != cur || board_[mv.to] != EMPTY)
                break;
            pv.push_back(mv);
            do_move(mv, cur);
            made.push_back({mv, cur});
            if (check_winner() != 0) break;
            cur = 3 - cur;
            uint64_t key = hash_ ^ (cur == RED ? 0ULL : zob_side_);
            const TTEntry& tte = tt_[key & (TT_SIZE - 1)];
            if (tte.key == key && tte.flag != 0 && tte.from < HOLES) {
                mv = {tte.from, tte.to};
            } else break;
        }
        for (int i = static_cast<int>(made.size()) - 1; i >= 0; --i) {
            undo_move(made[i].first, made[i].second);
        }
        return pv;
    }

    std::array<uint8_t, HOLES> board_{};
    bool long_jump_ = false;
    uint64_t hash_ = 0;
    uint64_t zob_[3][HOLES]{};
    uint64_t zob_side_ = 0;
    uint64_t zob_long_ = 0;
    std::vector<uint64_t> recent_hashes_;
    int last_opp_from_ = -1;
    int last_opp_to_ = -1;

    std::vector<TTEntry> tt_;
    int history_[3][HOLES][HOLES]{};

    engine_common::Timer timer_;
    uint64_t nodes_ = 0;
};

}  // namespace checkers
