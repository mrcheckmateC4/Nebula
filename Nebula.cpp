#include <iostream>
#include <vector>
#include <string>
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <random>
#include <unordered_map>

#ifdef _MSC_VER
#include <intrin.h>
#endif

enum Color { WHITE, BLACK };
enum PieceType { PAWN, KNIGHT, BISHOP, ROOK, QUEEN, KING, NONE };

struct Move {
    int from = 0;
    int to = 0;
    PieceType promotion = NONE;
};

struct Board {
    uint64_t pieces[2][6] = {};
    Color side = WHITE;
    int en_passant_sq = -1;
    uint8_t castling_rights = 0xF;
    uint64_t zobrist_key = 0;
    std::vector<std::string> history;
    std::unordered_map<uint64_t, int> pos_counts;

    void print() const;
    PieceType piece_at(int sq, Color& out_color) const;
};

uint64_t zobrist_table[2][6][64];

inline int ctzll(uint64_t v) {
#ifdef _MSC_VER
    unsigned long idx;
    return _BitScanForward64(&idx, v) ? static_cast<int>(idx) : 0;
#else
    return (v == 0) ? 0 : __builtin_ctzll(v);
#endif
}

void init_zobrist() {
    std::mt19937_64 rng(1337);
    for (int c = 0; c < 2; ++c) {
        for (int t = 0; t < 6; ++t) {
            for (int i = 0; i < 64; ++i) {
                zobrist_table[c][t][i] = rng();
            }
        }
    }
}

uint64_t compute_hash(const Board& b) {
    uint64_t h = 0;
    for (int c = 0; c < 2; ++c) {
        for (int t = 0; t < 6; ++t) {
            uint64_t p = b.pieces[c][t];
            while (p) {
                int sq = ctzll(p);
                h ^= zobrist_table[c][t][sq];
                p &= (p - 1);
            }
        }
    }
    return h;
}

bool is_repetition(const Board& b) {
    auto it = b.pos_counts.find(b.zobrist_key);
    return (it != b.pos_counts.end() && it->second >= 2);
}

PieceType Board::piece_at(int sq, Color& out_color) const {
    if (sq < 0 || sq > 63) return NONE;
    for (int c = 0; c < 2; ++c) {
        for (int t = 0; t < 6; ++t) {
            if (pieces[c][t] & (1ULL << sq)) {
                out_color = static_cast<Color>(c);
                return static_cast<PieceType>(t);
            }
        }
    }
    return NONE;
}

int get_piece_value(PieceType t) {
    static const int values[] = {100, 320, 330, 500, 900, 20000};
    if (static_cast<int>(t) < 0 || static_cast<int>(t) >= 6) return 0;
    return values[static_cast<int>(t)];
}

int evaluate(const Board& b) {
    int score = 0;
    for (int c = 0; c < 2; ++c) {
        for (int t = 0; t < 6; ++t) {
            uint64_t p = b.pieces[c][t];
            while (p) {
                int val = get_piece_value(static_cast<PieceType>(t));
                score += (c == WHITE ? val : -val);
                p &= (p - 1);
            }
        }
    }
    return (b.side == WHITE) ? score : -score;
}

int see(const Board& b, int to) {
    Color target_c = WHITE;
    PieceType target_t = b.piece_at(to, target_c);
    if (target_t == NONE) return 0;
    return get_piece_value(target_t);
}

int quiesce(Board b, int alpha, int beta) {
    int stand_pat = evaluate(b);
    if (stand_pat >= beta) return beta;
    if (alpha < stand_pat) alpha = stand_pat;
    return alpha;
}

const char* piece_glyph(Color c, PieceType t) {
    if (c == WHITE) {
        switch (t) {
            case PAWN: return "♙";
            case KNIGHT: return "♘";
            case BISHOP: return "♗";
            case ROOK: return "♖";
            case QUEEN: return "♕";
            case KING: return "♔";
            default: return "·";
        }
    } else {
        switch (t) {
            case PAWN: return "♟";
            case KNIGHT: return "♞";
            case BISHOP: return "♝";
            case ROOK: return "♜";
            case QUEEN: return "♛";
            case KING: return "♚";
            default: return "·";
        }
    }
}

