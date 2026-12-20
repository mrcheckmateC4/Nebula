import json
import os
import re
import subprocess
import sys
import urllib.error
import urllib.request

CPP_FILE = "Nebula.cpp"
BIN_FILE = "nebula"
COMPILE_CMD = ["g++", "-std=c++17", "-O2", "-Wall", "-Wextra", CPP_FILE, "-o", BIN_FILE]

GROQ_URL = "https://api.groq.com/openai/v1/chat/completions"
OPENROUTER_URL = "https://openrouter.ai/api/v1/chat/completions"
GEMINI_MODEL = "gemini-3.1-flash-lite"
GROQ_MODEL = "qwen/qwen3.8-27b"
GROQ_MAX_TOKENS = 900
OPENROUTER_MODEL = "openrouter/free"

DEFAULT_HEADERS = {
    "User-Agent": (
        "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 "
        "(KHTML, like Gecko) Chrome/126.0.0.0 Safari/537.36"
    ),
    "Accept": "application/json",
}


def log(msg: str) -> None:
    print(msg, flush=True)


def clean_secret(raw: str) -> str:
    return raw.strip().strip("[]\"' \t\r\n")


def clean_url(raw: str) -> str:
    val = raw.strip().strip("[]\"' \t\r\n")
    if not val.startswith(("https://", "http://")):
        raise ValueError(f"Invalid endpoint URL: {raw!r}")
    return val


def http_post_json(url: str, headers: dict, payload: dict, timeout: int = 90) -> dict:
    safe_url = clean_url(url)
    merged_headers = {**DEFAULT_HEADERS, **headers}
    data = json.dumps(payload).encode("utf-8")
    req = urllib.request.Request(safe_url, data=data, headers=merged_headers, method="POST")
    try:
        with urllib.request.urlopen(req, timeout=timeout) as resp:
            body = resp.read().decode("utf-8", errors="replace")
            return json.loads(body)
    except urllib.error.HTTPError as e:
        err_body = e.read().decode("utf-8", errors="replace")
        raise RuntimeError(f"HTTP {e.code} from {safe_url}: {err_body[:600]}") from e


def strip_code_fences(text: str) -> str:
    cleaned = text.strip()
    cleaned = re.sub(r"^```(?:cpp|c\+\+|cc|cxx)?\s*\n", "", cleaned, flags=re.IGNORECASE)
    cleaned = re.sub(r"\n```\s*$", "", cleaned)
    return cleaned.strip()


def extract_openai_text(message: dict) -> str:
    content = message.get("content")
    if isinstance(content, list):
        parts = []
        for item in content:
            if isinstance(item, dict) and item.get("type") in ("text", "output_text"):
                parts.append(str(item.get("text", "")))
            elif isinstance(item, str):
                parts.append(item)
        text = "".join(parts).strip()
    else:
        text = (content or "").strip()

    if text:
        return text

    for fallback_key in ("reasoning", "reasoning_content"):
        fallback = (message.get(fallback_key) or "").strip()
        if fallback:
            return fallback
    return ""


def looks_complete_cpp(code: str) -> bool:
    return (
        "int main(" in code
        and abs(code.count("{") - code.count("}")) <= 1
        and len(code.splitlines()) >= 30
    )


def call_gemini_text(api_key: str, prompt: str, timeout: int = 120) -> str:
    url = (
        f"https://generativelanguage.googleapis.com/v1beta/models/"
        f"{GEMINI_MODEL}:generateContent?key={api_key}"
    )
    payload = {
        "contents": [{"parts": [{"text": prompt}]}],
        "generationConfig": {"temperature": 0.2},
    }
    data = http_post_json(
        url,
        headers={"Content-Type": "application/json"},
        payload=payload,
        timeout=timeout,
    )
    candidates = data.get("candidates") or []
    if not candidates:
        raise RuntimeError(f"Gemini returned no candidates: {data}")
    parts = (candidates[0].get("content") or {}).get("parts") or []
    text = "".join(p.get("text", "") for p in parts).strip()
    if not text:
        raise RuntimeError("Gemini returned empty text")
    return text


