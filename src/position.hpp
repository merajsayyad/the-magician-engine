#pragma once

#include "bitboard.hpp"
#include "types.hpp"

#include <array>
#include <charconv>
#include <cstdint>
#include <string>
#include <string_view>
#include <system_error>

namespace magician {

inline constexpr std::uint8_t kCastleWK = 1U << 0;
inline constexpr std::uint8_t kCastleWQ = 1U << 1;
inline constexpr std::uint8_t kCastleBK = 1U << 2;
inline constexpr std::uint8_t kCastleBQ = 1U << 3;

enum class MoveFlag : std::uint8_t {
    Quiet = 0,
    DoublePawnPush = 1,
    KingCastle = 2,
    QueenCastle = 3,
    Capture = 4,
    EnPassant = 5,
    PromoKnight = 8,
    PromoBishop = 9,
    PromoRook = 10,
    PromoQueen = 11,
    PromoCaptureKnight = 12,
    PromoCaptureBishop = 13,
    PromoCaptureRook = 14,
    PromoCaptureQueen = 15
};

// Compact 16-bit move encoding: from (6) | to (6) | flags (4).
class Move {
public:
    constexpr Move() noexcept = default;

    constexpr Move(Square from, Square to, MoveFlag flag = MoveFlag::Quiet) noexcept
        : data_(static_cast<std::uint16_t>(
              (sq_index(from) & 0x3F) |
              ((sq_index(to) & 0x3F) << 6) |
              ((static_cast<unsigned>(flag) & 0x0F) << 12))) {}

    constexpr Square from() const noexcept {
        return static_cast<Square>(data_ & 0x3F);
    }

    constexpr Square to() const noexcept {
        return static_cast<Square>((data_ >> 6) & 0x3F);
    }

    constexpr MoveFlag flag() const noexcept {
        return static_cast<MoveFlag>((data_ >> 12) & 0x0F);
    }

    constexpr bool is_null() const noexcept {
        return data_ == 0;
    }

    constexpr bool is_capture() const noexcept {
        return (static_cast<std::uint8_t>(flag()) & 0x04U) != 0U;
    }

    constexpr bool is_promotion() const noexcept {
        return (static_cast<std::uint8_t>(flag()) & 0x08U) != 0U;
    }

    constexpr bool is_en_passant() const noexcept {
        return flag() == MoveFlag::EnPassant;
    }

    constexpr bool is_castling() const noexcept {
        return flag() == MoveFlag::KingCastle || flag() == MoveFlag::QueenCastle;
    }

    constexpr PieceType promotion_type() const noexcept {
        if (!is_promotion()) {
            return PieceType::None;
        }
        switch (static_cast<std::uint8_t>(flag()) & 0x03U) {
            case 0: return PieceType::Knight;
            case 1: return PieceType::Bishop;
            case 2: return PieceType::Rook;
            case 3: return PieceType::Queen;
            default: return PieceType::None;
        }
    }

    constexpr std::uint16_t raw() const noexcept { return data_; }
    constexpr bool operator==(const Move& other) const noexcept = default;

