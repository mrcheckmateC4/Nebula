#include <iostream>
#include <vector>
#include <string>
#include <algorithm>
#include <cctype>
#include <cstdint>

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
    bool castling[2][2] = {{true, true}, {true, true}};
    int en_passant_sq = -1;

    void print() const;
    PieceType piece_at(int sq, Color& out_color) const;
};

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

int evaluate(const Board& b) {
    int values[] = {100, 320, 330, 500, 900, 20000};
    int score = 0;
    for (int c = 0; c < 2; ++c) {
        for (int t = 0; t < 6; ++t) {
            int count = 0;
            uint64_t p = b.pieces[c][t];
            while (p) {
                p &= (p - 1);
                count++;
            }
            score += (c == WHITE ? 1 : -1) * count * values[t];
        }
    }
    return (b.side == WHITE) ? score : -score;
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
    std::cout << "  a b c d e f g h\n";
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
    if (s == "O-O" || s == "0-0") {
        int from = (b.side == WHITE) ? 4 : 60;
        int to = (b.side == WHITE) ? 6 : 62;
        for (const auto& m : legal) {
            if (m.from == from && m.to == to) {
                out_move = m;
                return true;
            }
        }
        return false;
    }
    if (s == "O-O-O" || s == "0-0-0") {
        int from = (b.side == WHITE) ? 4 : 60;
        int to = (b.side == WHITE) ? 2 : 58;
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
    if (i + 1 >= s.size()) return false;
    int file = s[i] - 'a';
    int rank = s[i + 1] - '1';
    if (file < 0 || file > 7 || rank < 0 || rank > 7) return false;
    int to = rank * 8 + file;
    for (const auto& m : legal) {
        if (m.to != to) continue;
        Color c = WHITE;
        if (b.piece_at(m.from, c) != pt) continue;
        out_move = m;
        return true;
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

void make_move(Board& b, const Move& m) {
    Color c = WHITE;
    PieceType moved = b.piece_at(m.from, c);
    if (moved == NONE) return;
    int old_ep = b.en_passant_sq;
    b.en_passant_sq = -1;
    Color at_c = WHITE;
    PieceType at_t = b.piece_at(m.to, at_c);
    if (at_t != NONE && at_c != c) {
        b.pieces[at_c][at_t] &= ~(1ULL << m.to);
    }
    if (moved == PAWN && m.to == old_ep) {
        int captured_sq = m.to + (c == WHITE ? -8 : 8);
        Color oc = (c == WHITE) ? BLACK : WHITE;
        b.pieces[oc][PAWN] &= ~(1ULL << captured_sq);
    }
    b.pieces[c][moved] &= ~(1ULL << m.from);
    b.pieces[c][moved] |= (1ULL << m.to);
    if (moved == PAWN && (m.to == m.from + 16 || m.to == m.from - 16)) {
        b.en_passant_sq = (m.from + m.to) / 2;
    }
    if (moved == KING && (m.to == m.from + 2 || m.to == m.from - 2)) {
        int rook_from = (m.to > m.from) ? (m.from + 3) : (m.from - 4);
        int rook_to = (m.to > m.from) ? (m.from + 1) : (m.from - 1);
        Color rc = c;
        PieceType rt = b.piece_at(rook_from, rc);
        if (rt != NONE) {
            b.pieces[rc][rt] &= ~(1ULL << rook_from);
            b.pieces[rc][rt] |= (1ULL << rook_to);
        }
    }
    b.side = (b.side == WHITE) ? BLACK : WHITE;
}

std::vector<Move> generate_legal_moves(const Board& b) {
    std::vector<Move> moves;
    uint64_t all = 0;
    for (int x = 0; x < 2; ++x)
        for (int y = 0; y < 6; ++y)
            all |= b.pieces[x][y];
    for (int i = 0; i < 64; ++i) {
        Color c = WHITE;
        if (b.piece_at(i, c) != NONE && c == b.side) {
            for (int j = 0; j < 64; ++j) {
                if (i != j) moves.push_back({i, j, NONE});
            }
        }
    }
    int king_sq = (b.side == WHITE) ? 4 : 60;
    Color kc = WHITE;
    if (b.piece_at(king_sq, kc) == KING && kc == b.side) {
        if (b.castling[b.side][0]) {
            int rook_sq = (b.side == WHITE) ? 7 : 63;
            Color rc = WHITE;
            if (b.piece_at(rook_sq, rc) == ROOK && rc == b.side) {
                uint64_t path = (1ULL << (king_sq + 1)) | (1ULL << (king_sq + 2));
                if ((all & path) == 0) moves.push_back({king_sq, king_sq + 2, NONE});
            }
        }
        if (b.castling[b.side][1]) {
            int rook_sq = (b.side == WHITE) ? 0 : 56;
            Color rc = WHITE;
            if (b.piece_at(rook_sq, rc) == ROOK && rc == b.side) {
                uint64_t path = (1ULL << (king_sq - 1)) | (1ULL << (king_sq - 2)) | (1ULL << (king_sq - 3));
                if ((all & path) == 0) moves.push_back({king_sq, king_sq - 2, NONE});
            }
        }
    }
    return moves;
}

std::string move_to_uci(const Move& m) {
    std::string s = "";
    s += (char)('a' + (m.from % 8));
    s += (char)('1' + (m.from / 8));
    s += (char)('a' + (m.to % 8));
    s += (char)('1' + (m.to / 8));
    return s;
}

int main() {
    Board board;
    board.pieces[WHITE][PAWN] = 0xFF00;
    board.pieces[BLACK][PAWN] = 0xFF000000000000ULL;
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
        auto ai_legal = generate_legal_moves(board);
        if (!ai_legal.empty()) {
            Move best_move = ai_legal[0];
            int best_score = -1000000;
            for (const auto& m : ai_legal) {
                Board temp = board;
                make_move(temp, m);
                int score = evaluate(temp);
                if (score > best_score) {
                    best_score = score;
                    best_move = m;
                }
            }
            std::cout << "Nebula: " << move_to_uci(best_move) << "\n";
            make_move(board, best_move);
        }
    }
    return 0;
}
