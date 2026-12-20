#include <iostream>
#include <string>
#include <vector>
#include <cstdint>
#include <sstream>
#include <algorithm>

typedef uint64_t Bitboard;

enum Color { WHITE, BLACK };
enum PieceType { PAWN, KNIGHT, BISHOP, ROOK, QUEEN, KING, NONE };

struct Move {
    int from, to;
    PieceType promotion;
};

struct Board {
    Bitboard pieces[2][6];
    Bitboard occupancy[2];
    Color side;
    int castling;
    int en_passant;
    int halfmove;
    int fullmove;

    Board() { reset(); }

    void reset() {
        for (int i = 0; i < 2; ++i) {
            occupancy[i] = 0;
            for (int j = 0; j < 6; ++j) pieces[i][j] = 0;
        }
        side = WHITE;
        castling = 0;
        en_passant = -1;
        halfmove = 0;
        fullmove = 1;
    }

    Bitboard get_all() const { return occupancy[WHITE] | occupancy[BLACK]; }

    void set_fen(const std::string& fen) {
        reset();
        std::stringstream ss(fen);
        std::string board_part, side_part, castling_part, ep_part, half_part, full_part;
        ss >> board_part >> side_part >> castling_part >> ep_part >> half_part >> full_part;
        int rank = 7, file = 0;
        for (char c : board_part) {
            if (c == '/') { rank--; file = 0; }
            else if (isdigit(c)) file += (c - '0');
            else {
                Color color = isupper(c) ? WHITE : BLACK;
                PieceType type;
                switch (tolower(c)) {
                    case 'p': type = PAWN; break;
                    case 'n': type = KNIGHT; break;
                    case 'b': type = BISHOP; break;
                    case 'r': type = ROOK; break;
                    case 'q': type = QUEEN; break;
                    case 'k': type = KING; break;
                    default: type = NONE;
                }
                pieces[color][type] |= (1ULL << (rank * 8 + file));
                occupancy[color] |= (1ULL << (rank * 8 + file));
                file++;
            }
        }
        side = (side_part == "w") ? WHITE : BLACK;
        for (char c : castling_part) {
            if (c == 'K') castling |= 1; if (c == 'Q') castling |= 2;
            if (c == 'k') castling |= 4; if (c == 'q') castling |= 8;
        }
        if (ep_part != "-") en_passant = (ep_part[1] - '1') * 8 + (ep_part[0] - 'a');
        halfmove = std::stoi(half_part);
        fullmove = std::stoi(full_part);
    }

    void print() const {
        for (int r = 7; r >= 0; --r) {
            for (int f = 0; f < 8; ++f) {
                int sq = r * 8 + f;
                char p = '.';
                for (int c = 0; c < 2; ++c) {
                    for (int t = 0; t < 6; ++t) {
                        if (pieces[c][t] & (1ULL << sq)) {
                            p = "pnbrqk"[t];
                            if (c == WHITE) p = toupper(p);
                        }
                    }
                }
                std::cout << p << " ";
            }
            std::cout << "\n";
        }
    }
};

std::vector<Move> generate_moves(const Board& b) {
    std::vector<Move> moves;
    Bitboard all = b.get_all();
    int p = (b.side == WHITE) ? 1 : -1;
    for (int i = 0; i < 64; ++i) {
        if (b.pieces[b.side][PAWN] & (1ULL << i)) {
            int target = i + (p * 8);
            if (target >= 0 && target < 64 && !(all & (1ULL << target))) {
                moves.push_back({i, target, NONE});
                if ((b.side == WHITE && i >= 8 && i <= 15) || (b.side == BLACK && i >= 48 && i <= 55)) {
                    int start = (b.side == WHITE) ? 16 : 40;
                    if (!(all & (1ULL << (start + (p * 8))))) moves.push_back({i, start + (p * 8), NONE});
                }
            }
        }
    }
    return moves;
}

int main() {
    Board board;
    board.set_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
    std::string line;
    while (true) {
        board.print();
        std::cout << "Your move (e.g. e2e4): ";
        if (!std::getline(std::cin, line) || line == "quit") break;
        if (line.length() == 4) {
            int from = (line[1] - '1') * 8 + (line[0] - 'a');
            int to = (line[3] - '1') * 8 + (line[2] - 'a');
            auto moves = generate_moves(board);
            bool found = false;
            for (auto& m : moves) {
                if (m.from == from && m.to == to) {
                    board.pieces[board.side][PAWN] &= ~(1ULL << from);
                    board.occupancy[board.side] &= ~(1ULL << from);
                    board.pieces[board.side][PAWN] |= (1ULL << to);
                    board.occupancy[board.side] |= (1ULL << to);
                    board.side = (board.side == WHITE) ? BLACK : WHITE;
                    found = true; break;
                }
            }
            if (!found) std::cout << "Illegal move!\n";
        }
    }
    return 0;
}
