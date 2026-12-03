#include "checkers.hpp"
#include "common.hpp"
#include "gomoku.hpp"
#include "xiangqi.hpp"

#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using engine_common::json_escape;

static std::vector<std::string> split_csv(const std::string& s) {
    std::vector<std::string> out;
    if (s.empty() || s == "NONE") return out;
    std::stringstream ss(s);
    std::string tok;
    while (std::getline(ss, tok, ',')) {
        if (!tok.empty()) out.push_back(tok);
    }
    return out;
}

static std::string rest_trimmed(std::istringstream& iss) {
    std::string rest;
    std::getline(iss, rest);
    size_t p = rest.find_first_not_of(" \t\r\n");
    if (p == std::string::npos) return "";
    size_t e = rest.find_last_not_of(" \t\r\n");
    return rest.substr(p, e - p + 1);
}

int main() {
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);

    xiangqi::Engine xq;
    gomoku::Engine gm;
    checkers::Engine ck;

    std::string line;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;

        std::istringstream iss(line);
        std::string cmd;
        iss >> cmd;

        if (cmd == "QUIT") {
            break;
        } else if (cmd == "PING") {
            std::cout << "{\"ok\":true,\"pong\":true}\n" << std::flush;
        } else if (cmd == "CLEAR_TT") {
            std::string which = "all";
            iss >> which;
            if (which == "all" || which == "xiangqi") xq.clear_tt();
            if (which == "all" || which == "gomoku") gm.clear_tt();
            if (which == "all" || which == "checkers") ck.clear_tt();
            std::cout << "{\"ok\":true}\n" << std::flush;
        } else if (cmd == "XQ_LEGAL") {
            std::string fen = rest_trimmed(iss);
            if (fen.empty() || fen == "START") fen = xiangqi::Engine::START_FEN;
            if (!xq.load_fen(fen)) {
                std::cout << "{\"ok\":false,\"error\":\"invalid fen\"}\n" << std::flush;
                continue;
            }
            auto moves = xq.legal_moves();
            bool in_chk = xq.is_in_check(xq.side_to_move());
            int status = xq.game_status();
            std::ostringstream out;
            out << "{\"ok\":true,\"fen\":\"" << json_escape(xq.to_fen()) << "\""
                << ",\"side\":" << xq.side_to_move()
                << ",\"in_check\":" << (in_chk ? "true" : "false")
                << ",\"status\":" << status
                << ",\"moves\":[";
            for (size_t i = 0; i < moves.size(); ++i) {
                uint16_t m = moves[i];
                int f = xiangqi::move_from(m), t = xiangqi::move_to(m);
                if (i) out << ",";
                out << "{\"uci\":\"" << xiangqi::move_to_uci(m) << "\""
                    << ",\"from\":[" << xiangqi::row_of(f) << "," << xiangqi::col_of(f) << "]"
                    << ",\"to\":[" << xiangqi::row_of(t) << "," << xiangqi::col_of(t) << "]"
                    << ",\"cn\":\"" << json_escape(xq.format_cn_move(m)) << "\"}";
            }
            out << "]}\n";
            std::cout << out.str() << std::flush;
        } else if (cmd == "XQ_CN") {
            std::string uci;
            iss >> uci;
            std::string fen = rest_trimmed(iss);
            if (!xq.load_fen(fen)) {
                std::cout << "{\"ok\":false,\"error\":\"invalid fen\"}\n" << std::flush;
                continue;
            }
            uint16_t m = xiangqi::uci_to_move(uci);
            std::cout << "{\"ok\":true,\"cn\":\"" << json_escape(xq.format_cn_move(m)) << "\"}\n"
                      << std::flush;
        } else if (cmd == "XQ_PV_CN") {
            std::string pv_csv;
            iss >> pv_csv;
            std::string fen = rest_trimmed(iss);
            if (fen.empty() || fen == "START") fen = xiangqi::Engine::START_FEN;
            if (!xq.load_fen(fen)) {
                std::cout << "{\"ok\":false,\"error\":\"invalid fen\"}\n" << std::flush;
                continue;
            }
            auto cns = xq.translate_uci_pv(split_csv(pv_csv));
            std::ostringstream out;
            out << "{\"ok\":true,\"pv_cn\":[";
            for (size_t i = 0; i < cns.size(); ++i) {
                if (i) out << ",";
                out << "\"" << json_escape(cns[i]) << "\"";
            }
            out << "]}\n";
            std::cout << out.str() << std::flush;
        } else if (cmd == "XQ_SEARCH") {
            int time_ms = 2000;
            std::string moves_csv;
            iss >> time_ms >> moves_csv;
            std::string fen = rest_trimmed(iss);
            if (moves_csv != "NONE" && !moves_csv.empty()) {
                std::string base = (fen.empty() || fen == "START") ? xiangqi::Engine::START_FEN : fen;
                xq.set_history_hashes(split_csv(moves_csv), base);
            } else {
                if (fen.empty() || fen == "START") fen = xiangqi::Engine::START_FEN;
                if (!xq.load_fen(fen)) {
                    std::cout << "{\"ok\":false,\"error\":\"invalid fen\"}\n" << std::flush;
                    continue;
                }
            }
            auto r = xq.search(time_ms);
            int f = xiangqi::move_from(r.best_move);
            int t = xiangqi::move_to(r.best_move);
            std::ostringstream out;
            out << "{\"ok\":true"
                << ",\"uci\":\"" << xiangqi::move_to_uci(r.best_move) << "\"";
            if (r.best_move != 0) {
                out << ",\"from\":[" << xiangqi::row_of(f) << "," << xiangqi::col_of(f) << "]"
                    << ",\"to\":[" << xiangqi::row_of(t) << "," << xiangqi::col_of(t) << "]";
            } else {
                out << ",\"from\":null,\"to\":null";
            }
            out << ",\"cn\":\"" << json_escape(r.cn_move) << "\""
                << ",\"score\":" << r.score
                << ",\"depth\":" << r.depth
                << ",\"nodes\":" << r.nodes
                << ",\"elapsed_ms\":" << r.elapsed_ms
                << ",\"tag\":\"" << json_escape(r.tag) << "\""
                << ",\"status\":" << r.status
                << ",\"pv\":[";
            for (size_t i = 0; i < r.pv.size(); ++i) {
                if (i) out << ",";
                out << "\"" << xiangqi::move_to_uci(r.pv[i]) << "\"";
            }
            out << "],\"pv_cn\":[";
            for (size_t i = 0; i < r.pv_cn.size(); ++i) {
                if (i) out << ",";
                out << "\"" << json_escape(r.pv_cn[i]) << "\"";
            }
            out << "]}\n";
            std::cout << out.str() << std::flush;
        } else if (cmd == "GM_INFO") {
            int renju_i = 0;
            std::string bstr;
            iss >> renju_i >> bstr;
            if (bstr.size() != gomoku::CELLS) {
                std::cout << "{\"ok\":false,\"error\":\"invalid board size\"}\n" << std::flush;
                continue;
            }
            std::array<uint8_t, gomoku::CELLS> b{};
            for (int i = 0; i < gomoku::CELLS; ++i) {
                char ch = bstr[i];
                b[i] = (ch == '1' ? 1 : (ch == '2' ? 2 : 0));
            }
            gm.set_position(b, renju_i != 0);
            int w = gm.check_winner();
            auto forb = gm.get_forbidden_cells();
            std::ostringstream out;
            out << "{\"ok\":true,\"winner\":" << w << ",\"forbidden\":[";
            for (size_t i = 0; i < forb.size(); ++i) {
                if (i) out << ",";
                out << "[" << (forb[i] / gomoku::N) << "," << (forb[i] % gomoku::N) << "]";
            }
            out << "]}\n";
            std::cout << out.str() << std::flush;
        } else if (cmd == "GM_SEARCH") {
            int side = 1, renju_i = 0, time_ms = 2000;
            std::string bstr;
            iss >> side >> renju_i >> time_ms >> bstr;
            if (bstr.size() != gomoku::CELLS || (side != 1 && side != 2)) {
                std::cout << "{\"ok\":false,\"error\":\"invalid args\"}\n" << std::flush;
                continue;
            }
            std::array<uint8_t, gomoku::CELLS> b{};
            for (int i = 0; i < gomoku::CELLS; ++i) {
                char ch = bstr[i];
                b[i] = (ch == '1' ? 1 : (ch == '2' ? 2 : 0));
            }
            gm.set_position(b, renju_i != 0);
            auto r = gm.search(side, time_ms);
            std::ostringstream out;
            out << "{\"ok\":true"
                << ",\"r\":" << r.r
                << ",\"c\":" << r.c
                << ",\"coord\":\"" << (r.r >= 0 ? gomoku::Engine::coord_name(r.r * gomoku::N + r.c) : "-") << "\""
                << ",\"score\":" << r.score
                << ",\"depth\":" << r.depth
                << ",\"nodes\":" << r.nodes
                << ",\"elapsed_ms\":" << r.elapsed_ms
                << ",\"tag\":\"" << json_escape(r.tag) << "\""
                << ",\"winner\":" << r.winner
                << ",\"pv\":[";
            for (size_t i = 0; i < r.pv.size(); ++i) {
                if (i) out << ",";
                out << "[" << (r.pv[i] / gomoku::N) << "," << (r.pv[i] % gomoku::N) << "]";
            }
            out << "],\"pv_coords\":[";
            for (size_t i = 0; i < r.pv.size(); ++i) {
                if (i) out << ",";
                out << "\"" << gomoku::Engine::coord_name(r.pv[i]) << "\"";
            }
            out << "]}\n";
            std::cout << out.str() << std::flush;
        } else if (cmd == "CK_META") {
            const auto& m = checkers::meta();
            std::ostringstream out;
            out << "{\"ok\":true,\"holes\":[";
            for (int i = 0; i < checkers::HOLES; ++i) {
                if (i) out << ",";
                const auto& c = m.coords[i];
                const char* zone = "mid";
                if (c.r <= -5) zone = "blue";
                else if (c.r >= 5) zone = "red";
                out << "{\"id\":" << i
                    << ",\"q\":" << c.q
                    << ",\"r\":" << c.r
                    << ",\"x\":" << c.x
                    << ",\"label\":\"" << json_escape(checkers::Engine::hole_label(i)) << "\""
                    << ",\"zone\":\"" << zone << "\"}";
            }
            out << "]}\n";
            std::cout << out.str() << std::flush;
        } else if (cmd == "CK_LEGAL") {
            int from = -1, lj = 0;
            std::string bstr;
            iss >> from >> lj >> bstr;
            if (bstr.size() != checkers::HOLES) {
                std::cout << "{\"ok\":false,\"error\":\"invalid board size\"}\n" << std::flush;
                continue;
            }
            std::array<uint8_t, checkers::HOLES> b{};
            for (int i = 0; i < checkers::HOLES; ++i)
                b[i] = (bstr[i] == '1' ? 1 : (bstr[i] == '2' ? 2 : 0));
            ck.set_position(b, lj != 0);
            auto targets = ck.legal_targets(from);
            std::ostringstream out;
            out << "{\"ok\":true,\"targets\":[";
            for (size_t i = 0; i < targets.size(); ++i) {
                if (i) out << ",";
                int to = targets[i];
                auto path = ck.find_path(from, to);
                out << "{\"to\":" << to << ",\"path\":[";
                for (size_t j = 0; j < path.size(); ++j) {
                    if (j) out << ",";
                    out << path[j];
                }
                out << "]}";
            }
            out << "]}\n";
            std::cout << out.str() << std::flush;
        } else if (cmd == "CK_SEARCH") {
            int side = 1, lj = 0, time_ms = 2000, pfrom = -1, pto = -1;
            std::string bstr;
            iss >> side >> lj >> time_ms >> pfrom >> pto >> bstr;
            if (bstr.size() != checkers::HOLES || (side != 1 && side != 2)) {
                std::cout << "{\"ok\":false,\"error\":\"invalid args\"}\n" << std::flush;
                continue;
            }
            std::array<uint8_t, checkers::HOLES> b{};
            for (int i = 0; i < checkers::HOLES; ++i)
                b[i] = (bstr[i] == '1' ? 1 : (bstr[i] == '2' ? 2 : 0));
            std::vector<std::pair<int, int>> rec;
            if (pfrom >= 0 && pto >= 0) rec.push_back({pfrom, pto});
            ck.set_position(b, lj != 0, rec);
            auto r = ck.search(side, time_ms);
            std::ostringstream out;
            out << "{\"ok\":true"
                << ",\"from\":" << r.from
                << ",\"to\":" << r.to
                << ",\"from_label\":\"" << json_escape(checkers::Engine::hole_label(r.from)) << "\""
                << ",\"to_label\":\"" << json_escape(checkers::Engine::hole_label(r.to)) << "\""
                << ",\"path\":[";
            for (size_t i = 0; i < r.path.size(); ++i) {
                if (i) out << ",";
                out << r.path[i];
            }
            out << "],\"path_labels\":[";
            for (size_t i = 0; i < r.path.size(); ++i) {
                if (i) out << ",";
                out << "\"" << json_escape(checkers::Engine::hole_label(r.path[i])) << "\"";
            }
            out << "],\"score\":" << r.score
                << ",\"depth\":" << r.depth
                << ",\"nodes\":" << r.nodes
                << ",\"elapsed_ms\":" << r.elapsed_ms
                << ",\"tag\":\"" << json_escape(r.tag) << "\""
                << ",\"winner\":" << r.winner
                << ",\"pv\":[";
            for (size_t i = 0; i < r.pv.size(); ++i) {
                if (i) out << ",";
                out << "{\"from\":" << static_cast<int>(r.pv[i].from)
                    << ",\"to\":" << static_cast<int>(r.pv[i].to)
                    << ",\"text\":\"" << json_escape(checkers::Engine::hole_label(r.pv[i].from) + "→" +
                                                     checkers::Engine::hole_label(r.pv[i].to))
                    << "\"}";
            }
            out << "]}\n";
            std::cout << out.str() << std::flush;
        } else {
            std::cout << "{\"ok\":false,\"error\":\"unknown command\"}\n" << std::flush;
        }
    }
    return 0;
}
