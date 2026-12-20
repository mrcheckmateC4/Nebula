#include <algorithm>
#include <cctype>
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
    int castling = 0; // 1=WK, 2=WQ, 4=BK, 8=BQ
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
        std::string board_part, side_part = "w", castling_part = "-", ep_part = "-";
        std::string half_part = "0", full_part = "1";
        ss >> board_part >> side_part >> castling_part >> ep_part >> half_part >> full_part;

        int rank = 7;
        int file = 0;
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
                    Bitboard mask = 1ULL << sq;
                    pieces[color][type] |= mask;
                    occupancy[color] |= mask;
                }
                ++file;
            }
        }

        side = (side_part == "b") ? BLACK : WHITE;
        castling = 0;
        for (char c : castling_part) {
            if (c == 'K') castling |= 1;
            if (c == 'Q') castling |= 2;
            if (c == 'k') castling |= 4;
            if (c == 'q') castling |= 8;
        }

        en_passant = -1;
        if (ep_part.size() == 2 && ep_part[0] >= 'a' && ep_part[0] <= 'h' &&
            ep_part[1] >= '1' && ep_part[1] <= '8') {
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
                int sq = r * 8 + f;
                Color c = WHITE;
                PieceType t = piece_at(sq, c);
                if (t == NONE) {
                    std::cout << "· ";
                } else {
                    std::cout << piece_glyph(c, t) << " ";
                }
            }
            std::cout << "\n";
        }
        std::cout << "  a b c d e f g h\n";
        std::cout << "Turn: " << (side == WHITE ? "White" : "Black") << "\n";
    }
};