def call_gemini_planner(api_key: str, cpp_code: str) -> str:
    prompt = (
        "You are the architect for Nebula.cpp (C++17 chess engine). "
        "The bitboard and FEN foundation is already in place. "
        "Pick ONE concrete next milestone toward playing real chess interactively: "
        "legal move generation, castling/en passant/promotion, material + PST evaluation, "
        "alpha-beta search with move ordering, or a console play loop that accepts moves "
        "like e4/Nf3/e2e4, updates and prints the board, and replies with its own searched move. "
        "Reply with ONE short sentence only.\n\n"
        f"Current Nebula.cpp:\n{cpp_code[:12000]}"
    )
    return call_gemini_text(api_key, prompt, timeout=90).splitlines()[0].strip()


def build_coder_prompt(cpp_code: str, goal: str) -> str:
    return (
        "You are the lead C++17 programmer building the chess engine Nebula (Nebula.cpp).\n"
        "Target architecture: A complete, FIDE-accurate chess engine with full board state tracking "
        "(turn, castling rights for kingside/queenside for both sides, en passant target square, "
        "halfmove clock, fullmove number), legal move generation (no moving into/leaving own king in check), "
        "castling (unmoved king & rook, empty squares between, not currently in check, does not pass "
        "through or land on attacked squares), en passant captures, pawn promotion, check, checkmate, "
        "stalemate, threefold/fifty-move draw detection, search (alpha-beta / minimax), and a clean "
        "console play loop.\n\n"
        f"Current milestone for THIS single run: {goal}\n\n"
        "Strict Rules:\n"
        "- Keep all working code, #include headers, and int main(...) intact unless upgrading or fixing a bug.\n"
        "- Write clean, standard C++17 that compiles with zero warnings under g++ -std=c++17 -O2 -Wall -Wextra.\n"
        "- Do NOT leave stubbed fake rules or broken placeholders; make the milestone actually work.\n"
        "- In main(), provide a clean interactive loop with a clear prompt (e.g., 'Your move (e.g. e4, Nf3, e2e4): ') "
        "that parses both SAN and UCI input, validates legality, redraws the board, runs the engine search, "
        "and prints the engine's move and updated board.\n"
        "- Output ONLY raw C++ code for Nebula.cpp. NO markdown ``` fences, NO explanations, NO extra text.\n\n"
        f"Current Nebula.cpp:\n{cpp_code}"
    )


def call_openai_compat(
    url: str,
    api_key: str,
    model: str,
    prompt: str,
    extra_headers: dict | None = None,
    max_tokens: int = 6144,
    retries: int = 1,
) -> str:
    headers = {
        "Content-Type": "application/json",
        "Authorization": f"Bearer {api_key}",
        **(extra_headers or {}),
    }
    payload = {
        "model": model,
        "messages": [{"role": "user", "content": prompt}],
        "temperature": 0.2,
        "max_tokens": max_tokens,
    }
    last_err = ""
    for attempt in range(retries + 1):
        data = http_post_json(url, headers=headers, payload=payload, timeout=120)
        choices = data.get("choices") or []
        if not choices:
            last_err = f"No choices from {model}: {data}"
            continue
        message = choices[0].get("message") or {}
        content = extract_openai_text(message)
        if content:
            return strip_code_fences(content)
        last_err = f"Empty content from {model}"
        if attempt < retries:
            log(f"{model} returned empty content; retrying...")
    raise RuntimeError(last_err)