    std::string to_uci() const {
        if (is_null()) {
            return "0000";
        }
        std::string s;
        s.reserve(5);
        s.push_back(static_cast<char>('a' + file_of(from())));
        s.push_back(static_cast<char>('1' + rank_of(from())));
        s.push_back(static_cast<char>('a' + file_of(to())));
        s.push_back(static_cast<char>('1' + rank_of(to())));
        if (is_promotion()) {
            switch (promotion_type()) {
                case PieceType::Knight: s.push_back('n'); break;
                case PieceType::Bishop: s.push_back('b'); break;
                case PieceType::Rook:   s.push_back('r'); break;
                case PieceType::Queen:  s.push_back('q'); break;
                default: break;
            }
        }
        return s;
    }

private:
    std::uint16_t data_ = 0;
};

struct StateInfo {
    Piece captured = Piece::None;
    std::uint8_t castling_rights = 0;
    Square ep_square = Square::None;
    std::uint16_t halfmove_clock = 0;
};

namespace detail {

constexpr std::array<std::uint8_t, kSquareCount> make_castling_spoilers() noexcept {
    std::array<std::uint8_t, kSquareCount> sp{};
    for (int i = 0; i < kSquareCount; ++i) {
        sp[i] = 0x0FU;
    }
    sp[sq_index(Square::A1)] &= static_cast<std::uint8_t>(~kCastleWQ);
    sp[sq_index(Square::E1)] &= static_cast<std::uint8_t>(~(kCastleWK | kCastleWQ));
    sp[sq_index(Square::H1)] &= static_cast<std::uint8_t>(~kCastleWK);
    sp[sq_index(Square::A8)] &= static_cast<std::uint8_t>(~kCastleBQ);
    sp[sq_index(Square::E8)] &= static_cast<std::uint8_t>(~(kCastleBK | kCastleBQ));
    sp[sq_index(Square::H8)] &= static_cast<std::uint8_t>(~kCastleBK);
    return sp;
}

inline constexpr auto kCastlingSpoilers = make_castling_spoilers();

} // namespace detail

class Position {
public:
    Position() noexcept = default;

    void clear() noexcept {
        pieces_bb_.fill(0);
        color_bb_.fill(0);
        all_bb_ = 0;
        board_.fill(Piece::None);
        side_to_move_ = Color::White;
        castling_rights_ = 0;
        ep_square_ = Square::None;
        halfmove_clock_ = 0;
        fullmove_number_ = 1;
    }

    Piece piece_on(Square s) const noexcept { return board_[sq_index(s)]; }
    Bitboard pieces(Piece p) const noexcept { return pieces_bb_[static_cast<int>(p)]; }
    Bitboard pieces(Color c, PieceType pt) const noexcept {
        return pieces_bb_[static_cast<int>(make_piece(c, pt))];
    }
    Bitboard occupancy(Color c) const noexcept { return color_bb_[color_index(c)]; }
    Bitboard occupancy() const noexcept { return all_bb_; }
    Color side_to_move() const noexcept { return side_to_move_; }
    std::uint8_t castling_rights() const noexcept { return castling_rights_; }
    Square ep_square() const noexcept { return ep_square_; }
    std::uint16_t halfmove_clock() const noexcept { return halfmove_clock_; }
    std::uint16_t fullmove_number() const noexcept { return fullmove_number_; }

    Square king_square(Color c) const noexcept {
        const Bitboard kbb = pieces(c, PieceType::King);
        return kbb ? lsb(kbb) : Square::None;
    }

    void put_piece(Piece p, Square s) noexcept {
        const Bitboard bb = square_bb(s);
        board_[sq_index(s)] = p;
        pieces_bb_[static_cast<int>(p)] |= bb;
        color_bb_[color_index(piece_color(p))] |= bb;
        all_bb_ |= bb;
    }

    void remove_piece(Square s) noexcept {
        const Piece p = board_[sq_index(s)];
        const Bitboard bb = square_bb(s);
        board_[sq_index(s)] = Piece::None;
        pieces_bb_[static_cast<int>(p)] &= ~bb;
        color_bb_[color_index(piece_color(p))] &= ~bb;
        all_bb_ &= ~bb;
    }

    void move_piece(Square from, Square to) noexcept {
        const Piece p = board_[sq_index(from)];
        const Bitboard from_to = square_bb(from) | square_bb(to);
        board_[sq_index(from)] = Piece::None;
        board_[sq_index(to)] = p;
        pieces_bb_[static_cast<int>(p)] ^= from_to;
        color_bb_[color_index(piece_color(p))] ^= from_to;
        all_bb_ ^= from_to;
    }