bool is_square_attacked(const Board& b, int sq, Color attacker) {
    int r = sq / 8;
    int f = sq % 8;

    // Pawns
    if (attacker == WHITE) {
        if (r > 0 && f > 0 && (b.pieces[WHITE][PAWN] & (1ULL << ((r - 1) * 8 + (f - 1))))) return true;
        if (r > 0 && f < 7 && (b.pieces[WHITE][PAWN] & (1ULL << ((r - 1) * 8 + (f + 1))))) return true;
    } else {
        if (r < 7 && f > 0 && (b.pieces[BLACK][PAWN] & (1ULL << ((r + 1) * 8 + (f - 1))))) return true;
        if (r < 7 && f < 7 && (b.pieces[BLACK][PAWN] & (1ULL << ((r + 1) * 8 + (f + 1))))) return true;
    }

    // Knights
    static const int knight_offsets[8][2] = {
        {-2, -1}, {-2, 1}, {-1, -2}, {-1, 2},
        {1, -2},  {1, 2},  {2, -1},  {2, 1}
    };
    for (auto& off : knight_offsets) {
        int nr = r + off[0];
        int nf = f + off[1];
        if (nr >= 0 && nr < 8 && nf >= 0 && nf < 8) {
            if (b.pieces[attacker][KNIGHT] & (1ULL << (nr * 8 + nf))) return true;
        }
    }

    // Kings
    for (int dr = -1; dr <= 1; ++dr) {
        for (int df = -1; df <= 1; ++df) {
            if (dr == 0 && df == 0) continue;
            int nr = r + dr;
            int nf = f + df;
            if (nr >= 0 && nr < 8 && nf >= 0 && nf < 8) {
                if (b.pieces[attacker][KING] & (1ULL << (nr * 8 + nf))) return true;
            }
        }
    }

    Bitboard all = b.get_all();

    // Orthogonals (rooks, queens)
    static const int ortho[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    for (auto& dir : ortho) {
        int nr = r + dir[0];
        int nf = f + dir[1];
        while (nr >= 0 && nr < 8 && nf >= 0 && nf < 8) {
            int nsq = nr * 8 + nf;
            Bitboard mask = 1ULL << nsq;
            if (all & mask) {
                if ((b.pieces[attacker][ROOK] | b.pieces[attacker][QUEEN]) & mask) return true;
                break;
            }
            nr += dir[0];
            nf += dir[1];
        }
    }

    // Diagonals (bishops, queens)
    static const int diag[4][2] = {{1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
    for (auto& dir : diag) {
        int nr = r + dir[0];
        int nf = f + dir[1];
        while (nr >= 0 && nr < 8 && nf >= 0 && nf < 8) {
            int nsq = nr * 8 + nf;
            Bitboard mask = 1ULL << nsq;
            if (all & mask) {
                if ((b.pieces[attacker][BISHOP] | b.pieces[attacker][QUEEN]) & mask) return true;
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
    Color enemy = (side == WHITE) ? BLACK : WHITE;
    return is_square_attacked(b, king_sq, enemy);
}

void generate_pseudo_moves(const Board& b, std::vector<Move>& moves) {
    moves.clear();
    Color us = b.side;
    Color them = (us == WHITE) ? BLACK : WHITE;
    Bitboard all = b.get_all();

    auto add_pawn_moves = [&](int from, int to, bool is_promo) {
        if (is_promo) {
            moves.push_back({from, to, QUEEN, 0});
            moves.push_back({from, to, ROOK, 0});
            moves.push_back({from, to, BISHOP, 0});
            moves.push_back({from, to, KNIGHT, 0});
        } else {
            moves.push_back({from, to, NONE, 0});
        }
    };

    // Pawns
    int dir = (us == WHITE) ? 1 : -1;
    int start_rank = (us == WHITE) ? 1 : 6;
    int promo_rank = (us == WHITE) ? 7 : 0;

    for (int sq = 0; sq < 64; ++sq) {
        if (!(b.pieces[us][PAWN] & (1ULL << sq))) continue;
        int r = sq / 8;
        int f = sq % 8;

        int one = sq + dir * 8;
        if (one >= 0 && one < 64 && !(all & (1ULL << one))) {
            add_pawn_moves(sq, one, (one / 8) == promo_rank);
            if (r == start_rank) {
                int two = sq + dir * 16;
                if (!(all & (1ULL << two))) {
                    moves.push_back({sq, two, NONE, 0});
                }
            }
        }

        for (int df : {-1, 1}) {
            int nf = f + df;
            int nr = r + dir;
            if (nf < 0 || nf >= 8 || nr < 0 || nr >= 8) continue;
            int target = nr * 8 + nf;
            Bitboard tmask = 1ULL << target;
            if (b.occupancy[them] & tmask) {
                add_pawn_moves(sq, target, nr == promo_rank);
            } else if (target == b.en_passant) {
                moves.push_back({sq, target, NONE, 0});
            }
        }
    }

    // Knights
    static const int knight_offsets[8][2] = {
        {-2, -1}, {-2, 1}, {-1, -2}, {-1, 2},
        {1, -2},  {1, 2},  {2, -1},  {2, 1}
    };
    for (int sq = 0; sq < 64; ++sq) {
        if (!(b.pieces[us][KNIGHT] & (1ULL << sq))) continue;
        int r = sq / 8;
        int f = sq % 8;
        for (auto& off : knight_offsets) {
            int nr = r + off[0];
            int nf = f + off[1];
            if (nr < 0 || nr >= 8 || nf < 0 || nf >= 8) continue;
            int target = nr * 8 + nf;
            if (!(b.occupancy[us] & (1ULL << target))) {
                moves.push_back({sq, target, NONE, 0});
            }
        }
    }

    // Sliders
    auto gen_rays = [&](PieceType pt, const int dirs[][2], int dir_count) {
        for (int sq = 0; sq < 64; ++sq) {
            if (!(b.pieces[us][pt] & (1ULL << sq))) continue;
            int r = sq / 8;
            int f = sq % 8;
            for (int d = 0; d < dir_count; ++d) {
                int nr = r + dirs[d][0];
                int nf = f + dirs[d][1];
                while (nr >= 0 && nr < 8 && nf >= 0 && nf < 8) {
                    int target = nr * 8 + nf;
                    Bitboard tmask = 1ULL << target;
                    if (b.occupancy[us] & tmask) break;
                    moves.push_back({sq, target, NONE, 0});
                    if (b.occupancy[them] & tmask) break;
                    nr += dirs[d][0];
                    nf += dirs[d][1];
                }
            }
        }
    };

    static const int ortho[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    static const int diag[4][2] = {{1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
    static const int king_dirs[8][2] = {
        {1, 0}, {-1, 0}, {0, 1}, {0, -1},
        {1, 1}, {1, -1}, {-1, 1}, {-1, -1}
    };

    gen_rays(BISHOP, diag, 4);
    gen_rays(ROOK, ortho, 4);
    gen_rays(QUEEN, king_dirs, 8);

    // King
    for (int sq = 0; sq < 64; ++sq) {
        if (!(b.pieces[us][KING] & (1ULL << sq))) continue;
        int r = sq / 8;
        int f = sq % 8;
        for (auto& d : king_dirs) {
            int nr = r + d[0];
            int nf = f + d[1];
            if (nr < 0 || nr >= 8 || nf < 0 || nf >= 8) continue;
            int target = nr * 8 + nf;
            if (!(b.occupancy[us] & (1ULL << target))) {
                moves.push_back({sq, target, NONE, 0});
            }
        }
    }

    // Castling
    if (us == WHITE && !in_check(b, WHITE)) {
        if ((b.castling & 1) && !(all & ((1ULL << 5) | (1ULL << 6))) &&
            !is_square_attacked(b, 5, BLACK) && !is_square_attacked(b, 6, BLACK) &&
            (b.pieces[WHITE][ROOK] & (1ULL << 7))) {
            moves.push_back({4, 6, NONE, 0});
        }
        if ((b.castling & 2) && !(all & ((1ULL << 1) | (1ULL << 2) | (1ULL << 3))) &&
            !is_square_attacked(b, 2, BLACK) && !is_square_attacked(b, 3, BLACK) &&
            (b.pieces[WHITE][ROOK] & (1ULL << 0))) {
            moves.push_back({4, 2, NONE, 0});
        }
    } else if (us == BLACK && !in_check(b, BLACK)) {
        if ((b.castling & 4) && !(all & ((1ULL << 61) | (1ULL << 62))) &&
            !is_square_attacked(b, 61, WHITE) && !is_square_attacked(b, 62, WHITE) &&
            (b.pieces[BLACK][ROOK] & (1ULL << 63))) {
            moves.push_back({60, 62, NONE, 0});
        }
        if ((b.castling & 8) && !(all & ((1ULL << 57) | (1ULL << 58) | (1ULL << 59))) &&
            !is_square_attacked(b, 58, WHITE) && !is_square_attacked(b, 59, WHITE) &&
            (b.pieces[BLACK][ROOK] & (1ULL << 56))) {
            moves.push_back({60, 58, NONE, 0});
        }
    }
}

void make_move(Board& b, const Move& m) {
    Color us = b.side;
    Color them = (us == WHITE) ? BLACK : WHITE;
    Bitboard from_mask = 1ULL << m.from;
    Bitboard to_mask = 1ULL << m.to;

    Color moved_color = us;
    PieceType moved_type = b.piece_at(m.from, moved_color);
    if (moved_type == NONE) return;

    // Remove captured piece (including en passant)
    if (moved_type == PAWN && m.to == b.en_passant) {
        int cap_sq = (us == WHITE) ? (m.to - 8) : (m.to + 8);
        Bitboard cap_mask = 1ULL << cap_sq;
        b.pieces[them][PAWN] &= ~cap_mask;
        b.occupancy[them] &= ~cap_mask;
    } else {
        Color cap_color = them;
        PieceType cap_type = b.piece_at(m.to, cap_color);
        if (cap_type != NONE) {
            b.pieces[cap_color][cap_type] &= ~to_mask;
            b.occupancy[cap_color] &= ~to_mask;
        }
    }

    // Move piece
    b.pieces[us][moved_type] &= ~from_mask;
    b.occupancy[us] &= ~from_mask;

    PieceType final_type = (moved_type == PAWN && m.promotion != NONE) ? m.promotion : moved_type;
    b.pieces[us][final_type] |= to_mask;
    b.occupancy[us] |= to_mask;

    // Castling rook move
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
    }

    // Update castling rights
    if (moved_type == KING) {
        b.castling &= (us == WHITE) ? ~3 : ~12;
    }
    if (m.from == 0 || m.to == 0) b.castling &= ~2;
    if (m.from == 7 || m.to == 7) b.castling &= ~1;
    if (m.from == 56 || m.to == 56) b.castling &= ~8;
    if (m.from == 63 || m.to == 63) b.castling &= ~4;

    // Update en passant square
    b.en_passant = -1;
    if (moved_type == PAWN && std::abs(m.to - m.from) == 16) {
        b.en_passant = (m.from + m.to) / 2;
    }

    if (us == BLACK) ++b.fullmove;
    b.side = them;
}

std::vector<Move> generate_legal_moves(const Board& b) {
    std::vector<Move> pseudo, legal;
    generate_pseudo_moves(b, pseudo);
    for (const auto& m : pseudo) {
        Board copy = b;
        make_move(copy, m);
        if (!in_check(copy, b.side)) {
            legal.push_back(m);
        }
    }
    return legal;
}

int evaluate(const Board& b) {
    static const int val[6] = {100, 320, 330, 500, 900, 0};
    int score = 0;
    for (int t = 0; t < 6; ++t) {
        int w_cnt = __builtin_popcountll(b.pieces[WHITE][t]);
        int b_cnt = __builtin_popcountll(b.pieces[BLACK][t]);
        score += (w_cnt - b_cnt) * val[t];
    }
    return (b.side == WHITE) ? score : -score;
}

int alphabeta(Board& b, int depth, int alpha, int beta) {
    auto moves = generate_legal_moves(b);
    if (moves.empty()) {
        if (in_check(b, b.side)) return -100000 - depth;
        return 0;
    }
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

    // 1. Try UCI (e.g., e2e4, e7e8q)
    if (s.size() == 4 || s.size() == 5) {
        char f1 = static_cast<char>(std::tolower(static_cast<unsigned char>(s[0])));
        char r1 = s[1];
        char f2 = static_cast<char>(std::tolower(static_cast<unsigned char>(s[2])));
        char r2 = s[3];
        if (f1 >= 'a' && f1 <= 'h' && r1 >= '1' && r1 <= '8' &&
            f2 >= 'a' && f2 <= 'h' && r2 >= '1' && r2 <= '8') {
            int from = (r1 - '1') * 8 + (f1 - 'a');
            int to = (r2 - '1') * 8 + (f2 - 'a');
            PieceType promo = (s.size() == 5) ? char_to_promo(s[4]) : QUEEN;
            for (const auto& m : legal) {
                if (m.from == from && m.to == to) {
                    if (s.size() == 5 && m.promotion == promo) {
                        out_move = m;
                        return true;
                    }
                    if (s.size() == 4 && (m.promotion == NONE || m.promotion == QUEEN)) {
                        out_move = m;
                        return true;
                    }
                }
            }
        }
    }

    // 2. Try simple SAN (e4, Nf3, exd5, O-O, O-O-O, e8=Q)
    std::string clean = s;
    clean.erase(std::remove_if(clean.begin(), clean.end(), [](char ch) {
        return ch == '+' || ch == '#';
    }), clean.end());

    if (clean == "O-O" || clean == "0-0") {
        int king_from = (b.side == WHITE) ? 4 : 60;
        int king_to = (b.side == WHITE) ? 6 : 62;
        for (const auto& m : legal) {
            if (m.from == king_from && m.to == king_to) {
                out_move = m;
                return true;
            }
        }
        return false;
    }

    if (clean == "O-O-O" || clean == "0-0-0") {
        int king_from = (b.side == WHITE) ? 4 : 60;
        int king_to = (b.side == WHITE) ? 2 : 58;
        for (const auto& m : legal) {
            if (m.from == king_from && m.to == king_to) {
                out_move = m;
                return true;
            }
        }
        return false;
    }

    PieceType promo = NONE;
    auto eq_pos = clean.find('=');
    if (eq_pos != std::string::npos && eq_pos + 1 < clean.size()) {
        promo = char_to_promo(clean[eq_pos + 1]);
        clean = clean.substr(0, eq_pos);
    }

    clean.erase(std::remove(clean.begin(), clean.end(), 'x'), clean.end());
    if (clean.size() < 2) return false;

    std::string dest_str = clean.substr(clean.size() - 2);
    if (dest_str[0] < 'a' || dest_str[0] > 'h' || dest_str[1] < '1' || dest_str[1] > '8') {
        return false;
    }
    int to = (dest_str[1] - '1') * 8 + (dest_str[0] - 'a');
    std::string prefix = clean.substr(0, clean.size() - 2);

    PieceType req_piece = PAWN;
    int disamb_file = -1;
    int disamb_rank = -1;

    size_t idx = 0;
    if (!prefix.empty() && std::isupper(static_cast<unsigned char>(prefix[0]))) {
        switch (prefix[0]) {
            case 'N': req_piece = KNIGHT; break;
            case 'B': req_piece = BISHOP; break;
            case 'R': req_piece = ROOK; break;
            case 'Q': req_piece = QUEEN; break;
            case 'K': req_piece = KING; break;
            default:  return false;
        }
        idx = 1;
    }

    for (; idx < prefix.size(); ++idx) {
        char ch = prefix[idx];
        if (ch >= 'a' && ch <= 'h') disamb_file = ch - 'a';
        else if (ch >= '1' && ch <= '8') disamb_rank = ch - '1';
    }

    for (const auto& m : legal) {
        if (m.to != to) continue;
        Color c = b.side;
        PieceType pt = b.piece_at(m.from, c);
        if (pt != req_piece) continue;
        if (disamb_file != -1 && (m.from % 8) != disamb_file) continue;
        if (disamb_rank != -1 && (m.from / 8) != disamb_rank) continue;
        if (promo != NONE && m.promotion != promo) continue;
        if (promo == NONE && m.promotion != NONE && m.promotion != QUEEN) continue;
        out_move = m;
        return true;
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
            if (in_check(board, board.side)) {
                std::cout << (board.side == WHITE ? "Black" : "White") << " wins by checkmate!\n";
            } else {
                std::cout << "Stalemate!\n";
            }
            break;
        }

        std::cout << "Your move (e.g. e4, Nf3, e2e4, quit): ";
        if (!std::getline(std::cin, line)) break;
        std::string cmd = trim(line);
        if (cmd == "quit" || cmd == "exit") break;

        Move user_move{};
        if (!parse_user_move(board, cmd, user_move)) {
            std::cout << "Illegal move!\n";
            continue;
        }

        make_move(board, user_move);
        board.print();

        auto reply_moves = generate_legal_moves(board);
        if (reply_moves.empty()) {
            if (in_check(board, board.side)) {
                std::cout << (board.side == WHITE ? "Black" : "White") << " wins by checkmate!\n";
            } else {
                std::cout << "Stalemate!\n";
            }
            break;
        }

        Move ai_move = choose_best_move(board, 3);
        std::cout << "Nebula plays: " << move_to_uci(ai_move) << "\n";
        make_move(board, ai_move);
    }

    return 0;
}