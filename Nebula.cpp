#include <iostream>
#include <string>
#include <vector>
#include <cstdint>
#include <sstream>

typedef uint64_t Bitboard;

enum Color { WHITE, BLACK };
enum PieceType { PAWN, KNIGHT, BISHOP, ROOK, QUEEN, KING, NONE };

struct Board {
    Bitboard pieces[2][6];
    Bitboard occupancy[2];
    Color side;
    int castling; // 1: WK, 2: WQ, 4: BK, 8: BQ
    int en_passant; // square index or -1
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
        if (castling_part != "-") {
            for (char c : castling_part) {
                if (c == 'K') castling |= 1;
                if (c == 'Q') castling |= 2;
                if (c == 'k') castling |= 4;
                if (c == 'q') castling |= 8;
            }
        }
        if (ep_part != "-") {
            en_passant = (ep_part[1] - '1') * 8 + (ep_part[0] - 'a');
        }
        halfmove = std::stoi(half_part);
        fullmove = std::stoi(full_part);
    }
};

int main() {
    Board board;
    std::string line;
    while (std::getline(std::cin, line)) {
        if (line == "uci") {
            std::cout << "id name Nebula\n";
            std::cout << "id author mrcheckmateC4\n";
            std::cout << "uciok\n" << std::flush;
        } else if (line == "isready") {
            std::cout << "readyok\n" << std::flush;
        } else if (line.substr(0, 8) == "position") {
            if (line.find("fen") != std::string::npos) {
                board.set_fen(line.substr(line.find("fen") + 4));
            } else if (line.find("startpos") != std::string::npos) {
                board.set_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
            }
        } else if (line == "quit") {
            break;
        }
    }
    return 0;
}