    bool is_square_attacked(Square s, Color by) const noexcept {
        if (pawn_attacks(~by, s) & pieces(by, PieceType::Pawn)) {
            return true;
        }
        if (knight_attacks(s) & pieces(by, PieceType::Knight)) {
            return true;
        }
        if (king_attacks(s) & pieces(by, PieceType::King)) {
            return true;
        }
        const Bitboard bishops_queens = pieces(by, PieceType::Bishop) | pieces(by, PieceType::Queen);
        if (bishop_attacks(s, all_bb_) & bishops_queens) {
            return true;
        }
        const Bitboard rooks_queens = pieces(by, PieceType::Rook) | pieces(by, PieceType::Queen);
        if (rook_attacks(s, all_bb_) & rooks_queens) {
            return true;
        }
        return false;
    }

    bool in_check(Color c) const noexcept {
        const Square ksq = king_square(c);
        return ksq != Square::None && is_square_attacked(ksq, ~c);
    }

    void make_move(Move m, StateInfo& st) noexcept {
        st.castling_rights = castling_rights_;
        st.ep_square = ep_square_;
        st.halfmove_clock = halfmove_clock_;
        st.captured = Piece::None;

        const Color us = side_to_move_;
        const Color them = ~us;
        const Square from = m.from();
        const Square to = m.to();
        const MoveFlag flag = m.flag();
        const Piece moving = board_[sq_index(from)];
        const PieceType moving_pt = piece_type(moving);

        ep_square_ = Square::None;
        ++halfmove_clock_;

        if (flag == MoveFlag::EnPassant) {
            const Square cap_sq = static_cast<Square>(
                us == Color::White ? sq_index(to) - 8 : sq_index(to) + 8);
            st.captured = board_[sq_index(cap_sq)];
            remove_piece(cap_sq);
            halfmove_clock_ = 0;
        } else if (m.is_capture()) {
            st.captured = board_[sq_index(to)];
            remove_piece(to);
            halfmove_clock_ = 0;
        }

        move_piece(from, to);

        if (moving_pt == PieceType::Pawn) {
            halfmove_clock_ = 0;
            if (flag == MoveFlag::DoublePawnPush) {
                ep_square_ = static_cast<Square>(
                    us == Color::White ? sq_index(from) + 8 : sq_index(from) - 8);
            }
        }

        if (m.is_promotion()) {
            remove_piece(to);
            put_piece(make_piece(us, m.promotion_type()), to);
        } else if (flag == MoveFlag::KingCastle) {
            if (us == Color::White) {
                move_piece(Square::H1, Square::F1);
            } else {
                move_piece(Square::H8, Square::F8);
            }
        } else if (flag == MoveFlag::QueenCastle) {
            if (us == Color::White) {
                move_piece(Square::A1, Square::D1);
            } else {
                move_piece(Square::A8, Square::D8);
            }
        }

        castling_rights_ &= detail::kCastlingSpoilers[sq_index(from)];
        castling_rights_ &= detail::kCastlingSpoilers[sq_index(to)];

        if (us == Color::Black) {
            ++fullmove_number_;
        }
        side_to_move_ = them;
    }

    void unmake_move(Move m, const StateInfo& st) noexcept {
        const Color them = side_to_move_;
        const Color us = ~them;
        const Square from = m.from();
        const Square to = m.to();
        const MoveFlag flag = m.flag();

        side_to_move_ = us;
        if (us == Color::Black) {
            --fullmove_number_;
        }

        castling_rights_ = st.castling_rights;
        ep_square_ = st.ep_square;
        halfmove_clock_ = st.halfmove_clock;

        if (m.is_promotion()) {
            remove_piece(to);
            put_piece(make_piece(us, PieceType::Pawn), from);
        } else {
            move_piece(to, from);
        }

        if (flag == MoveFlag::KingCastle) {
            if (us == Color::White) {
                move_piece(Square::F1, Square::H1);
            } else {
                move_piece(Square::F8, Square::H8);
            }
        } else if (flag == MoveFlag::QueenCastle) {
            if (us == Color::White) {
                move_piece(Square::D1, Square::A1);
            } else {
                move_piece(Square::D8, Square::A8);
            }
        }

        if (flag == MoveFlag::EnPassant) {
            const Square cap_sq = static_cast<Square>(
                us == Color::White ? sq_index(to) - 8 : sq_index(to) + 8);
            put_piece(st.captured, cap_sq);
        } else if (st.captured != Piece::None) {
            put_piece(st.captured, to);
        }
    }

