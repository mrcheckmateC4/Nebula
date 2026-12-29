#include <iostream>
#include <vector>
#include <string>
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <random>
#include <unordered_map>
#include <chrono>
#include <limits>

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
    uint64_t occupancy() const;
    uint64_t occupancy(Color c) const;
};

struct TTEntry {
    uint64_t key = 0;
    int depth = 0;
    int score = 0;
    int flag = 0;
    Move best_move{0, 0, NONE};
};

enum TTFlag { TT_EXACT = 0, TT_ALPHA = 1, TT_BETA = 2 };

class TranspositionTable {
    std::vector<TTEntry> table;
    size_t mask = 0;
public:
    explicit TranspositionTable(size_t mb = 16) { resize(mb); }
    void resize(size_t mb) {
        size_t entries = (mb * 1024 * 1024) / sizeof(TTEntry);
        size_t pow2 = 1;
        while (pow2 < entries) pow2 <<= 1;
        table.assign(pow2, TTEntry());
        mask = pow2 - 1;
    }
    void clear() { std::fill(table.begin(), table.end(), TTEntry()); }
    TTEntry* probe(uint64_t key) {
        size_t idx = static_cast<size_t>(key) & mask;
        TTEntry* e = &table[idx];
        if (e->key == key) return e;
        return nullptr;
    }
    void store(uint64_t key, int depth, int score, int flag, const Move& mv) {
        size_t idx = static_cast<size_t>(key) & mask;
        TTEntry* e = &table[idx];
        if (e->key == 0 || depth >= e->depth) {
            e->key = key;
            e->depth = depth;
            e->score = score;
            e->flag = flag;
            e->best_move = mv;
        }
    }
};

uint64_t zobrist_table[2][6][64];
uint64_t zobrist_side;
uint64_t zobrist_castling[16];
uint64_t zobrist_ep[8];

inline int ctzll(uint64_t v) {
    if (v == 0) return -1;
#ifdef _MSC_VER
    unsigned long idx;
    _BitScanForward64(&idx, v);
    return static_cast<int>(idx);
#else
    return __builtin_ctzll(v);
#endif
}

inline int popcnt(uint64_t v) {
#ifdef _MSC_VER
    return static_cast<int>(__popcnt64(v));
#else
    return __builtin_popcountll(v);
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
    zobrist_side = rng();
    for (int i = 0; i < 16; ++i) zobrist_castling[i] = rng();
    for (int i = 0; i < 8; ++i) zobrist_ep[i] = rng();
}

uint64_t compute_hash(const Board& b) {
    uint64_t h = 0;
    for (int c = 0; c < 2; ++c) {
        for (int t = 0; t < 6; ++t) {
            uint64_t p = b.pieces[c][t];
            while (p) {
                int sq = ctzll(p);
                if (sq >= 0) h ^= zobrist_table[c][t][sq];
                p &= (p - 1);
            }
        }
    }
    if (b.side == BLACK) h ^= zobrist_side;
    h ^= zobrist_castling[b.castling_rights & 0xF];
    if (b.en_passant_sq != -1) h ^= zobrist_ep[b.en_passant_sq % 8];
    return h;
}

PieceType Board::piece_at(int sq, Color& out_color) const {
    if (sq < 0 || sq > 63) return NONE;
    uint64_t mask = 1ULL << sq;
    for (int c = 0; c < 2; ++c) {
        for (int t = 0; t < 6; ++t) {
            if (pieces[c][t] & mask) {
                out_color = static_cast<Color>(c);
                return static_cast<PieceType>(t);
            }
        }
    }
    return NONE;
}

uint64_t Board::occupancy() const {
    uint64_t occ = 0;
    for (int c = 0; c < 2; ++c)
        for (int t = 0; t < 6; ++t)
            occ |= pieces[c][t];
    return occ;
}

uint64_t Board::occupancy(Color c) const {
    uint64_t occ = 0;
    for (int t = 0; t < 6; ++t) occ |= pieces[c][t];
    return occ;
}

int get_material_score(const Board& b) {
    static const int values[] = {100, 320, 330, 500, 900, 20000};
    int score = 0;
    for (int t = 0; t < 6; ++t) {
        int count_w = popcnt(b.pieces[WHITE][t]);
        int count_b = popcnt(b.pieces[BLACK][t]);
        score += (count_w - count_b) * values[t];
    }
    return (b.side == WHITE) ? score : -score;
}

int evaluate(const Board& b) {
    return get_material_score(b);
}

