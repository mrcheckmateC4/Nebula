#include <iostream>
#include <vector>
#include <string>
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <random>
#include <chrono>
#include <array>
#include <cmath>
#include <limits>
#include <cstdlib>

#ifdef _MSC_VER
#include <intrin.h>
#endif

enum Color { WHITE, BLACK };
enum PieceType { PAWN, KNIGHT, BISHOP, ROOK, QUEEN, KING, NONE };

struct Move {
    int from = 0;
    int to = 0;
    PieceType promotion = NONE;
    int score = 0;
};

struct Board {
    uint64_t pieces[2][6] = {};
    Color side = WHITE;
    int en_passant_sq = -1;
    uint8_t castling_rights = 0xF;
    uint64_t zobrist_key = 0;
    int ply = 0;

    void print() const;
    PieceType piece_at(int sq, Color* out_color = nullptr) const;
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
            e->key = key; e->depth = depth; e->score = score;
            e->flag = flag; e->best_move = mv;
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
    for (int c = 0; c < 2; ++c)
        for (int t = 0; t < 6; ++t)
            for (int i = 0; i < 64; ++i)
                zobrist_table[c][t][i] = rng();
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
                h ^= zobrist_table[c][t][sq];
                p &= (p - 1);
            }
        }
    }
    if (b.side == BLACK) h ^= zobrist_side;
    h ^= zobrist_castling[b.castling_rights & 0xF];
    if (b.en_passant_sq >= 0 && b.en_passant_sq < 64) {
        h ^= zobrist_ep[b.en_passant_sq % 8];
    }
    return h;
}