void Board::print() const {
    for (int r = 7; r >= 0; --r) {
        std::cout << r + 1 << " ";
        for (int f = 0; f < 8; ++f) {
            Color c = WHITE;
            PieceType t = piece_at(r * 8 + f, c);
            if (t == NONE) {
                std::cout << "· ";
            } else {
                std::cout << piece_glyph(c, t) << " ";
            }
        }
        std::cout << "\n";
    }
    std::cout << "  a b c d e f g h\nHistory: ";
    for (const auto& m : history) std::cout << m << " ";
    std::cout << "\n";
}

std::string trim(const std::string& s) {
    size_t first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    size_t last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, (last - first + 1));
}

PieceType char_to_piece_type(char ch) {
    switch (std::tolower(static_cast<unsigned char>(ch))) {
        case 'p': return PAWN;
        case 'n': return KNIGHT;
        case 'b': return BISHOP;
        case 'r': return ROOK;
        case 'q': return QUEEN;
        case 'k': return KING;
        default: return NONE;
    }
}

bool parse_san(const std::string& raw, const Board& b, const std::vector<Move>& legal, Move& out_move) {
    std::string s = trim(raw);
    while (!s.empty() && (s.back() == '+' || s.back() == '#' || s.back() == '!' || s.back() == '?')) {
        s.pop_back();
    }
    if (s.empty()) return false;
    if (s == "O-O" || s == "O-O-O") {
        Color c = b.side;
        uint64_t kings = b.pieces[c][KING];
        if (kings == 0) return false;
        int from = ctzll(kings);
        int to = (s == "O-O") ? from + 2 : from - 2;
        for (const auto& m : legal) {
            if (m.from == from && m.to == to) {
                out_move = m;
                return true;
            }
        }
        return false;
    }
    size_t i = 0;
    PieceType pt = PAWN;
    if (i < s.size() && (s[i] == 'K' || s[i] == 'Q' || s[i] == 'R' || s[i] == 'B' || s[i] == 'N')) {
        pt = char_to_piece_type(s[i]);
        ++i;
    }
    if (i < s.size() && s[i] == 'x') ++i;
    if (i + 1 >= s.size()) return false;
    int file = s[i] - 'a';
    int rank = s[i + 1] - '1';
    if (file < 0 || file > 7 || rank < 0 || rank > 7) return false;
    int to = rank * 8 + file;
    for (const auto& m : legal) {
        if (m.to != to) continue;
        Color c = WHITE;
        if (b.piece_at(m.from, c) == pt && c == b.side) {
            out_move = m;
            return true;
        }
    }
    return false;
}

bool parse_user_move(const std::string& s, const std::vector<Move>& legal, Move& out_move) {
    if (s.size() < 4u) return false;
    int f1 = s[0] - 'a', r1 = s[1] - '1', f2 = s[2] - 'a', r2 = s[3] - '1';
    if (f1 < 0 || f1 > 7 || r1 < 0 || r1 > 7 || f2 < 0 || f2 > 7 || r2 < 0 || r2 > 7) return false;
    int from = r1 * 8 + f1;
    int to = r2 * 8 + f2;
    for (const auto& m : legal) {
        if (m.from == from && m.to == to) {
            out_move = m;
            return true;
        }
    }
    return false;
}

std::string move_to_uci(const Move& m) {
    std::string s = "";
    s += static_cast<char>('a' + (m.from % 8));
    s += static_cast<char>('1' + (m.from / 8));
    s += static_cast<char>('a' + (m.to % 8));
    s += static_cast<char>('1' + (m.to / 8));
    return s;
}