def generate_code(cpp_code: str, goal: str) -> str:
    gemini_key = clean_secret(os.environ.get("GEMINI", ""))
    openrouter_key = clean_secret(os.environ.get("OPENROUTER", ""))
    groq_key = clean_secret(os.environ.get("GROQ", ""))
    prompt = build_coder_prompt(cpp_code, goal)

    errors = []

    if gemini_key:
        try:
            log("Coding with Gemini...")
            code = strip_code_fences(call_gemini_text(gemini_key, prompt, timeout=120))
            if looks_complete_cpp(code):
                return code
            errors.append("Gemini: output looked truncated or missing main()")
            log("Gemini output looked truncated or missing main()")
        except Exception as exc:
            errors.append(f"Gemini: {exc}")
            log(f"Gemini coder failed: {exc}")

    if openrouter_key:
        try:
            log("Coding with OpenRouter fallback...")
            code = call_openai_compat(
                OPENROUTER_URL,
                openrouter_key,
                OPENROUTER_MODEL,
                prompt,
                extra_headers={
                    "HTTP-Referer": "[https://github.com/Nebula](https://github.com/Nebula)",
                    "X-Title": "Nebula AI Team",
                },
                max_tokens=6144,
                retries=1,
            )
            if looks_complete_cpp(code):
                return code
            errors.append("OpenRouter: output looked truncated or missing main()")
            log("OpenRouter output looked truncated or missing main()")
        except Exception as exc:
            errors.append(f"OpenRouter: {exc}")
            log(f"OpenRouter failed: {exc}")

    if groq_key and len(cpp_code) < 3500:
        try:
            log(f"Coding with Groq fallback (max_tokens={GROQ_MAX_TOKENS})...")
            code = call_openai_compat(
                GROQ_URL,
                groq_key,
                GROQ_MODEL,
                prompt,
                max_tokens=GROQ_MAX_TOKENS,
                retries=0,
            )
            if looks_complete_cpp(code):
                return code
            errors.append("Groq: output looked truncated or missing main()")
            log("Groq output looked truncated or missing main()")
        except Exception as exc:
            errors.append(f"Groq: {exc}")
            log(f"GROQ failed: {exc}")

    raise RuntimeError("All coders failed: " + " | ".join(errors))


def compile_nebula() -> tuple[bool, str]:
    proc = subprocess.run(COMPILE_CMD, capture_output=True, text=True)
    output = (proc.stdout + "\n" + proc.stderr).strip()
    return proc.returncode == 0, output


def repair_code(cpp_code: str, compiler_output: str, goal: str) -> str:
    repair_goal = (
        f"Fix ALL g++ -std=c++17 -O2 -Wall -Wextra errors/warnings while keeping goal '{goal}'. "
        "CRITICAL: Keep int main(...) and all existing #include headers intact—do NOT strip the "
        "entry point or truncate the file.\n"
        f"{compiler_output[:3000]}"
    )
    return generate_code(cpp_code, repair_goal)


def main() -> None:
    log("Nebula AI team starting...")
    if not os.path.exists(CPP_FILE):
        log(f"ERROR: {CPP_FILE} not found.")
        sys.exit(1)

    with open(CPP_FILE, "r", encoding="utf-8") as f:
        original_code = f.read()

    gemini_key = clean_secret(os.environ.get("GEMINI", ""))
    default_goal = (
        "Implement legal move generation, piece-square evaluation, alpha-beta search, "
        "and an interactive console loop that accepts moves in SAN/UCI (like e4 or e2e4), "
        "updates and prints the ASCII board, then computes and plays the engine's reply."
    )
    if gemini_key:
        try:
            goal = call_gemini_planner(gemini_key, original_code)
        except Exception as exc:
            log(f"Planner fallback due to error: {exc}")
            goal = default_goal
    else:
        goal = default_goal

    log(f"Goal: {goal}")

    candidate_code = generate_code(original_code, goal)
    with open(CPP_FILE, "w", encoding="utf-8") as f:
        f.write(candidate_code + "\n")

    ok, build_log = compile_nebula()
    if not ok:
        log(f"COMPILE FAILED (attempt 1):\n{build_log}")
        repaired = repair_code(candidate_code, build_log, goal)
        with open(CPP_FILE, "w", encoding="utf-8") as f:
            f.write(repaired + "\n")
        ok, build_log = compile_nebula()
        if not ok:
            with open(CPP_FILE, "w", encoding="utf-8") as f:
                f.write(original_code)
            log(f"REPAIR FAILED; restored {CPP_FILE}:\n{build_log}")
            sys.exit(1)

    if build_log:
        log(f"Compiler notes:\n{build_log}")
    log(f"SUCCESS: {CPP_FILE} compiled cleanly.")


if __name__ == "__main__":
    main()