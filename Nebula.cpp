#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using Bitboard = uint64_t;

enum Color { WHITE, BLACK };
enum PieceType { PAWN, KNIGHT, BISHOP, ROOK, QUEEN, KING, NONE };

struct Move {
    int from;
    int to;
    PieceType promotion;
    int score = 0;
};

namespace {

const char* piece_glyph(Color c, PieceType t) {
    if (c == WHITE) {
        switch (t) {
            case KING:   return "♔";
            case QUEEN:  return "♕";
            case ROOK:   return "♖";
            case BISHOP: return "♗";
            case KNIGHT: return "♘";
            case PAWN:   return "♙";
            default:     return "·";
        }
    }
    switch (t) {
        case KING:   return "♚";
        case QUEEN:  return "♛";
        case ROOK:   return "♜";
        case BISHOP: return "♝";
        case KNIGHT: return "♞";
        case PAWN:   return "♟";
        default:     return "·";
    }
}

char piece_to_char(Color c, PieceType t) {
    char ch = '.';
    switch (t) {
        case PAWN:   ch = 'p'; break;
        case KNIGHT: ch = 'n'; break;
        case BISHOP: ch = 'b'; break;
        case ROOK:   ch = 'r'; break;
        case QUEEN:  ch = 'q'; break;
        case KING:   ch = 'k'; break;
        default:     return '.';
    }
    return (c == WHITE) ? static_cast<char>(std::toupper(static_cast<unsigned char>(ch))) : ch;
}

PieceType char_to_promo(char ch) {
    switch (static_cast<char>(std::tolower(static_cast<unsigned char>(ch)))) {
        case 'q': return QUEEN;
        case 'r': return ROOK;
        case 'b': return BISHOP;
        case 'n': return KNIGHT;
        default:  return NONE;
    }
}

std::string trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    return s.substr(start, end - start);
}

std::string sq_to_str(int sq) {
    std::string out;
    out += static_cast<char>('a' + (sq % 8));
    out += static_cast<char>('1' + (sq / 8));
    return out;
}

} // namespace

struct Board {
    Bitboard pieces[2][6]{};
    Bitboard occupancy[2]{};
    Color side = WHITE;
    int castling = 0;
    int en_passant = -1;
    int halfmove = 0;
    int fullmove = 1;

    Board() { reset(); }

    void reset() {
        for (int c = 0; c < 2; ++c) {
            occupancy[c] = 0;
            for (int t = 0; t < 6; ++t) pieces[c][t] = 0;
        }
        side = WHITE;
        castling = 0;
        en_passant = -1;
        halfmove = 0;
        fullmove = 1;
    }

    Bitboard get_all() const { return occupancy[WHITE] | occupancy[BLACK]; }

    PieceType piece_at(int sq, Color& out_color) const {
        if (sq < 0 || sq >= 64) return NONE;
        Bitboard mask = 1ULL << sq;
        for (int c = 0; c < 2; ++c) {
            if (!(occupancy[c] & mask)) continue;
            for (int t = 0; t < 6; ++t) {
                if (pieces[c][t] & mask) {
                    out_color = static_cast<Color>(c);
                    return static_cast<PieceType>(t);
                }
            }
        }
        return NONE;
    }

    void set_fen(const std::string& fen) {
        reset();
        std::stringstream ss(fen);
        std::string board_part, side_part, castling_part, ep_part, half_part, full_part;
        ss >> board_part >> side_part >> castling_part >> ep_part >> half_part >> full_part;
        int rank = 7, file = 0;
        for (char c : board_part) {
            if (c == '/') {
                --rank;
                file = 0;
            } else if (std::isdigit(static_cast<unsigned char>(c))) {
                file += (c - '0');
            } else if (rank >= 0 && rank < 8 && file >= 0 && file < 8) {
                Color color = std::isupper(static_cast<unsigned char>(c)) ? WHITE : BLACK;
                PieceType type = NONE;
                switch (std::tolower(static_cast<unsigned char>(c))) {
                    case 'p': type = PAWN; break;
                    case 'n': type = KNIGHT; break;
                    case 'b': type = BISHOP; break;
                    case 'r': type = ROOK; break;
                    case 'q': type = QUEEN; break;
                    case 'k': type = KING; break;
                    default:  type = NONE; break;
                }
                if (type != NONE) {
                    int sq = rank * 8 + file;
                    pieces[color][type] |= (1ULL << sq);
                    occupancy[color] |= (1ULL << sq);
                }
                ++file;
            }
        }
        side = (side_part == "b") ? BLACK : WHITE;
        for (char c : castling_part) {
            if (c == 'K') castling |= 1;
            if (c == 'Q') castling |= 2;
            if (c == 'k') castling |= 4;
            if (c == 'q') castling |= 8;
        }
        if (ep_part.size() == 2 && ep_part[0] >= 'a' && ep_part[0] <= 'h') {
            en_passant = (ep_part[1] - '1') * 8 + (ep_part[0] - 'a');
        }
        try { halfmove = std::stoi(half_part); } catch (...) { halfmove = 0; }
        try { fullmove = std::stoi(full_part); } catch (...) { fullmove = 1; }
    }