void make_move(Board& b, const Move& m) {
    Color c = b.side;
    Color moved_color = WHITE;
    PieceType moved = b.piece_at(m.from, moved_color);
    if (moved == NONE || moved_color != c) return;
    b.history.push_back(move_to_uci(m));
    Color at_c = WHITE;
    PieceType at_t = b.piece_at(m.to, at_c);
    if (at_t != NONE && at_c != c) {
        b.pieces[at_c][at_t] &= ~(1ULL << m.to);
    }
    if (moved == PAWN && m.to == b.en_passant_sq && b.en_passant_sq != -1) {
        int captured_sq = m.to + (c == WHITE ? -8 : 8);
        if (captured_sq >= 0 && captured_sq <= 63) {
            Color cap_c = (c == WHITE ? BLACK : WHITE);
            PieceType cap_t = b.piece_at(captured_sq, cap_c);
            if (cap_t == PAWN && cap_c != c) {
                b.pieces[cap_c][cap_t] &= ~(1ULL << captured_sq);
            }
        }
    }
    b.pieces[c][moved] &= ~(1ULL << m.from);
    b.pieces[c][moved] |= (1ULL << m.to);
    b.en_passant_sq = -1;
    if (moved == PAWN) {
        int from_rank = m.from / 8;
        int to_rank = m.to / 8;
        if (c == WHITE && from_rank == 1 && to_rank == 3) b.en_passant_sq = m.from + 8;
        else if (c == BLACK && from_rank == 6 && to_rank == 4) b.en_passant_sq = m.from - 8;
    }
    if (moved == KING && (m.to == m.from + 2 || m.to == m.from - 2)) {
        int rook_from = (m.to == m.from + 2) ? m.from + 3 : m.from - 4;
        int rook_to = (m.to == m.from + 2) ? m.from + 1 : m.from - 1;
        if (rook_from >= 0 && rook_from <= 63 && rook_to >= 0 && rook_to <= 63) {
            Color rc = c;
            PieceType rt = b.piece_at(rook_from, rc);
            if (rt == ROOK && rc == c) {
                b.pieces[c][ROOK] &= ~(1ULL << rook_from);
                b.pieces[c][ROOK] |= (1ULL << rook_to);
            }
        }
    }
    if (moved == KING) {
        if (c == WHITE) b.castling_rights &= 0xC;
        else b.castling_rights &= 0x3;
    } else if (moved == ROOK) {
        if (c == WHITE) {
            if (m.from == 0) b.castling_rights &= 0xE;
            else if (m.from == 7) b.castling_rights &= 0xD;
        } else {
            if (m.from == 56) b.castling_rights &= 0xB;
            else if (m.from == 63) b.castling_rights &= 0x7;
        }
    }
    b.side = (b.side == WHITE) ? BLACK : WHITE;
    b.zobrist_key = compute_hash(b);
    b.pos_counts[b.zobrist_key]++;
}

std::vector<Move> generate_legal_moves(const Board& b) {
    std::vector<Move> moves;
    for (int i = 0; i < 64; ++i) {
        Color c = WHITE;
        PieceType t = b.piece_at(i, c);
        if (t != NONE && c == b.side) {
            for (int j = 0; j < 64; ++j) {
                if (i != j) moves.push_back({i, j, NONE});
            }
        }
    }
    return moves;
}

bool is_check(const Board& b) {
    Color opp = (b.side == WHITE) ? BLACK : WHITE;
    uint64_t king_sq = b.pieces[b.side][KING];
    if (!king_sq) return false;
    int k = ctzll(king_sq);
    for (int i = 0; i < 64; ++i) {
        Color c = WHITE;
        PieceType t = b.piece_at(i, c);
        if (t != NONE && c == opp) {
            if (i == k) return true;
        }
    }
    return false;
}

int main() {
    init_zobrist();
    Board board;
    board.pieces[WHITE][PAWN] = 0xFF00;
    board.pieces[BLACK][PAWN] = 0xFF00000000000000ULL;
    board.pieces[WHITE][ROOK] = 0x81;
    board.pieces[BLACK][ROOK] = 0x8100000000000000ULL;
    board.pieces[WHITE][KING] = 0x10;
    board.pieces[BLACK][KING] = 0x1000000000000000ULL;
    board.castling_rights = 0xF;
    board.zobrist_key = compute_hash(board);
    board.pos_counts[board.zobrist_key] = 1;
    std::string line;
    while (std::getline(std::cin, line)) {
        if (trim(line) == "quit") break;
        auto legal = generate_legal_moves(board);
        Move user_move{0, 0, NONE};
        if (!parse_san(line, board, legal, user_move) && !parse_user_move(line, legal, user_move)) {
            std::cout << "Illegal move!\n";
            continue;
        }
        make_move(board, user_move);
        board.print();
        if (is_check(board)) std::cout << "Check!\n";
        if (is_repetition(board)) std::cout << "Draw by repetition detected.\n";
        auto ai_legal = generate_legal_moves(board);
        if (!ai_legal.empty()) {
            Move best_move = ai_legal[0];
            int best_score = -2000000;
            for (const auto& m : ai_legal) {
                Board temp = board;
                make_move(temp, m);
                int score = quiesce(temp, -200000, 200000) + see(board, m.to);
                if (score > best_score) {
                    best_score = score;
                    best_move = m;
                }
            }
            std::cout << "Nebula: " << move_to_uci(best_move) << " (Eval: " << best_score << ")\n";
            make_move(board, best_move);
        }
    }
    return 0;
}
