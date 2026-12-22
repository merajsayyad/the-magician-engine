#pragma once

#include "bitboard.hpp"
#include "position.hpp"
#include "types.hpp"

#include <array>
#include <cstddef>

namespace magician {

class MoveList {
public:
    static constexpr std::size_t kMaxMoves = 256;

    void push_back(Move m) noexcept { moves_[size_++] = m; }
    std::size_t size() const noexcept { return size_; }
    bool empty() const noexcept { return size_ == 0; }

    Move operator[](std::size_t i) const noexcept { return moves_[i]; }
    const Move* begin() const noexcept { return moves_.data(); }
    const Move* end() const noexcept { return moves_.data() + size_; }

private:
    std::array<Move, kMaxMoves> moves_{};
    std::size_t size_ = 0;
};

namespace detail {

inline void add_promotions(MoveList& list, Square from, Square to, bool is_capture) noexcept {
    if (is_capture) {
        list.push_back(Move(from, to, MoveFlag::PromoCaptureQueen));
        list.push_back(Move(from, to, MoveFlag::PromoCaptureRook));
        list.push_back(Move(from, to, MoveFlag::PromoCaptureBishop));
        list.push_back(Move(from, to, MoveFlag::PromoCaptureKnight));
    } else {
        list.push_back(Move(from, to, MoveFlag::PromoQueen));
        list.push_back(Move(from, to, MoveFlag::PromoRook));
        list.push_back(Move(from, to, MoveFlag::PromoBishop));
        list.push_back(Move(from, to, MoveFlag::PromoKnight));
    }
}

} // namespace detail

inline void generate_pseudo_legal_moves(const Position& pos, MoveList& list) noexcept {
    const Color us = pos.side_to_move();
    const Color them = ~us;
    const Bitboard us_bb = pos.occupancy(us);
    const Bitboard them_bb = pos.occupancy(them);
    const Bitboard occ = pos.occupancy();
    const Bitboard empty = ~occ;

    // 1. Pawns.
    const Bitboard pawns = pos.pieces(us, PieceType::Pawn);
    const Bitboard promo_rank = (us == Color::White) ? kRank7 : kRank2;
    const int push = (us == Color::White) ? 8 : -8;

    Bitboard non_promo = pawns & ~promo_rank;
    Bitboard promo = pawns & promo_rank;

    // Quiet single pushes (non-promo).
    Bitboard single = (us == Color::White ? (non_promo << 8) : (non_promo >> 8)) & empty;
    Bitboard double_src = (us == Color::White ? (single & (kRank2 << 8)) : (single & (kRank7 >> 8)));
    while (single) {
        const Square to = pop_lsb(single);
        const Square from = static_cast<Square>(sq_index(to) - push);
        list.push_back(Move(from, to, MoveFlag::Quiet));
    }

    // Double pushes.
    Bitboard doubles = (us == Color::White ? (double_src << 8) : (double_src >> 8)) & empty;
    while (doubles) {
        const Square to = pop_lsb(doubles);
        const Square from = static_cast<Square>(sq_index(to) - 2 * push);
        list.push_back(Move(from, to, MoveFlag::DoublePawnPush));
    }

    // Promotion pushes.
    Bitboard promo_push = (us == Color::White ? (promo << 8) : (promo >> 8)) & empty;
    while (promo_push) {
        const Square to = pop_lsb(promo_push);
        const Square from = static_cast<Square>(sq_index(to) - push);
        detail::add_promotions(list, from, to, false);
    }

    // Pawn captures (non-promo).
    Bitboard np_copy = non_promo;
    while (np_copy) {
        const Square from = pop_lsb(np_copy);
        Bitboard caps = pawn_attacks(us, from) & them_bb;
        while (caps) {
            list.push_back(Move(from, pop_lsb(caps), MoveFlag::Capture));
        }
    }

    // Promotion captures.
    Bitboard pr_copy = promo;
    while (pr_copy) {
        const Square from = pop_lsb(pr_copy);
        Bitboard caps = pawn_attacks(us, from) & them_bb;
        while (caps) {
            detail::add_promotions(list, from, pop_lsb(caps), true);
        }
    }

    // En passant captures.
    const Square ep = pos.ep_square();
    if (ep != Square::None) {
        Bitboard ep_attackers = pawn_attacks(them, ep) & pawns;
        while (ep_attackers) {
            list.push_back(Move(pop_lsb(ep_attackers), ep, MoveFlag::EnPassant));
        }
    }

    // 2. Knights.
    Bitboard knights = pos.pieces(us, PieceType::Knight);
    while (knights) {
        const Square from = pop_lsb(knights);
        Bitboard atk = knight_attacks(from) & ~us_bb;
        Bitboard caps = atk & them_bb;
        Bitboard quiets = atk & empty;
        while (caps) list.push_back(Move(from, pop_lsb(caps), MoveFlag::Capture));
        while (quiets) list.push_back(Move(from, pop_lsb(quiets), MoveFlag::Quiet));
    }

    // 3. Bishops.
    Bitboard bishops = pos.pieces(us, PieceType::Bishop);
    while (bishops) {
        const Square from = pop_lsb(bishops);
        Bitboard atk = bishop_attacks(from, occ) & ~us_bb;
        Bitboard caps = atk & them_bb;
        Bitboard quiets = atk & empty;
        while (caps) list.push_back(Move(from, pop_lsb(caps), MoveFlag::Capture));
        while (quiets) list.push_back(Move(from, pop_lsb(quiets), MoveFlag::Quiet));
    }

    // 4. Rooks.
    Bitboard rooks = pos.pieces(us, PieceType::Rook);
    while (rooks) {
        const Square from = pop_lsb(rooks);
        Bitboard atk = rook_attacks(from, occ) & ~us_bb;
        Bitboard caps = atk & them_bb;
        Bitboard quiets = atk & empty;
        while (caps) list.push_back(Move(from, pop_lsb(caps), MoveFlag::Capture));
        while (quiets) list.push_back(Move(from, pop_lsb(quiets), MoveFlag::Quiet));
    }

    // 5. Queens.
    Bitboard queens = pos.pieces(us, PieceType::Queen);
    while (queens) {
        const Square from = pop_lsb(queens);
        Bitboard atk = queen_attacks(from, occ) & ~us_bb;
        Bitboard caps = atk & them_bb;
        Bitboard quiets = atk & empty;
        while (caps) list.push_back(Move(from, pop_lsb(caps), MoveFlag::Capture));
        while (quiets) list.push_back(Move(from, pop_lsb(quiets), MoveFlag::Quiet));
    }

    // 6. King moves & castling.
    const Square ksq = pos.king_square(us);
    if (ksq != Square::None) {
        Bitboard atk = king_attacks(ksq) & ~us_bb;
        Bitboard caps = atk & them_bb;
        Bitboard quiets = atk & empty;
        while (caps) list.push_back(Move(ksq, pop_lsb(caps), MoveFlag::Capture));
        while (quiets) list.push_back(Move(ksq, pop_lsb(quiets), MoveFlag::Quiet));

        const std::uint8_t rights = pos.castling_rights();
        if (us == Color::White) {
            if ((rights & kCastleWK) &&
                pos.piece_on(Square::F1) == Piece::None &&
                pos.piece_on(Square::G1) == Piece::None &&
                !pos.is_square_attacked(Square::E1, them) &&
                !pos.is_square_attacked(Square::F1, them) &&
                !pos.is_square_attacked(Square::G1, them)) {
                list.push_back(Move(Square::E1, Square::G1, MoveFlag::KingCastle));
            }
            if ((rights & kCastleWQ) &&
                pos.piece_on(Square::D1) == Piece::None &&
                pos.piece_on(Square::C1) == Piece::None &&
                pos.piece_on(Square::B1) == Piece::None &&
                !pos.is_square_attacked(Square::E1, them) &&
                !pos.is_square_attacked(Square::D1, them) &&
                !pos.is_square_attacked(Square::C1, them)) {
                list.push_back(Move(Square::E1, Square::C1, MoveFlag::QueenCastle));
            }
        } else {
            if ((rights & kCastleBK) &&
                pos.piece_on(Square::F8) == Piece::None &&
                pos.piece_on(Square::G8) == Piece::None &&
                !pos.is_square_attacked(Square::E8, them) &&
                !pos.is_square_attacked(Square::F8, them) &&
                !pos.is_square_attacked(Square::G8, them)) {
                list.push_back(Move(Square::E8, Square::G8, MoveFlag::KingCastle));
            }
            if ((rights & kCastleBQ) &&
                pos.piece_on(Square::D8) == Piece::None &&
                pos.piece_on(Square::C8) == Piece::None &&
                pos.piece_on(Square::B8) == Piece::None &&
                !pos.is_square_attacked(Square::E8, them) &&
                !pos.is_square_attacked(Square::D8, them) &&
                !pos.is_square_attacked(Square::C8, them)) {
                list.push_back(Move(Square::E8, Square::C8, MoveFlag::QueenCastle));
            }
        }
    }
}

inline void generate_legal_moves(Position& pos, MoveList& legal) noexcept {
    MoveList pseudo;
    generate_pseudo_legal_moves(pos, pseudo);

    const Color us = pos.side_to_move();
    StateInfo st{};
    for (const Move m : pseudo) {
        pos.make_move(m, st);
        if (!pos.in_check(us)) {
            legal.push_back(m);
        }
        pos.unmake_move(m, st);
    }
}

} // namespace magician