int quiesce(const Board& b, int alpha, int beta) {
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
            if (t == NONE) std::cout << "· ";
            else std::cout << piece_glyph(c, t) << " ";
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
    while (!s.empty() && (s.back() == '+' || s.back() == '#' || s.back() == '!' || s.back() == '?')) s.pop_back();
    if (s.empty()) return false;
    if (s == "O-O" || s == "O-O-O") {
        uint64_t kings = b.pieces[b.side][KING];
        if (kings == 0) return false;
        int from = ctzll(kings);
        if (from < 0) return false;
        int to = (s == "O-O") ? from + 2 : from - 2;
        for (const auto& m : legal) if (m.from == from && m.to == to) { out_move = m; return true; }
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
        PieceType moved = b.piece_at(m.from, c);
        if (moved == pt && c == b.side) { out_move = m; return true; }
    }
    return false;
}

bool parse_user_move(const std::string& s, const std::vector<Move>& legal, Move& out_move) {
    if (s.size() < 4u) return false;
    int f1 = s[0] - 'a', r1 = s[1] - '1', f2 = s[2] - 'a', r2 = s[3] - '1';
    if (f1 < 0 || f1 > 7 || r1 < 0 || r1 > 7 || f2 < 0 || f2 > 7 || r2 < 0 || r2 > 7) return false;
    int from = r1 * 8 + f1;
    int to = r2 * 8 + f2;
    PieceType promo = NONE;
    if (s.size() >= 5u) {
        promo = char_to_piece_type(s[4]);
        if (promo == NONE || promo == KING) promo = NONE;
    }
    for (const auto& m : legal) {
        if (m.from == from && m.to == to && m.promotion == promo) {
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
    if (m.promotion != NONE) {
        switch (m.promotion) {
            case QUEEN: s += 'q'; break;
            case ROOK: s += 'r'; break;
            case BISHOP: s += 'b'; break;
            case KNIGHT: s += 'n'; break;
            default: break;
        }
    }
    return s;
}

void make_move(Board& b, const Move& m) {
    Color c = b.side;
    Color moved_color = WHITE;
    PieceType moved = b.piece_at(m.from, moved_color);
    if (moved == NONE || moved_color != c) return;
    if (moved >= 6) return;
    b.history.push_back(move_to_uci(m));
    Color at_c = WHITE;
    PieceType at_t = b.piece_at(m.to, at_c);
    if (at_t != NONE && at_t < 6) b.pieces[at_c][at_t] &= ~(1ULL << m.to);
    if (moved == PAWN && m.to == b.en_passant_sq && b.en_passant_sq != -1) {
        int captured_sq = m.to + (c == WHITE ? -8 : 8);
        if (captured_sq >= 0 && captured_sq < 64) {
            Color cap_c = (c == WHITE ? BLACK : WHITE);
            b.pieces[cap_c][PAWN] &= ~(1ULL << captured_sq);
        }
    }
    b.pieces[c][moved] &= ~(1ULL << m.from);
    if (m.promotion != NONE && m.promotion < 6) {
        b.pieces[c][m.promotion] |= (1ULL << m.to);
    } else {
        b.pieces[c][moved] |= (1ULL << m.to);
    }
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
        if (rook_from >= 0 && rook_from < 64 && rook_to >= 0 && rook_to < 64) {
            b.pieces[c][ROOK] &= ~(1ULL << rook_from);
            b.pieces[c][ROOK] |= (1ULL << rook_to);
        }
    }
    if (moved == KING) b.castling_rights &= (c == WHITE ? 0xC : 0x3);
    if (moved == ROOK) {
        if (m.from == 0) b.castling_rights &= 0xE;
        else if (m.from == 7) b.castling_rights &= 0xD;
        else if (m.from == 56) b.castling_rights &= 0xB;
        else if (m.from == 63) b.castling_rights &= 0x7;
    }
    b.side = (b.side == WHITE) ? BLACK : WHITE;
    b.zobrist_key = compute_hash(b);
    b.pos_counts[b.zobrist_key]++;
}

constexpr uint64_t FILE_A = 0x0101010101010101ULL;
constexpr uint64_t FILE_H = 0x8080808080808080ULL;

inline uint64_t shift_n(uint64_t b) { return b << 8; }
inline uint64_t shift_s(uint64_t b) { return b >> 8; }
inline uint64_t shift_e(uint64_t b) { return (b & ~FILE_H) << 1; }
inline uint64_t shift_w(uint64_t b) { return (b & ~FILE_A) >> 1; }
inline uint64_t shift_ne(uint64_t b) { return (b & ~FILE_H) << 9; }
inline uint64_t shift_nw(uint64_t b) { return (b & ~FILE_A) << 7; }
inline uint64_t shift_se(uint64_t b) { return (b & ~FILE_H) >> 7; }
inline uint64_t shift_sw(uint64_t b) { return (b & ~FILE_A) >> 9; }

uint64_t knight_attacks(int sq) {
    uint64_t b = 1ULL << sq;
    return shift_n(shift_n(shift_e(b))) | shift_n(shift_n(shift_w(b))) |
           shift_s(shift_s(shift_e(b))) | shift_s(shift_s(shift_w(b))) |
           shift_e(shift_e(shift_n(b))) | shift_e(shift_e(shift_s(b))) |
           shift_w(shift_w(shift_n(b))) | shift_w(shift_w(shift_s(b)));
}

uint64_t king_attacks(int sq) {
    uint64_t b = 1ULL << sq;
    return shift_n(b) | shift_s(b) | shift_e(b) | shift_w(b) |
           shift_ne(b) | shift_nw(b) | shift_se(b) | shift_sw(b);
}

uint64_t sliding_attacks(int sq, uint64_t occ, int dir) {
    uint64_t attacks = 0;
    uint64_t b = 1ULL << sq;
    while (true) {
        uint64_t next = 0;
        if (dir == 0) next = shift_n(b);
        else if (dir == 1) next = shift_s(b);
        else if (dir == 2) next = shift_e(b);
        else if (dir == 3) next = shift_w(b);
        else if (dir == 4) next = shift_ne(b);
        else if (dir == 5) next = shift_nw(b);
        else if (dir == 6) next = shift_se(b);
        else if (dir == 7) next = shift_sw(b);
        if (!next) break;
        attacks |= next;
        if (next & occ) break;
        b = next;
    }
    return attacks;
}

uint64_t bishop_attacks(int sq, uint64_t occ) {
    return sliding_attacks(sq, occ, 4) | sliding_attacks(sq, occ, 5) | sliding_attacks(sq, occ, 6) | sliding_attacks(sq, occ, 7);
}

uint64_t rook_attacks(int sq, uint64_t occ) {
    return sliding_attacks(sq, occ, 0) | sliding_attacks(sq, occ, 1) | sliding_attacks(sq, occ, 2) | sliding_attacks(sq, occ, 3);
}

uint64_t queen_attacks(int sq, uint64_t occ) {
    return rook_attacks(sq, occ) | bishop_attacks(sq, occ);
}

bool is_square_attacked(const Board& b, int sq, Color by);

void add_pawn_moves(const Board& b, Color c, int sq, uint64_t occ, uint64_t opp, std::vector<Move>& moves) {
    int forward = (c == WHITE) ? 8 : -8;
    int start_rank = (c == WHITE) ? 1 : 6;
    int promo_rank = (c == WHITE) ? 7 : 0;
    int to = sq + forward;
    if (to >= 0 && to < 64 && !(occ & (1ULL << to))) {
        if (to / 8 == promo_rank) {
            moves.push_back({sq, to, QUEEN}); moves.push_back({sq, to, ROOK});
            moves.push_back({sq, to, BISHOP}); moves.push_back({sq, to, KNIGHT});
        } else {
            moves.push_back({sq, to, NONE});
            int to2 = sq + 2 * forward;
            if (sq / 8 == start_rank && to2 >= 0 && to2 < 64 && !(occ & (1ULL << to2))) moves.push_back({sq, to2, NONE});
        }
    }
    uint64_t pawn = 1ULL << sq;
    uint64_t attacks = (c == WHITE) ? (shift_ne(pawn) | shift_nw(pawn)) : (shift_se(pawn) | shift_sw(pawn));
    uint64_t ep_mask = 0;
    if (b.en_passant_sq != -1) ep_mask = (1ULL << b.en_passant_sq);
    attacks &= (opp | ep_mask);
    while (attacks) {
        int target = ctzll(attacks);
        if (target < 0) break;
        if (target / 8 == promo_rank) {
            moves.push_back({sq, target, QUEEN}); moves.push_back({sq, target, ROOK});
            moves.push_back({sq, target, BISHOP}); moves.push_back({sq, target, KNIGHT});
        } else {
            moves.push_back({sq, target, NONE});
        }
        attacks &= attacks - 1;
    }
}

void add_knight_moves(int sq, uint64_t own, std::vector<Move>& moves) {
    uint64_t attacks = knight_attacks(sq) & ~own;
    while (attacks) {
        int to = ctzll(attacks);
        if (to < 0) break;
        moves.push_back({sq, to, NONE});
        attacks &= attacks - 1;
    }
}

void add_bishop_moves(int sq, uint64_t occ, uint64_t own, std::vector<Move>& moves) {
    uint64_t attacks = bishop_attacks(sq, occ) & ~own;
    while (attacks) {
        int to = ctzll(attacks);
        if (to < 0) break;
        moves.push_back({sq, to, NONE});
        attacks &= attacks - 1;
    }
}

void add_rook_moves(int sq, uint64_t occ, uint64_t own, std::vector<Move>& moves) {
    uint64_t attacks = rook_attacks(sq, occ) & ~own;
    while (attacks) {
        int to = ctzll(attacks);
        if (to < 0) break;
        moves.push_back({sq, to, NONE});
        attacks &= attacks - 1;
    }
}

void add_queen_moves(int sq, uint64_t occ, uint64_t own, std::vector<Move>& moves) {
    uint64_t attacks = queen_attacks(sq, occ) & ~own;
    while (attacks) {
        int to = ctzll(attacks);
        if (to < 0) break;
        moves.push_back({sq, to, NONE});
        attacks &= attacks - 1;
    }
}

void add_king_moves(const Board& b, Color c, int sq, uint64_t own, std::vector<Move>& moves) {
    uint64_t attacks = king_attacks(sq) & ~own;
    while (attacks) {
        int to = ctzll(attacks);
        if (to < 0) break;
        moves.push_back({sq, to, NONE});
        attacks &= attacks - 1;
    }
    uint64_t occ = b.occupancy();
    if (c == WHITE) {
        if ((b.castling_rights & 1) && sq == 4 && !(occ & 0x6ULL) && !(is_square_attacked(b, 4, BLACK)) && !(is_square_attacked(b, 5, BLACK)) && !(is_square_attacked(b, 6, BLACK))) moves.push_back({sq, sq + 2, NONE});
        if ((b.castling_rights & 2) && sq == 4 && !(occ & 0x70ULL) && !(is_square_attacked(b, 4, BLACK)) && !(is_square_attacked(b, 3, BLACK)) && !(is_square_attacked(b, 2, BLACK))) moves.push_back({sq, sq - 2, NONE});
    } else {
        if ((b.castling_rights & 4) && sq == 60 && !(occ & (0x6ULL << 56)) && !(is_square_attacked(b, 60, WHITE)) && !(is_square_attacked(b, 61, WHITE)) && !(is_square_attacked(b, 62, WHITE))) moves.push_back({sq, sq + 2, NONE});
        if ((b.castling_rights & 8) && sq == 60 && !(occ & (0x70ULL << 56)) && !(is_square_attacked(b, 60, WHITE)) && !(is_square_attacked(b, 59, WHITE)) && !(is_square_attacked(b, 58, WHITE))) moves.push_back({sq, sq - 2, NONE});
    }
}

std::vector<Move> generate_legal_moves(const Board& b) {
    std::vector<Move> moves;
    Color c = b.side;
    uint64_t own = b.occupancy(c);
    uint64_t opp = b.occupancy(c == WHITE ? BLACK : WHITE);
    uint64_t occ = own | opp;
    for (int t = 0; t < 6; ++t) {
        uint64_t pieces = b.pieces[c][t];
        while (pieces) {
            int sq = ctzll(pieces);
            if (sq < 0) break;
            if (t == PAWN) add_pawn_moves(b, c, sq, occ, opp, moves);
            else if (t == KNIGHT) add_knight_moves(sq, own, moves);
            else if (t == BISHOP) add_bishop_moves(sq, occ, own, moves);
            else if (t == ROOK) add_rook_moves(sq, occ, own, moves);
            else if (t == QUEEN) add_queen_moves(sq, occ, own, moves);
            else if (t == KING) add_king_moves(b, c, sq, own, moves);
            pieces &= pieces - 1;
        }
    }
    std::vector<Move> legal;
    for (const auto& m : moves) {
        Board temp = b;
        make_move(temp, m);
        uint64_t king_sq = temp.pieces[c][KING];
        if (king_sq && !is_square_attacked(temp, ctzll(king_sq), c == WHITE ? BLACK : WHITE)) {
            legal.push_back(m);
        }
    }
    return legal;
}

bool is_square_attacked(const Board& b, int sq, Color by) {
    if (sq < 0 || sq > 63) return false;
    uint64_t occ = b.occupancy();
    uint64_t pawns = b.pieces[by][PAWN];
    if (by == WHITE) {
        if (shift_sw(1ULL << sq) & pawns) return true;
        if (shift_se(1ULL << sq) & pawns) return true;
    } else {
        if (shift_nw(1ULL << sq) & pawns) return true;
        if (shift_ne(1ULL << sq) & pawns) return true;
    }
    if (knight_attacks(sq) & b.pieces[by][KNIGHT]) return true;
    if (king_attacks(sq) & b.pieces[by][KING]) return true;
    if (bishop_attacks(sq, occ) & (b.pieces[by][BISHOP] | b.pieces[by][QUEEN])) return true;
    if (rook_attacks(sq, occ) & (b.pieces[by][ROOK] | b.pieces[by][QUEEN])) return true;
    return false;
}

bool is_check(const Board& b) {
    Color opp = (b.side == WHITE) ? BLACK : WHITE;
    uint64_t king_sq = b.pieces[b.side][KING];
    if (!king_sq) return false;
    int ksq = ctzll(king_sq);
    if (ksq < 0) return false;
    return is_square_attacked(b, ksq, opp);
}

bool is_threefold_repetition(const Board& b) {
    auto it = b.pos_counts.find(b.zobrist_key);
    return it != b.pos_counts.end() && it->second >= 3;
}

int alpha_beta(Board& b, int depth, int alpha, int beta, TranspositionTable& tt, int ply = 0) {
    if (depth <= 0) return quiesce(b, alpha, beta);
    TTEntry* entry = tt.probe(b.zobrist_key);
    if (entry && entry->depth >= depth) {
        if (entry->flag == TT_EXACT) return entry->score;
        if (entry->flag == TT_ALPHA && entry->score <= alpha) return alpha;
        if (entry->flag == TT_BETA && entry->score >= beta) return beta;
    }
    std::vector<Move> moves = generate_legal_moves(b);
    if (moves.empty()) {
        return is_check(b) ? -20000 + ply : 0;
    }
    Move best_move{0, 0, NONE};
    int best_score = -2000000;
    int original_alpha = alpha;
    for (const auto& m : moves) {
        Board temp = b;
        make_move(temp, m);
        int score = -alpha_beta(temp, depth - 1, -beta, -alpha, tt, ply + 1);
        if (score > best_score) {
            best_score = score;
            best_move = m;
        }
        if (score > alpha) alpha = score;
        if (alpha >= beta) break;
    }
    int flag = TT_EXACT;
    if (best_score <= original_alpha) flag = TT_ALPHA;
    else if (best_score >= beta) flag = TT_BETA;
    tt.store(b.zobrist_key, depth, best_score, flag, best_move);
    return best_score;
}

Move find_best_move(Board& b, TranspositionTable& tt, int max_depth = 4) {
    std::vector<Move> moves = generate_legal_moves(b);
    if (moves.empty()) return Move{0, 0, NONE};
    Move best_move = moves[0];
    int best_score = -2000000;
    for (int depth = 1; depth <= max_depth; ++depth) {
        int alpha = -2000000;
        int beta = 2000000;
        for (const auto& m : moves) {
            Board temp = b;
            make_move(temp, m);
            int score = -alpha_beta(temp, depth - 1, -beta, -alpha, tt);
            if (score > best_score) {
                best_score = score;
                best_move = m;
            }
            if (score > alpha) alpha = score;
        }
    }
    return best_move;
}

int main() {
    init_zobrist();
    TranspositionTable tt(16);
    Board board;
    board.pieces[WHITE][PAWN] = 0xFF00;
    board.pieces[BLACK][PAWN] = 0xFF00000000000000ULL;
    board.pieces[WHITE][ROOK] = 0x81;
    board.pieces[BLACK][ROOK] = 0x8100000000000000ULL;
    board.pieces[WHITE][KNIGHT] = 0x42;
    board.pieces[BLACK][KNIGHT] = 0x4200000000000000ULL;
    board.pieces[WHITE][BISHOP] = 0x24;
    board.pieces[BLACK][BISHOP] = 0x2400000000000000ULL;
    board.pieces[WHITE][QUEEN] = 0x08;
    board.pieces[BLACK][QUEEN] = 0x0800000000000000ULL;
    board.pieces[WHITE][KING] = 0x10;
    board.pieces[BLACK][KING] = 0x1000000000000000ULL;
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
        if (is_threefold_repetition(board)) { std::cout << "Draw by threefold repetition!\n"; break; }
        Move ai_move = find_best_move(board, tt, 4);
        if (ai_move.from != ai_move.to) {
            std::cout << "Nebula: " << move_to_uci(ai_move) << "\n";
            make_move(board, ai_move);
            board.print();
            if (is_check(board)) std::cout << "Check!\n";
            if (is_threefold_repetition(board)) { std::cout << "Draw by threefold repetition!\n"; break; }
        }
    }
    return 0;
}