PieceType Board::piece_at(int sq, Color* out_color) const {
    if (sq < 0 || sq > 63) return NONE;
    uint64_t mask = 1ULL << sq;
    for (int c = 0; c < 2; ++c) {
        for (int t = 0; t < 6; ++t) {
            if (pieces[c][t] & mask) {
                if (out_color) *out_color = static_cast<Color>(c);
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

static const int PST_MG[6][64] = {
    {0,0,0,0,0,0,0,0, 50,50,50,50,50,50,50,50, 10,10,20,30,30,20,10,10, 5,5,10,25,25,10,5,5, 0,0,0,20,20,0,0,0, 5,-5,-10,0,0,-10,-5,5, 5,10,10,-20,-20,10,10,5, 0,0,0,0,0,0,0,0},
    {-50,-40,-30,-30,-30,-30,-40,-50, -40,-20,0,0,0,0,-20,-40, -30,0,10,15,15,10,0,-30, -30,5,15,20,20,15,5,-30, -30,0,15,20,20,15,0,-30, -30,5,10,15,15,10,5,-30, -40,-20,0,5,5,0,-20,-40, -50,-40,-30,-30,-30,-30,-40,-50},
    {-20,-10,-10,-10,-10,-10,-10,-20, -10,0,0,0,0,0,0,-10, -10,0,5,10,10,5,0,-10, -10,5,5,10,10,5,5,-10, -10,0,10,10,10,10,0,-10, -10,10,10,10,10,10,10,-10, -10,5,0,0,0,0,5,-10, -20,-10,-10,-10,-10,-10,-10,-20},
    {0,0,0,0,0,0,0,0, 5,10,10,10,10,10,10,5, -5,0,0,0,0,0,0,-5, -5,0,0,0,0,0,0,-5, -5,0,0,0,0,0,0,-5, -5,0,0,0,0,0,0,-5, 5,10,10,10,10,10,10,5, 0,0,0,0,0,0,0,0},
    {-20,-10,-10,-5,-5,-10,-10,-20, -10,0,0,0,0,0,0,-10, -10,0,5,5,5,5,0,-10, -5,0,5,5,5,5,0,-5, 0,0,5,5,5,5,0,-5, -10,5,5,5,5,5,0,-10, -10,0,5,0,0,0,0,-10, -20,-10,-10,-5,-5,-10,-10,-20},
    {-30,-40,-40,-50,-50,-40,-40,-30, -30,-40,-40,-50,-50,-40,-40,-30, -30,-40,-40,-50,-50,-40,-40,-30, -30,-40,-40,-50,-50,-40,-40,-30, -20,-30,-30,-40,-40,-30,-30,-20, -10,-20,-20,-20,-20,-20,-20,-10, 20,20,0,0,0,0,20,20, 20,30,10,0,0,10,30,20}
};

int evaluate(const Board& b) {
    static const int values[] = {100, 320, 330, 500, 900, 20000};
    int score = 0;
    for (int t = 0; t < 6; ++t) {
        score += (popcnt(b.pieces[WHITE][t]) - popcnt(b.pieces[BLACK][t])) * values[t];
        uint64_t wp = b.pieces[WHITE][t];
        while (wp) { int sq = ctzll(wp); score += PST_MG[t][sq]; wp &= wp - 1; }
        uint64_t bp = b.pieces[BLACK][t];
        while (bp) { int sq = ctzll(bp); score -= PST_MG[t][63 - sq]; bp &= bp - 1; }
    }
    return (b.side == WHITE) ? score : -score;
}

constexpr int INF = 2000000;
constexpr int MATE_SCORE = 100000;

int quiesce(const Board& b, int alpha, int beta) {
    int stand_pat = evaluate(b);
    if (stand_pat >= beta) return beta;
    if (alpha < stand_pat) alpha = stand_pat;
    return alpha;
}

const char* piece_glyph(Color c, PieceType t) {
    if (c == WHITE) {
        switch (t) {
            case PAWN: return "♙"; case KNIGHT: return "♘"; case BISHOP: return "♗";
            case ROOK: return "♖"; case QUEEN: return "♕"; case KING: return "♔";
            default: return "·";
        }
    }
    switch (t) {
        case PAWN: return "♟"; case KNIGHT: return "♞"; case BISHOP: return "♝";
        case ROOK: return "♜"; case QUEEN: return "♛"; case KING: return "♚";
        default: return "·";
    }
}

void Board::print() const {
    for (int r = 7; r >= 0; --r) {
        std::cout << r + 1 << " ";
        for (int f = 0; f < 8; ++f) {
            Color c = WHITE;
            PieceType t = piece_at(r * 8 + f, &c);
            std::cout << (t == NONE ? "· " : std::string(piece_glyph(c, t)) + " ");
        }
        std::cout << "\n";
    }
    std::cout << "  a b c d e f g h\n";
}

std::string trim(const std::string& s) {
    size_t f = s.find_first_not_of(" \t\r\n");
    if (f == std::string::npos) return "";
    return s.substr(f, s.find_last_not_of(" \t\r\n") - f + 1);
}

PieceType char_to_piece_type(char ch) {
    switch (std::tolower(static_cast<unsigned char>(ch))) {
        case 'p': return PAWN; case 'n': return KNIGHT; case 'b': return BISHOP;
        case 'r': return ROOK; case 'q': return QUEEN; case 'k': return KING;
        default: return NONE;
    }
}

bool parse_san(const std::string& raw, const Board& b, const std::vector<Move>& legal, Move& out_move) {
    std::string s = trim(raw);
    while (!s.empty() && (s.back() == '+' || s.back() == '#' || s.back() == '!' || s.back() == '?')) s.pop_back();
    if (s == "O-O" || s == "O-O-O") {
        int from = (b.side == WHITE) ? 4 : 60;
        int to = (s == "O-O") ? from + 2 : from - 2;
        for (const auto& m : legal) if (m.from == from && m.to == to) { out_move = m; return true; }
        return false;
    }
    size_t i = 0;
    PieceType pt = PAWN;
    if (i < s.size() && (s[i] == 'K' || s[i] == 'Q' || s[i] == 'R' || s[i] == 'B' || s[i] == 'N')) pt = char_to_piece_type(s[i++]);
    if (i < s.size() && s[i] == 'x') ++i;
    if (i + 1 >= s.size()) return false;
    if (s[i] < 'a' || s[i] > 'h' || s[i+1] < '1' || s[i+1] > '8') return false;
    int to = (s[i + 1] - '1') * 8 + (s[i] - 'a');
    for (const auto& m : legal) {
        Color c = WHITE;
        if (m.to == to && b.piece_at(m.from, &c) == pt && c == b.side) { out_move = m; return true; }
    }
    return false;
}

bool parse_user_move(const std::string& s, const std::vector<Move>& legal, Move& out_move) {
    if (s.size() < 4u) return false;
    char c0 = s[0], c1 = s[1], c2 = s[2], c3 = s[3];
    if (c0 < 'a' || c0 > 'h' || c1 < '1' || c1 > '8' || c2 < 'a' || c2 > 'h' || c3 < '1' || c3 > '8') return false;
    int from = (c1 - '1') * 8 + (c0 - 'a');
    int to = (c3 - '1') * 8 + (c2 - 'a');
    PieceType promo = NONE;
    if (s.size() >= 5u) {
        promo = char_to_piece_type(s[4]);
        if (promo == PAWN || promo == KING || promo == NONE) promo = NONE;
    }
    for (const auto& m : legal) {
        if (m.from == from && m.to == to && (promo == NONE || m.promotion == promo)) {
            out_move = m; return true;
        }
    }
    return false;
}

std::string move_to_uci(const Move& m) {
    std::string s = "";
    s += (char)('a' + (m.from % 8)); s += (char)('1' + (m.from / 8));
    s += (char)('a' + (m.to % 8)); s += (char)('1' + (m.to / 8));
    if (m.promotion != NONE) {
        const char p[] = {'p', 'n', 'b', 'r', 'q', 'k'};
        s += p[m.promotion];
    }
    return s;
}

void make_move(Board& b, const Move& m) {
    Color mover_color = b.side;
    Color opponent_color = (mover_color == WHITE ? BLACK : WHITE);
    Color temp_color = WHITE;
    PieceType moved = b.piece_at(m.from, &temp_color);
    if (moved == NONE || moved >= 6) return;
    PieceType captured = b.piece_at(m.to, &temp_color);
    if (captured != NONE) b.pieces[opponent_color][captured] &= ~(1ULL << m.to);
    if (moved == PAWN && m.to == b.en_passant_sq) {
        int ep_capture_sq = m.to + (mover_color == WHITE ? -8 : 8);
        if (ep_capture_sq >= 0 && ep_capture_sq < 64) b.pieces[opponent_color][PAWN] &= ~(1ULL << ep_capture_sq);
    }
    b.pieces[mover_color][moved] &= ~(1ULL << m.from);
    PieceType promo_idx = (m.promotion != NONE && m.promotion < KING) ? m.promotion : moved;
    if (promo_idx >= 6) promo_idx = PAWN;
    b.pieces[mover_color][promo_idx] |= (1ULL << m.to);
    if (moved == KING && std::abs(m.from - m.to) == 2) {
        int r_from = (m.to > m.from) ? (mover_color == WHITE ? 7 : 63) : (mover_color == WHITE ? 0 : 56);
        int r_to = (m.to > m.from) ? (mover_color == WHITE ? 5 : 61) : (mover_color == WHITE ? 3 : 59);
        b.pieces[mover_color][ROOK] &= ~(1ULL << r_from);
        b.pieces[mover_color][ROOK] |= (1ULL << r_to);
    }
    b.en_passant_sq = (moved == PAWN && std::abs(m.from - m.to) == 16) ? (m.from + m.to) / 2 : -1;
    b.castling_rights &= (mover_color == WHITE ? 0xC : 0x3);
    b.side = opponent_color;
    b.ply++;
    b.zobrist_key = compute_hash(b);
}

constexpr uint64_t FILE_A = 0x0101010101010101ULL, FILE_H = 0x8080808080808080ULL;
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
    return shift_n(shift_n(shift_e(b))) | shift_n(shift_n(shift_w(b))) | shift_s(shift_s(shift_e(b))) | shift_s(shift_s(shift_w(b))) |
           shift_e(shift_e(shift_n(b))) | shift_e(shift_e(shift_s(b))) | shift_w(shift_w(shift_n(b))) | shift_w(shift_w(shift_s(b)));
}

uint64_t king_attacks(int sq) {
    uint64_t b = 1ULL << sq;
    return shift_n(b) | shift_s(b) | shift_e(b) | shift_w(b) | shift_ne(b) | shift_nw(b) | shift_se(b) | shift_sw(b);
}

uint64_t sliding_attacks(int sq, uint64_t occ, int dir) {
    uint64_t att = 0, b = 1ULL << sq;
    while (true) {
        if (dir == 0) b = shift_n(b); else if (dir == 1) b = shift_s(b); else if (dir == 2) b = shift_e(b); else if (dir == 3) b = shift_w(b);
        else if (dir == 4) b = shift_ne(b); else if (dir == 5) b = shift_nw(b); else if (dir == 6) b = shift_se(b); else b = shift_sw(b);
        if (!b) break;
        att |= b;
        if (b & occ) break;
    }
    return att;
}

bool is_square_attacked(const Board& b, int sq, Color by) {
    uint64_t occ = b.occupancy();
    uint64_t p = b.pieces[by][PAWN];
    if (by == WHITE && ((shift_sw(1ULL << sq) | shift_se(1ULL << sq)) & p)) return true;
    if (by == BLACK && ((shift_nw(1ULL << sq) | shift_ne(1ULL << sq)) & p)) return true;
    if (knight_attacks(sq) & b.pieces[by][KNIGHT]) return true;
    if (king_attacks(sq) & b.pieces[by][KING]) return true;
    if ((sliding_attacks(sq, occ, 4) | sliding_attacks(sq, occ, 5) | sliding_attacks(sq, occ, 6) | sliding_attacks(sq, occ, 7)) & (b.pieces[by][BISHOP] | b.pieces[by][QUEEN])) return true;
    if ((sliding_attacks(sq, occ, 0) | sliding_attacks(sq, occ, 1) | sliding_attacks(sq, occ, 2) | sliding_attacks(sq, occ, 3)) & (b.pieces[by][ROOK] | b.pieces[by][QUEEN])) return true;
    return false;
}

void add_pawn_moves(const Board& b, Color c, int sq, uint64_t occ, uint64_t opp, std::vector<Move>& m) {
    int f = (c == WHITE ? 8 : -8);
    int target_sq = sq + f;
    if (target_sq >= 0 && target_sq < 64 && !(occ & (1ULL << target_sq))) {
        if (target_sq / 8 == (c == WHITE ? 7 : 0)) {
            for (PieceType p : {QUEEN, ROOK, BISHOP, KNIGHT}) m.push_back({sq, target_sq, p, 0});
        } else {
            m.push_back({sq, target_sq, NONE, 0});
            int double_target = sq + 2 * f;
            if (sq / 8 == (c == WHITE ? 1 : 6) && !(occ & (1ULL << double_target))) m.push_back({sq, double_target, NONE, 0});
        }
    }
    uint64_t att = (c == WHITE ? (shift_ne(1ULL << sq) | shift_nw(1ULL << sq)) : (shift_se(1ULL << sq) | shift_sw(1ULL << sq)));
    att &= (opp | (b.en_passant_sq != -1 ? (1ULL << b.en_passant_sq) : 0));
    while (att) {
        int t = ctzll(att);
        if (t / 8 == (c == WHITE ? 7 : 0)) for (PieceType p : {QUEEN, ROOK, BISHOP, KNIGHT}) m.push_back({sq, t, p, 0});
        else m.push_back({sq, t, NONE, 0});
        att &= att - 1;
    }
}

static const int MVV_LVA[6][6] = {
    {105, 205, 305, 405, 505, 605}, {104, 204, 304, 404, 504, 604}, {103, 203, 303, 403, 503, 603},
    {102, 202, 302, 402, 502, 602}, {101, 201, 301, 401, 501, 601}, {100, 200, 300, 400, 500, 600}
};

Move killer_moves[2][128];
int history_table[2][6][64];

void score_moves(const Board& b, std::vector<Move>& moves, const Move& tt_move, int ply) {
    for (auto& m : moves) {
        if (m.from == tt_move.from && m.to == tt_move.to && m.promotion == tt_move.promotion) {
            m.score = 10000; continue;
        }
        Color enemy = (b.side == WHITE ? BLACK : WHITE);
        PieceType captured = b.piece_at(m.to, &enemy);
        if (captured != NONE) {
            Color own = b.side; PieceType mover = b.piece_at(m.from, &own);
            m.score = MVV_LVA[mover][captured];
        } else if (m.from == killer_moves[0][ply % 128].from && m.to == killer_moves[0][ply % 128].to) m.score = 9000;
        else if (m.from == killer_moves[1][ply % 128].from && m.to == killer_moves[1][ply % 128].to) m.score = 8000;
        else {
            Color own = b.side; PieceType mover = b.piece_at(m.from, &own);
            m.score = history_table[b.side][mover][m.to];
        }
    }
    std::sort(moves.begin(), moves.end(), [](const Move& a, const Move& b) { return a.score > b.score; });
}

std::vector<Move> generate_legal_moves(const Board& b) {
    std::vector<Move> moves, legal;
    uint64_t own = b.occupancy(b.side), opp = b.occupancy(b.side == WHITE ? BLACK : WHITE), occ = own | opp;
    for (int t = 0; t < 6; ++t) {
        uint64_t p = b.pieces[b.side][t];
        while (p) {
            int sq = ctzll(p);
            if (t == PAWN) add_pawn_moves(b, b.side, sq, occ, opp, moves);
            else {
                uint64_t att = 0;
                if (t == KNIGHT) att = knight_attacks(sq);
                else if (t == BISHOP) att = sliding_attacks(sq, occ, 4) | sliding_attacks(sq, occ, 5) | sliding_attacks(sq, occ, 6) | sliding_attacks(sq, occ, 7);
                else if (t == ROOK) att = sliding_attacks(sq, occ, 0) | sliding_attacks(sq, occ, 1) | sliding_attacks(sq, occ, 2) | sliding_attacks(sq, occ, 3);
                else if (t == QUEEN) att = (sliding_attacks(sq, occ, 0) | sliding_attacks(sq, occ, 1) | sliding_attacks(sq, occ, 2) | sliding_attacks(sq, occ, 3) | sliding_attacks(sq, occ, 4) | sliding_attacks(sq, occ, 5) | sliding_attacks(sq, occ, 6) | sliding_attacks(sq, occ, 7));
                else if (t == KING) att = king_attacks(sq);
                att &= ~own;
                while (att) { moves.push_back({sq, ctzll(att), NONE, 0}); att &= att - 1; }
            }
            p &= p - 1;
        }
    }
    for (const auto& m : moves) {
        Board temp = b; make_move(temp, m);
        uint64_t king_bb = temp.pieces[b.side][KING];
        if (king_bb != 0) {
            int ksq = ctzll(king_bb);
            if (!is_square_attacked(temp, ksq, b.side == WHITE ? BLACK : WHITE)) legal.push_back(m);
        }
    }
    return legal;
}

int alpha_beta(Board& b, int d, int a, int beta, TranspositionTable& tt, int ply) {
    if (d <= 0) return quiesce(b, a, beta);
    TTEntry* tte = tt.probe(b.zobrist_key);
    Move tt_move = tte ? tte->best_move : Move{0,0,NONE};
    auto moves = generate_legal_moves(b);
    if (moves.empty()) {
        uint64_t king_bb = b.pieces[b.side][KING];
        if (king_bb != 0) {
            int ksq = ctzll(king_bb);
            if (is_square_attacked(b, ksq, b.side == WHITE ? BLACK : WHITE)) return -MATE_SCORE + ply;
        }
        return 0;
    }
    if (d >= 3 && !is_square_attacked(b, ctzll(b.pieces[b.side][KING]), b.side == WHITE ? BLACK : WHITE)) {
        int static_eval = evaluate(b);
        if (static_eval >= beta) {
            int R = 2 + d / 4;
            Board null_b = b;
            int old_ep = null_b.en_passant_sq;
            null_b.side = (b.side == WHITE ? BLACK : WHITE);
            null_b.en_passant_sq = -1;
            null_b.ply++;
            null_b.zobrist_key ^= zobrist_side;
            if (old_ep >= 0 && old_ep < 64) null_b.zobrist_key ^= zobrist_ep[old_ep % 8];
            int null_score = -alpha_beta(null_b, d - R - 1, -beta, -beta + 1, tt, ply + 1);
            if (null_score >= beta) return beta;
        }
    }
    score_moves(b, moves, tt_move, ply);
    Move best_move = moves[0];
    for (size_t i = 0; i < moves.size(); ++i) {
        const auto& m = moves[i];
        Board next = b; make_move(next, m);
        int s = -alpha_beta(next, d - 1, -beta, -a, tt, ply + 1);
        if (s >= beta) {
            Color enemy = (b.side == WHITE ? BLACK : WHITE);
            if (b.piece_at(m.to, &enemy) == NONE) {
                killer_moves[1][ply % 128] = killer_moves[0][ply % 128];
                killer_moves[0][ply % 128] = m;
                Color own = b.side; PieceType mover = b.piece_at(m.from, &own);
                history_table[b.side][mover][m.to] += d * d;
            }
            return beta;
        }
        if (s > a) { a = s; best_move = m; }
    }
    if (tte) tt.store(b.zobrist_key, d, a, TT_EXACT, best_move);
    return a;
}

Move search_best_move(Board& b, TranspositionTable& tt, int max_time_ms) {
    using clock = std::chrono::steady_clock;
    auto start = clock::now();
    auto time_up = [&]() { return std::chrono::duration_cast<std::chrono::milliseconds>(clock::now() - start).count() >= max_time_ms; };
    Move best_move{0, 0, NONE};
    for (int depth = 1; depth <= 64; ++depth) {
        if (time_up()) break;
        int alpha = -INF, beta = INF;
        auto moves = generate_legal_moves(b);
        if (moves.empty()) break;
        TTEntry* tte = tt.probe(b.zobrist_key);
        Move tt_move = tte ? tte->best_move : Move{0,0,NONE};
        score_moves(b, moves, tt_move, b.ply);
        for (const auto& m : moves) {
            Board next = b; make_move(next, m);
            int s = -alpha_beta(next, depth - 1, -beta, -alpha, tt, b.ply + 1);
            if (s > alpha) { alpha = s; best_move = m; }
            if (alpha >= beta) break;
        }
    }
    return best_move;
}

int main() {
    init_zobrist();
    Board b;
    b.pieces[WHITE][PAWN] = 0xFF00; b.pieces[BLACK][PAWN] = 0xFF00000000000000ULL;
    b.pieces[WHITE][ROOK] = 0x81; b.pieces[BLACK][ROOK] = 0x8100000000000000ULL;
    b.pieces[WHITE][KNIGHT] = 0x42; b.pieces[BLACK][KNIGHT] = 0x4200000000000000ULL;
    b.pieces[WHITE][BISHOP] = 0x24; b.pieces[BLACK][BISHOP] = 0x2400000000000000ULL;
    b.pieces[WHITE][QUEEN] = 0x08; b.pieces[BLACK][QUEEN] = 0x0800000000000000ULL;
    b.pieces[WHITE][KING] = 0x10; b.pieces[BLACK][KING] = 0x1000000000000000ULL;
    TranspositionTable tt;
    std::string line;
    while (std::getline(std::cin, line)) {
        if (line == "quit") break;
        auto legal = generate_legal_moves(b);
        Move m;
        if (parse_san(line, b, legal, m) || parse_user_move(line, legal, m)) {
            make_move(b, m);
            b.print();
            Move best = search_best_move(b, tt, 1000);
            if (best.from != best.to) {
                std::cout << "Nebula: " << move_to_uci(best) << "\n";
                make_move(b, best);
                b.print();
            }
        }
    }
    return 0;
}
