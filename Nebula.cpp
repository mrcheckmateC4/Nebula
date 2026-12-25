#include <iostream>
#include <vector>
#include <string>
#include <algorithm>
#include <cctype>
#include <cstdint>

enum Color { WHITE, BLACK };
enum PieceType { PAWN, KNIGHT, BISHOP, ROOK, QUEEN, KING, NONE };

struct Move {
    int from, to;
    PieceType promotion;
};

struct Board {
    uint64_t pieces[2][6] = {};
    Color side = WHITE;

    void print() const;
    PieceType piece_at(int sq, Color& out_color) const;
};

PieceType Board::piece_at(int sq, Color& out_color) const {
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

const char* piece_glyph(Color c, PieceType t) {
    if (c == WHITE) {
        switch (t) {
            case PAWN: return "♙"; case KNIGHT: return "♘"; case BISHOP: return "♗";
            case ROOK: return "♖"; case QUEEN: return "♕"; case KING: return "♔";
            default: return "·";
        }
    } else {
        switch (t) {
            case PAWN: return "♟"; case KNIGHT: return "♞"; case BISHOP: return "♝";
            case ROOK: return "♜"; case QUEEN: return "♛"; case KING: return "♚";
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
            std::cout << (t == NONE ? "· " : std::string(piece_glyph(c, t)) + " ");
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
        case 'p': return PAWN; case 'n': return KNIGHT; case 'b': return BISHOP;
        case 'r': return ROOK; case 'q': return QUEEN; case 'k': return KING;
        default: return NONE;
    }
}

PieceType char_to_promo(char ch) {
    switch (std::tolower(static_cast<unsigned char>(ch))) {
        case 'n': return KNIGHT; case 'b': return BISHOP; case 'r': return ROOK; case 'q': return QUEEN;
        default: return NONE;
    }
}

bool parse_san(const std::string& raw, const Board& b, const std::vector<Move>& legal, Move& out_move) {
    std::string s = trim(raw);
    while (!s.empty() && (s.back() == '+' || s.back() == '#' || s.back() == '!' || s.back() == '?')) {
        s.pop_back();
    }
    if (s.empty()) return false;
    size_t i = 0;
    PieceType pt = PAWN;
    if (i < s.size() && (s[i] == 'K' || s[i] == 'Q' || s[i] == 'R' || s[i] == 'B' || s[i] == 'N')) {
        pt = char_to_piece_type(s[i]);
        ++i;
    }
    if (i + 1 >= s.size()) return false;
    int to = (s[i + 1] - '1') * 8 + (s[i] - 'a');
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
    if (s.size() < 4) return false;
    int f1 = s[0] - 'a', r1 = s[1] - '1', f2 = s[2] - 'a', r2 = s[3] - '1';
    if (f1 < 0 || f1 > 7 || r1 < 0 || r1 > 7 || f2 < 0 || f2 > 7 || r2 < 0 || r2 > 7) return false;
    int from = r1 * 8 + f1, to = r2 * 8 + f2;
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
    b.pieces[c][moved] &= ~(1ULL << m.from);
    b.pieces[c][moved] |= (1ULL << m.to);
    b.side = (b.side == WHITE) ? BLACK : WHITE;
}

std::vector<Move> generate_legal_moves(const Board& b) {
    std::vector<Move> moves;
    for (int i = 0; i < 64; ++i) {
        Color c;
        if (b.piece_at(i, c) != NONE && c == b.side) {
            for (int j = 0; j < 64; ++j) {
                if (i != j) moves.push_back({i, j, NONE});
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
            Move ai = ai_legal[0];
            std::cout << "Nebula: " << move_to_uci(ai) << "\n";
            make_move(board, ai);
        }
    }
    return 0;
}