    void print() const {
        std::cout << "\n";
        for (int r = 7; r >= 0; --r) {
            std::cout << (r + 1) << " ";
            for (int f = 0; f < 8; ++f) {
                Color c;
                PieceType t = piece_at(r * 8 + f, c);
                std::cout << (t == NONE ? "· " : std::string(piece_glyph(c, t)) + " ");
            }
            std::cout << "\n";
        }
        std::cout << "  a b c d e f g h\nTurn: " << (side == WHITE ? "White" : "Black") << "\n";
    }
};

bool is_square_attacked(const Board& b, int sq, Color attacker) {
    int r = sq / 8, f = sq % 8;
    if (attacker == WHITE) {
        if (r > 0 && f > 0 && (b.pieces[WHITE][PAWN] & (1ULL << ((r - 1) * 8 + (f - 1))))) return true;
        if (r > 0 && f < 7 && (b.pieces[WHITE][PAWN] & (1ULL << ((r - 1) * 8 + (f + 1))))) return true;
    } else {
        if (r < 7 && f > 0 && (b.pieces[BLACK][PAWN] & (1ULL << ((r + 1) * 8 + (f - 1))))) return true;
        if (r < 7 && f < 7 && (b.pieces[BLACK][PAWN] & (1ULL << ((r + 1) * 8 + (f + 1))))) return true;
    }
    static const int knight_offsets[8][2] = {
        {-2, -1}, {-2, 1}, {-1, -2}, {-1, 2}, {1, -2}, {1, 2}, {2, -1}, {2, 1}
    };
    for (const auto& off : knight_offsets) {
        int nr = r + off[0], nf = f + off[1];
        if (nr >= 0 && nr < 8 && nf >= 0 && nf < 8 &&
            (b.pieces[attacker][KNIGHT] & (1ULL << (nr * 8 + nf)))) {
            return true;
        }
    }
    for (int dr = -1; dr <= 1; ++dr) {
        for (int df = -1; df <= 1; ++df) {
            if (dr == 0 && df == 0) continue;
            int nr = r + dr, nf = f + df;
            if (nr >= 0 && nr < 8 && nf >= 0 && nf < 8 &&
                (b.pieces[attacker][KING] & (1ULL << (nr * 8 + nf)))) {
                return true;
            }
        }
    }
    Bitboard all = b.get_all();
    static const int ortho[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    for (const auto& dir : ortho) {
        int nr = r + dir[0], nf = f + dir[1];
        while (nr >= 0 && nr < 8 && nf >= 0 && nf < 8) {
            int nsq = nr * 8 + nf;
            if (all & (1ULL << nsq)) {
                if ((b.pieces[attacker][ROOK] | b.pieces[attacker][QUEEN]) & (1ULL << nsq)) return true;
                break;
            }
            nr += dir[0];
            nf += dir[1];
        }
    }
    static const int diag[4][2] = {{1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
    for (const auto& dir : diag) {
        int nr = r + dir[0], nf = f + dir[1];
        while (nr >= 0 && nr < 8 && nf >= 0 && nf < 8) {
            int nsq = nr * 8 + nf;
            if (all & (1ULL << nsq)) {
                if ((b.pieces[attacker][BISHOP] | b.pieces[attacker][QUEEN]) & (1ULL << nsq)) return true;
                break;
            }
            nr += dir[0];
            nf += dir[1];
        }
    }
    return false;
}

bool in_check(const Board& b, Color side) {
    Bitboard king_bb = b.pieces[side][KING];
    if (!king_bb) return false;
    int king_sq = 0;
    while (king_sq < 64 && !(king_bb & (1ULL << king_sq))) ++king_sq;
    return is_square_attacked(b, king_sq, (side == WHITE) ? BLACK : WHITE);
}

void generate_pseudo_moves(const Board& b, std::vector<Move>& moves) {
    moves.clear();
    Color us = b.side, them = (us == WHITE) ? BLACK : WHITE;
    Bitboard all = b.get_all();
    auto add_pawn = [&](int from, int to, bool promo) {
        if (promo) {
            moves.push_back({from, to, QUEEN});
            moves.push_back({from, to, ROOK});
            moves.push_back({from, to, BISHOP});
            moves.push_back({from, to, KNIGHT});
        } else {
            moves.push_back({from, to, NONE});
        }
    };
    int dir = (us == WHITE) ? 1 : -1;
    int start = (us == WHITE) ? 1 : 6;
    int promo = (us == WHITE) ? 7 : 0;
    for (int sq = 0; sq < 64; ++sq) {
        if (!(b.pieces[us][PAWN] & (1ULL << sq))) continue;
        int r = sq / 8, f = sq % 8, one = sq + dir * 8;
        if (one >= 0 && one < 64 && !(all & (1ULL << one))) {
            add_pawn(sq, one, (one / 8) == promo);
            if (r == start && !(all & (1ULL << (sq + dir * 16)))) {
                moves.push_back({sq, sq + dir * 16, NONE});
            }
        }
        for (int df : {-1, 1}) {
            int nf = f + df, nr = r + dir, target = nr * 8 + nf;
            if (nf >= 0 && nf < 8 && nr >= 0 && nr < 8 &&
                ((b.occupancy[them] & (1ULL << target)) || target == b.en_passant)) {
                add_pawn(sq, target, nr == promo);
            }
        }
    }
    static const int knight_offsets[8][2] = {
        {-2, -1}, {-2, 1}, {-1, -2}, {-1, 2}, {1, -2}, {1, 2}, {2, -1}, {2, 1}
    };
    for (int sq = 0; sq < 64; ++sq) {
        if (!(b.pieces[us][KNIGHT] & (1ULL << sq))) continue;
        for (const auto& off : knight_offsets) {
            int nr = sq / 8 + off[0], nf = sq % 8 + off[1];
            if (nr >= 0 && nr < 8 && nf >= 0 && nf < 8 &&
                !(b.occupancy[us] & (1ULL << (nr * 8 + nf)))) {
                moves.push_back({sq, nr * 8 + nf, NONE});
            }
        }
    }
    auto gen_rays = [&](PieceType pt, const int dirs[][2], int count) {
        for (int sq = 0; sq < 64; ++sq) {
            if (!(b.pieces[us][pt] & (1ULL << sq))) continue;
            for (int d = 0; d < count; ++d) {
                int nr = sq / 8 + dirs[d][0], nf = sq % 8 + dirs[d][1];
                while (nr >= 0 && nr < 8 && nf >= 0 && nf < 8) {
                    int target = nr * 8 + nf;
                    if (b.occupancy[us] & (1ULL << target)) break;
                    moves.push_back({sq, target, NONE});
                    if (b.occupancy[them] & (1ULL << target)) break;
                    nr += dirs[d][0];
                    nf += dirs[d][1];
                }
            }
        }
    };
    static const int ortho[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    static const int diag[4][2] = {{1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
    static const int king_dirs[8][2] = {
        {1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}
    };
    gen_rays(BISHOP, diag, 4);
    gen_rays(ROOK, ortho, 4);
    gen_rays(QUEEN, king_dirs, 8);
    for (int sq = 0; sq < 64; ++sq) {
        if (!(b.pieces[us][KING] & (1ULL << sq))) continue;
        for (const auto& d : king_dirs) {
            int nr = sq / 8 + d[0], nf = sq % 8 + d[1];
            if (nr >= 0 && nr < 8 && nf >= 0 && nf < 8 &&
                !(b.occupancy[us] & (1ULL << (nr * 8 + nf)))) {
                moves.push_back({sq, nr * 8 + nf, NONE});
            }
        }
    }
    if (us == WHITE && !in_check(b, WHITE)) {
        if ((b.castling & 1) && !(all & ((1ULL << 5) | (1ULL << 6))) &&
            !is_square_attacked(b, 5, BLACK) && !is_square_attacked(b, 6, BLACK)) {
            moves.push_back({4, 6, NONE});
        }
        if ((b.castling & 2) && !(all & ((1ULL << 1) | (1ULL << 2) | (1ULL << 3))) &&
            !is_square_attacked(b, 2, BLACK) && !is_square_attacked(b, 3, BLACK)) {
            moves.push_back({4, 2, NONE});
        }
    } else if (us == BLACK && !in_check(b, BLACK)) {
        if ((b.castling & 4) && !(all & ((1ULL << 61) | (1ULL << 62))) &&
            !is_square_attacked(b, 61, WHITE) && !is_square_attacked(b, 62, WHITE)) {
            moves.push_back({60, 62, NONE});
        }
        if ((b.castling & 8) && !(all & ((1ULL << 57) | (1ULL << 58) | (1ULL << 59))) &&
            !is_square_attacked(b, 58, WHITE) && !is_square_attacked(b, 59, WHITE)) {
            moves.push_back({60, 58, NONE});
        }
    }
}

void make_move(Board& b, const Move& m) {
    Color us = b.side, them = (us == WHITE) ? BLACK : WHITE;
    Color dummy_c;
    PieceType moved_type = b.piece_at(m.from, dummy_c);
    if (moved_type == NONE) return;

    if (moved_type == PAWN && m.to == b.en_passant) {
        int cap_sq = (us == WHITE) ? (m.to - 8) : (m.to + 8);
        b.pieces[them][PAWN] &= ~(1ULL << cap_sq);
        b.occupancy[them] &= ~(1ULL << cap_sq);
    } else {
        Color cap_c;
        PieceType cap_t = b.piece_at(m.to, cap_c);
        if (cap_t != NONE) {
            b.pieces[cap_c][cap_t] &= ~(1ULL << m.to);
            b.occupancy[cap_c] &= ~(1ULL << m.to);
        }
    }
    b.pieces[us][moved_type] &= ~(1ULL << m.from);
    b.occupancy[us] &= ~(1ULL << m.from);

    PieceType final_type = (m.promotion != NONE) ? m.promotion : moved_type;
    if (final_type == NONE || final_type < 0 || final_type >= 6) return;
    b.pieces[us][final_type] |= (1ULL << m.to);
    b.occupancy[us] |= (1ULL << m.to);

    if (moved_type == KING) {
        if (m.from == 4 && m.to == 6) {
            b.pieces[WHITE][ROOK] &= ~(1ULL << 7);
            b.occupancy[WHITE] &= ~(1ULL << 7);
            b.pieces[WHITE][ROOK] |= (1ULL << 5);
            b.occupancy[WHITE] |= (1ULL << 5);
        } else if (m.from == 4 && m.to == 2) {
            b.pieces[WHITE][ROOK] &= ~(1ULL << 0);
            b.occupancy[WHITE] &= ~(1ULL << 0);
            b.pieces[WHITE][ROOK] |= (1ULL << 3);
            b.occupancy[WHITE] |= (1ULL << 3);
        } else if (m.from == 60 && m.to == 62) {
            b.pieces[BLACK][ROOK] &= ~(1ULL << 63);
            b.occupancy[BLACK] &= ~(1ULL << 63);
            b.pieces[BLACK][ROOK] |= (1ULL << 61);
            b.occupancy[BLACK] |= (1ULL << 61);
        } else if (m.from == 60 && m.to == 58) {
            b.pieces[BLACK][ROOK] &= ~(1ULL << 56);
            b.occupancy[BLACK] &= ~(1ULL << 56);
            b.pieces[BLACK][ROOK] |= (1ULL << 59);
            b.occupancy[BLACK] |= (1ULL << 59);
        }
        b.castling &= (us == WHITE) ? ~3 : ~12;
    }
    if (m.from == 0 || m.to == 0) b.castling &= ~2;
    if (m.from == 7 || m.to == 7) b.castling &= ~1;
    if (m.from == 56 || m.to == 56) b.castling &= ~8;
    if (m.from == 63 || m.to == 63) b.castling &= ~4;
    b.en_passant = (moved_type == PAWN && std::abs(m.to - m.from) == 16) ? (m.from + m.to) / 2 : -1;
    if (us == BLACK) ++b.fullmove;
    b.side = them;
}

std::vector<Move> generate_legal_moves(const Board& b) {
    std::vector<Move> pseudo, legal;
    generate_pseudo_moves(b, pseudo);
    for (const auto& m : pseudo) {
        Board copy = b;
        make_move(copy, m);
        if (!in_check(copy, b.side)) legal.push_back(m);
    }
    return legal;
}

int evaluate(const Board& b) {
    static const int val[6] = {100, 320, 330, 500, 900, 0};
    int score = 0;
    for (int t = 0; t < 6; ++t) {
        score += (__builtin_popcountll(b.pieces[WHITE][t]) - __builtin_popcountll(b.pieces[BLACK][t])) * val[t];
    }
    return (b.side == WHITE) ? score : -score;
}

int alphabeta(Board& b, int depth, int alpha, int beta) {
    auto moves = generate_legal_moves(b);
    if (moves.empty()) return in_check(b, b.side) ? -100000 - depth : 0;
    if (depth == 0) return evaluate(b);
    int best = -1000000;
    for (const auto& m : moves) {
        Board next = b;
        make_move(next, m);
        int score = -alphabeta(next, depth - 1, -beta, -alpha);
        if (score > best) best = score;
        if (best > alpha) alpha = best;
        if (alpha >= beta) break;
    }
    return best;
}

Move choose_best_move(const Board& b, int depth) {
    auto moves = generate_legal_moves(b);
    if (moves.empty()) return {0, 0, NONE, 0};
    Move best_move = moves.front();
    int best_score = -1000000;
    for (const auto& m : moves) {
        Board next = b;
        make_move(next, m);
        int score = -alphabeta(next, depth - 1, -1000000, 1000000);
        if (score > best_score) {
            best_score = score;
            best_move = m;
        }
    }
    return best_move;
}

std::string move_to_uci(const Move& m) {
    std::string out = sq_to_str(m.from) + sq_to_str(m.to);
    if (m.promotion != NONE) {
        out += static_cast<char>(std::tolower(static_cast<unsigned char>(piece_to_char(WHITE, m.promotion))));
    }
    return out;
}

bool parse_user_move(const Board& b, const std::string& raw, Move& out_move) {
    std::string s = trim(raw);
    if (s.empty()) return false;
    const auto legal = generate_legal_moves(b);

    // UCI format: e2e4, g1f3, e7e8q
    if (s.size() >= 4 && std::isalpha(static_cast<unsigned char>(s[0])) && std::isdigit(static_cast<unsigned char>(s[1]))) {
        int f1 = std::tolower(static_cast<unsigned char>(s[0])) - 'a';
        int r1 = s[1] - '1';
        int f2 = std::tolower(static_cast<unsigned char>(s[2])) - 'a';
        int r2 = s[3] - '1';
        if (f1 >= 0 && f1 < 8 && r1 >= 0 && r1 < 8 && f2 >= 0 && f2 < 8 && r2 >= 0 && r2 < 8) {
            for (const auto& m : legal) {
                if (m.from == r1 * 8 + f1 && m.to == r2 * 8 + f2) {
                    if (s.size() >= 5) {
                        if (m.promotion == char_to_promo(s[4])) {
                            out_move = m;
                            return true;
                        }
                    } else if (m.promotion == NONE) {
                        out_move = m;
                        return true;
                    }
                }
            }
        }
    }

    // Simple SAN / castling support: O-O, O-O-O, e4, Nf3
    std::string san = s;
    san.erase(std::remove_if(san.begin(), san.end(), [](char ch) { return ch == '+' || ch == '#' || ch == 'x'; }), san.end());
    if (san == "O-O" || san == "0-0") {
        int from = (b.side == WHITE) ? 4 : 60;
        int to = (b.side == WHITE) ? 6 : 62;
        for (const auto& m : legal) {
            if (m.from == from && m.to == to) { out_move = m; return true; }
        }
    }
    if (san == "O-O-O" || san == "0-0-0") {
        int from = (b.side == WHITE) ? 4 : 60;
        int to = (b.side == WHITE) ? 2 : 58;
        for (const auto& m : legal) {
            if (m.from == from && m.to == to) { out_move = m; return true; }
        }
    }
    if (san.size() >= 2) {
        PieceType want = PAWN;
        size_t idx = 0;
        if (std::isupper(static_cast<unsigned char>(san[0]))) {
            want = char_to_promo(san[0]);
            if (san[0] == 'K') want = KING;
            idx = 1;
        }
        if (idx + 1 < san.size()) {
            int f2 = std::tolower(static_cast<unsigned char>(san[san.size() - 2])) - 'a';
            int r2 = san[san.size() - 1] - '1';
            if (f2 >= 0 && f2 < 8 && r2 >= 0 && r2 < 8) {
                int target = r2 * 8 + f2;
                for (const auto& m : legal) {
                    Color c;
                    if (m.to == target && b.piece_at(m.from, c) == want && c == b.side) {
                        out_move = m;
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

int main() {
    Board board;
    board.set_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
    std::string line;
    while (true) {
        board.print();
        auto legal = generate_legal_moves(board);
        if (legal.empty()) {
            std::cout << (in_check(board, board.side) ? "Checkmate!" : "Stalemate!") << "\n";
            break;
        }
        std::cout << "Move (e.g. e2e4 or e4): ";
        if (!std::getline(std::cin, line) || trim(line) == "quit") break;
        Move user_move{};
        if (!parse_user_move(board, line, user_move)) {
            std::cout << "Illegal!\n";
            continue;
        }
        make_move(board, user_move);
        if (generate_legal_moves(board).empty()) {
            std::cout << "Game Over!\n";
            break;
        }
        Move ai = choose_best_move(board, 3);
        std::cout << "Nebula: " << move_to_uci(ai) << "\n";
        make_move(board, ai);
    }
    return 0;
}