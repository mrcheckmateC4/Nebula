def build_coder_prompt(cpp_code: str, goal: str) -> str:
  return (
      "You are the lead C++17 programmer building the chess engine Nebula"
      " (Nebula.cpp).\n"
      "Target architecture: A complete, FIDE-accurate chess engine with full"
      " board state tracking "
      "(turn, castling rights for kingside/queenside for both sides, en passant"
      " target square, halfmove clock, fullmove number), "
      "legal move generation (no moving into/leaving own king in check),"
      " castling (unmoved king & rook, empty squares between, not currently"
      " in check, does not pass through or land on attacked squares), en"
      " passant captures, pawn promotion, "
      "check, checkmate, stalemate, threefold/fifty-move draw detection, search"
      " (alpha-beta / minimax), and a clean console play loop.\n\n"
      f"Current milestone for THIS single run: {goal}\n\n"
      "Strict Rules:\n"
      "- Keep all working code and #include headers intact unless upgrading or"
      " fixing a bug.\n"
      "- Write clean, standard C++17 that compiles with zero warnings under"
      " g++ -std=c++17 -O2 -Wall -Wextra.\n"
      "- Do NOT leave stubbed fake rules or broken placeholders; make the"
      " milestone actually work.\n"
      "- Output ONLY raw C++ code for Nebula.cpp. NO markdown ``` fences,"
      " NO explanations, NO extra text.\n\n"
      f"Current Nebula.cpp:\n{cpp_code}"
  )


if __name__ == "__main__":
  main()
  def main():
    # your planner -> coder -> g++ compile -> repair loop
    ...


if __name__ == "__main__":
    main()