    bool set_fen(std::string_view fen) noexcept {
        Position tmp;
        tmp.clear();

        auto skip_spaces = [&](std::size_t& idx) {
            while (idx < fen.size() && fen[idx] == ' ') {
                ++idx;
            }
        };

        auto next_token = [&](std::size_t& idx) -> std::string_view {
            skip_spaces(idx);
            const std::size_t start = idx;
            while (idx < fen.size() && fen[idx] != ' ') {
                ++idx;
            }
            return fen.substr(start, idx - start);
        };

        std::size_t idx = 0;
        const std::string_view placement = next_token(idx);
        const std::string_view stm = next_token(idx);
        const std::string_view castle = next_token(idx);
        const std::string_view ep = next_token(idx);
        const std::string_view halfmove = next_token(idx);
        const std::string_view fullmove = next_token(idx);

        skip_spaces(idx);
        if (idx != fen.size() ||
            placement.empty() || stm.empty() || castle.empty() ||
            ep.empty() || halfmove.empty() || fullmove.empty()) {
            return false;
        }

        // 1. Parse piece placement.
        int rank = 7;
        int file = 0;
        int white_kings = 0;
        int black_kings = 0;

        for (char ch : placement) {
            if (ch == '/') {
                if (file != 8 || rank == 0) {
                    return false;
                }
                --rank;
                file = 0;
            } else if (ch >= '1' && ch <= '8') {
                const int empty = ch - '0';
                if (file + empty > 8) {
                    return false;
                }
                file += empty;
            } else {
                if (file >= 8) {
                    return false;
                }
                Piece p = Piece::None;
                switch (ch) {
                    case 'P': p = Piece::WPawn; break;
                    case 'N': p = Piece::WKnight; break;
                    case 'B': p = Piece::WBishop; break;
                    case 'R': p = Piece::WRook; break;
                    case 'Q': p = Piece::WQueen; break;
                    case 'K': p = Piece::WKing; ++white_kings; break;
                    case 'p': p = Piece::BPawn; break;
                    case 'n': p = Piece::BKnight; break;
                    case 'b': p = Piece::BBishop; break;
                    case 'r': p = Piece::BRook; break;
                    case 'q': p = Piece::BQueen; break;
                    case 'k': p = Piece::BKing; ++black_kings; break;
                    default: return false;
                }
                tmp.put_piece(p, make_square(file, rank));
                ++file;
            }
        }

        if (rank != 0 || file != 8 || white_kings != 1 || black_kings != 1) {
            return false;
        }

        // Semantic check: no pawns on ranks 1 or 8.
        const Bitboard all_pawns =
            tmp.pieces(Color::White, PieceType::Pawn) |
            tmp.pieces(Color::Black, PieceType::Pawn);
        if (all_pawns & (kRank1 | kRank8)) {
            return false;
        }

        // 2. Side to move.
        if (stm.size() != 1 || (stm[0] != 'w' && stm[0] != 'b')) {
            return false;
        }
        tmp.side_to_move_ = (stm[0] == 'w') ? Color::White : Color::Black;

        // 3. Castling rights.
        if (castle == "-") {
            tmp.castling_rights_ = 0;
        } else {
            std::uint8_t seen = 0;
            for (char ch : castle) {
                std::uint8_t bit = 0;
                switch (ch) {
                    case 'K': bit = kCastleWK; break;
                    case 'Q': bit = kCastleWQ; break;
                    case 'k': bit = kCastleBK; break;
                    case 'q': bit = kCastleBQ; break;
                    default: return false;
                }
                if (seen & bit) {
                    return false;
                }
                seen |= bit;
            }
            tmp.castling_rights_ = seen;
        }

        // Semantic check: castling rights require matching king/rook on home squares.
        if ((tmp.castling_rights_ & kCastleWK) &&
            (tmp.piece_on(Square::E1) != Piece::WKing || tmp.piece_on(Square::H1) != Piece::WRook)) {
            return false;
        }
        if ((tmp.castling_rights_ & kCastleWQ) &&
            (tmp.piece_on(Square::E1) != Piece::WKing || tmp.piece_on(Square::A1) != Piece::WRook)) {
            return false;
        }
        if ((tmp.castling_rights_ & kCastleBK) &&
            (tmp.piece_on(Square::E8) != Piece::BKing || tmp.piece_on(Square::H8) != Piece::BRook)) {
            return false;
        }
        if ((tmp.castling_rights_ & kCastleBQ) &&
            (tmp.piece_on(Square::E8) != Piece::BKing || tmp.piece_on(Square::A8) != Piece::BRook)) {
            return false;
        }

        // 4. En passant square.
        if (ep == "-") {
            tmp.ep_square_ = Square::None;
        } else {
            if (ep.size() != 2 || ep[0] < 'a' || ep[0] > 'h' || ep[1] < '1' || ep[1] > '8') {
                return false;
            }
            const int ep_file = ep[0] - 'a';
            const int ep_rank = ep[1] - '1';
            const int expected_rank = (tmp.side_to_move_ == Color::White) ? 5 : 2;
            if (ep_rank != expected_rank) {
                return false;
            }
            const Square ep_sq = make_square(ep_file, ep_rank);
            // Semantic check: EP target square must be empty with opponent pawn adjacent.
            if (tmp.piece_on(ep_sq) != Piece::None) {
                return false;
            }
            const Square pawn_sq = static_cast<Square>(
                tmp.side_to_move_ == Color::White ? sq_index(ep_sq) - 8 : sq_index(ep_sq) + 8);
            const Square origin_sq = static_cast<Square>(
                tmp.side_to_move_ == Color::White ? sq_index(ep_sq) + 8 : sq_index(ep_sq) - 8);
            const Piece expected_pawn = make_piece(~tmp.side_to_move_, PieceType::Pawn);
            if (tmp.piece_on(pawn_sq) != expected_pawn || tmp.piece_on(origin_sq) != Piece::None) {
                return false;
            }
            tmp.ep_square_ = ep_sq;
        }

        // 5. Halfmove & fullmove clocks.
        auto parse_u16 = [](std::string_view sv, std::uint16_t& out) noexcept -> bool {
            std::uint32_t val = 0;
            const char* begin = sv.data();
            const char* end = begin + sv.size();
            const auto [ptr, ec] = std::from_chars(begin, end, val);
            if (ec != std::errc{} || ptr != end || val > 65535U) {
                return false;
            }
            out = static_cast<std::uint16_t>(val);
            return true;
        };

        if (!parse_u16(halfmove, tmp.halfmove_clock_) ||
            !parse_u16(fullmove, tmp.fullmove_number_) ||
            tmp.fullmove_number_ == 0) {
            return false;
        }

        // 6. Reject positions where the opponent king is already attacked.
        if (tmp.in_check(~tmp.side_to_move_)) {
            return false;
        }

        *this = tmp;
        return true;
    }

    bool operator==(const Position& other) const noexcept = default;

private:
    std::array<Bitboard, kPieceCount> pieces_bb_{};
    std::array<Bitboard, kColorCount> color_bb_{};
    Bitboard all_bb_ = 0;
    std::array<Piece, kSquareCount> board_{};
    Color side_to_move_ = Color::White;
    std::uint8_t castling_rights_ = 0;
    Square ep_square_ = Square::None;
    std::uint16_t halfmove_clock_ = 0;
    std::uint16_t fullmove_number_ = 1;
};

} // namespace magician
