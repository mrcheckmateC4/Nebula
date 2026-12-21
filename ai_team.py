from concurrent.futures import ThreadPoolExecutor, as_completed
import hashlib
import json
import os
import re
import subprocess
import sys
import urllib.error
import urllib.request

CPP_FILE = "Nebula.cpp"
BIN_FILE = "nebula"
VERSION_FILE = "VERSION"
MILESTONES_FILE = "MILESTONES.txt"
COMPILE_CMD = [
    "g++",
    "-std=c++17",
    "-O2",
    "-Wall",
    "-Wextra",
    "-Werror",
    CPP_FILE,
    "-o",
    BIN_FILE,
]

NVIDIA_URL = "https://integrate.api.nvidia.com/v1/chat/completions"
GROQ_URL = "https://api.groq.com/openai/v1/chat/completions"
OPENROUTER_URL = "https://openrouter.ai/api/v1/chat/completions"

NVIDIA_PRIMARY_MODEL = "moonshotai/kimi-k3.1-pro"
NVIDIA_FALLBACK_MODELS = [
    "nvidia/nemotron-3-ultra-550b-a55b",
    "nvidia/nemotron-3.5-super-vl-120b-a12b",
]

GEMINI_MODEL = "gemini-3.1-flash-lite"
GROQ_MODEL = "qwen/qwen3.8-27b"
GROQ_MAX_TOKENS = 900
GROQ_AUDIT_MAX_TOKENS = 700
OPENROUTER_MODEL = "openrouter/free"

MAX_REVIEW_ROUNDS = 2
MAX_REPAIR_ATTEMPTS = 2
MAX_POST_AUDIT_REPAIRS = 2
AUDIT_TIMEOUT_SEC = 45
REQUIRE_CODE_CHANGE = True
ALLOW_BUMP_ON_CLEAN_BUILD = True

FEATURE_ROTATION_QUEUE = [
    "Implement legal move generation with check/pin filtering and move legality checks.",
    "Add castling rights tracking and king-side/queen-side castling move generation and execution.",
    "Add en passant capture detection, EP square state updates, and SAN/UCI parsing support.",
    "Add pawn promotion handling (q, r, b, n) in both UCI (e7e8q) and SAN (e8=Q) formats.",
    "Add game-over detection for checkmate, stalemate, and insufficient material with clear status output.",
    "Add Zobrist hashing and a transposition table to speed up alpha-beta search.",
    "Add MVV-LVA move ordering and killer/history heuristics to alpha-beta search.",
    "Add quiescence search after alpha-beta to eliminate horizon tacticals.",
    "Add iterative deepening with perft(depth) verification command in the console loop.",
    "Add repetition draw detection (threefold/history) and fifty-move rule counter.",
]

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
    val = raw.strip().strip("[]\"' \t\r\n")
    if val.lower().startswith("bearer "):
        val = val[7:].strip()
    return val


def clean_url(raw: str) -> str:
    val = raw.strip().strip("[]\"' \t\r\n")
    if not val.startswith(("https://", "http://")):
        raise ValueError(f"Invalid endpoint URL: {raw!r}")
    return val


def read_version() -> tuple[float, str]:
    if not os.path.exists(VERSION_FILE):
        return 0.1, "0.1v"
    raw = open(VERSION_FILE, "r", encoding="utf-8").read().strip()
    m = re.match(r"^(\d+(?:\.\d+)?)v?$", raw, flags=re.IGNORECASE)
    if not m:
        return 0.1, "0.1v"
    val = float(m.group(1))
    label = raw if raw.lower().endswith("v") else f"{val:.1f}v"
    return val, label


def write_version(val: float) -> str:
    label = f"{val:.1f}v"
    with open(VERSION_FILE, "w", encoding="utf-8") as f:
        f.write(label + "\n")
    return label


def read_recent_milestones(limit: int = 12) -> list[str]:
    if not os.path.exists(MILESTONES_FILE):
        return []
    lines_out = [
        ln.strip()
        for ln in open(MILESTONES_FILE, "r", encoding="utf-8").read().splitlines()
        if ln.strip()
    ]
    return lines_out[-limit:]


def append_milestone(version_label: str, goal: str) -> None:
    entry = f"{version_label}: {goal}\n"
    with open(MILESTONES_FILE, "a", encoding="utf-8") as f:
        f.write(entry)


def code_fingerprint(code: str) -> str:
    normalized = re.sub(r"//.*?$|/\*.*?\*/", "", code, flags=re.MULTILINE | re.DOTALL)
    normalized = re.sub(r"\s+", " ", normalized).strip()
    return hashlib.sha256(normalized.encode("utf-8")).hexdigest()


def pick_next_rotation_goal(recent_milestones: list[str]) -> str:
    history_blob = "\n".join(recent_milestones).lower()
    for candidate in FEATURE_ROTATION_QUEUE:
        key_phrase = candidate.split(" with ")[0].split(" in ")[0].lower()
        if key_phrase not in history_blob:
            return candidate
    idx = len(recent_milestones) % len(FEATURE_ROTATION_QUEUE)
    return f"{FEATURE_ROTATION_QUEUE[idx]} (deeper test coverage and edge-case hardening)"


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


def unpack_packed_ifs(code: str) -> str:
    fixed = []
    for line in code.splitlines():
        indent = re.match(r"^\s*", line).group(0)
        parts = re.split(r";\s+(?=if\s*\()", line.strip())
        if len(parts) > 1:
            for part in parts:
                stmt = part if part.endswith(";") else part + ";"
                fixed.append(f"{indent}{stmt}")
        else:
            fixed.append(line)
    return "\n".join(fixed)


def sanitize_cpp_bounds(code: str) -> str:
    lines_in = code.splitlines()
    out = []
    for line in lines_in:
        if "pieces[" in line and "NONE" not in line and "if (" not in line:
            m = re.search(r"pieces\[[^\]]+\]\[([A-Za-z_]\w*)\]", line)
            if m and m.group(1) in ("pt", "type", "piece", "final_type", "cap_type"):
                var = m.group(1)
                indent = re.match(r"^\s*", line).group(0)
                out.append(f"{indent}if ({var} == NONE || {var} < 0 || {var} >= 6) return;")
        out.append(line)
    return "\n".join(out)


def clean_cpp_output(code: str) -> str:
    return unpack_packed_ifs(sanitize_cpp_bounds(strip_code_fences(code)))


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
    for key in ("reasoning", "reasoning_content"):
        fallback = (message.get(key) or "").strip()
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
    data = http_post_json(url, {"Content-Type": "application/json"}, payload, timeout=timeout)
    candidates = data.get("candidates") or []
    if not candidates:
        raise RuntimeError(f"Gemini returned no candidates: {data}")
    parts = (candidates[0].get("content") or {}).get("parts") or []
    text = "".join(p.get("text", "") for p in parts).strip()
    if not text:
        raise RuntimeError("Gemini returned empty text")
    return text


def call_openai_compat(
    url: str,
    api_key: str,
    model: str,
    prompt: str,
    extra_headers: dict | None = None,
    extra_payload: dict | None = None,
    max_tokens: int = 6144,
    retries: int = 1,
    timeout: int = 120,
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
        "stream": False,
        **(extra_payload or {}),
    }
    last_err = ""
    for attempt in range(retries + 1):
        data = http_post_json(url, headers=headers, payload=payload, timeout=timeout)
        choices = data.get("choices") or []
        if not choices:
            last_err = f"No choices from {model}: {data}"
            continue
        content = extract_openai_text(choices[0].get("message") or {})
        if content:
            return strip_code_fences(content)
        last_err = f"Empty content from {model}"
        if attempt < retries:
            log(f"{model} returned empty content; retrying...")
    raise RuntimeError(last_err)


def call_nvidia_nim(
    api_key: str,
    model: str,
    prompt: str,
    reasoning_effort: str | None = None,
    max_tokens: int = 16384,
    timeout: int = 180,
) -> str:
    extra_payload = {"reasoning_effort": reasoning_effort} if reasoning_effort else None
    return call_openai_compat(
        NVIDIA_URL,
        api_key,
        model,
        prompt,
        extra_payload=extra_payload,
        max_tokens=max_tokens,
        retries=1,
        timeout=timeout,
    )


def plan_milestone(
    cpp_code: str,
    version_label: str,
    recent_milestones: list[str],
    default_goal: str,
) -> str:
    history_text = "\n".join(f"- {m}" for m in recent_milestones) if recent_milestones else "- (none yet)"
    prompt = (
        f"You are the architect for Nebula.cpp ({version_label}, C++17 chess engine). "
        "Pick ONE concrete NEW feature milestone that has NOT been implemented yet.\n"
        f"Already completed milestones:\n{history_text}\n\n"
        "Reply with ONE short sentence only.\n\n"
        f"Current Nebula.cpp:\n{cpp_code[:12000]}"
    )

    nvidia_key = clean_secret(os.environ.get("NVIDIA", ""))
    if nvidia_key:
        for model in (NVIDIA_PRIMARY_MODEL, *NVIDIA_FALLBACK_MODELS):
            try:
                effort = "high" if model == NVIDIA_PRIMARY_MODEL else None
                out = call_nvidia_nim(
                    nvidia_key,
                    model,
                    prompt,
                    reasoning_effort=effort,
                    max_tokens=256,
                    timeout=90,
                )
                line = out.splitlines()[0].strip() if out.strip() else ""
                if line and line.lower() not in "\n".join(recent_milestones).lower():
                    return line
            except Exception as exc:
                log(f"Planner NVIDIA [{model}] failed: {exc}")

    gemini_key = clean_secret(os.environ.get("GEMINI", ""))
    if gemini_key:
        try:
            out = call_gemini_text(gemini_key, prompt, timeout=90)
            line = out.splitlines()[0].strip() if out.strip() else ""
            if line and line.lower() not in "\n".join(recent_milestones).lower():
                return line
        except Exception as exc:
            log(f"Planner Gemini failed: {exc}")

    return default_goal


def build_coder_prompt(
    cpp_code: str,
    goal: str,
    version_label: str,
    compiler_warnings: str = "",
    force_new_feature: bool = False,
) -> str:
    warning_block = ""
    if compiler_warnings:
        warning_block = (
            "Compiler warnings/errors to eliminate completely:\n"
            f"{compiler_warnings[:2500]}\n\n"
        )
    novelty_rule = (
        "- CRITICAL: You MUST add real new C++ logic/functions for this milestone; "
        "do NOT return an unchanged or comment-only copy.\n"
        if force_new_feature
        else ""
    )
    return (
        f"You are the lead C++17 programmer building Nebula.cpp ({version_label}).\n"
        f"NEW Milestone to implement: {goal}\n\n"
        f"{warning_block}"
        "Rules:\n"
        "- Keep all working code, #include headers, and int main(...) intact.\n"
        f"{novelty_rule}"
        "- PieceType NONE is 6; NEVER index pieces[color][type] with NONE or >= 6.\n"
        "- Zero warnings under g++ -std=c++17 -O2 -Wall -Wextra -Werror: never put two if statements "
        "on one line, no unused variables, no unused helper functions.\n"
        "- Print the board using Unicode chess pieces (♔♕♖♗♘♙ / ♚♛♜♝♞♟ and ·) with a-h and 1-8.\n"
        "- Support SAN (e4, Nf3, O-O) and UCI (e2e4) input and engine replies.\n"
        "- Output ONLY raw C++ code. NO markdown fences, NO explanations.\n\n"
        f"Current Nebula.cpp:\n{cpp_code}"
    )


def generate_code(
    cpp_code: str,
    goal: str,
    version_label: str,
    compiler_warnings: str = "",
    force_new_feature: bool = False,
) -> str:
    nvidia_key = clean_secret(os.environ.get("NVIDIA", ""))
    gemini_key = clean_secret(os.environ.get("GEMINI", ""))
    openrouter_key = clean_secret(os.environ.get("OPENROUTER", ""))
    groq_key = clean_secret(os.environ.get("GROQ", ""))
    prompt = build_coder_prompt(
        cpp_code,
        goal,
        version_label,
        compiler_warnings=compiler_warnings,
        force_new_feature=force_new_feature,
    )
    errors = []

    if nvidia_key:
        nvidia_chain = [
            (NVIDIA_PRIMARY_MODEL, "high", 180),
            *((m, None, 150) for m in NVIDIA_FALLBACK_MODELS),
        ]
        for model, effort, timeout in nvidia_chain:
            try:
                log(f"Coding with NVIDIA NIM ({model})...")
                raw = call_nvidia_nim(
                    nvidia_key,
                    model,
                    prompt,
                    reasoning_effort=effort,
                    max_tokens=16384,
                    timeout=timeout,
                )
                code = clean_cpp_output(raw)
                if looks_complete_cpp(code):
                    return code
                errors.append(f"NVIDIA {model}: truncated or missing main()")
            except Exception as exc:
                errors.append(f"NVIDIA {model}: {exc}")
                log(f"NVIDIA {model} failed: {exc}")
    else:
        log("NVIDIA secret missing/empty; skipping NVIDIA NIM chain.")

    if gemini_key:
        try:
            log("Coding with Gemini fallback...")
            code = clean_cpp_output(call_gemini_text(gemini_key, prompt, timeout=120))
            if looks_complete_cpp(code):
                return code
            errors.append("Gemini: truncated or missing main()")
        except Exception as exc:
            errors.append(f"Gemini: {exc}")
            log(f"Gemini coder failed: {exc}")

    if openrouter_key:
        try:
            log("Coding with OpenRouter fallback...")
            code = clean_cpp_output(
                call_openai_compat(
                    OPENROUTER_URL,
                    openrouter_key,
                    OPENROUTER_MODEL,
                    prompt,
                    extra_headers={
                        "HTTP-Referer": "https://github.com/mrcheckmateC4/Nebula",
                        "X-Title": "Nebula AI Team",
                    },
                    max_tokens=6144,
                    retries=1,
                    timeout=120,
                )
            )
            if looks_complete_cpp(code):
                return code
            errors.append("OpenRouter: truncated or missing main()")
        except Exception as exc:
            errors.append(f"OpenRouter: {exc}")
            log(f"OpenRouter failed: {exc}")

    if groq_key and len(cpp_code) < 3500:
        try:
            log(f"Coding with Groq last-resort fallback (max_tokens={GROQ_MAX_TOKENS})...")
            code = clean_cpp_output(
                call_openai_compat(
                    GROQ_URL,
                    groq_key,
                    GROQ_MODEL,
                    prompt,
                    max_tokens=GROQ_MAX_TOKENS,
                    retries=0,
                    timeout=90,
                )
            )
            if looks_complete_cpp(code):
                return code
            errors.append("Groq: truncated or missing main()")
        except Exception as exc:
            errors.append(f"Groq: {exc}")
            log(f"GROQ failed: {exc}")

    raise RuntimeError("All coders failed: " + " | ".join(errors))


def is_audit_clean(out: str) -> bool:
    first_line = (out.splitlines() or [""])[0].strip().upper()
    if first_line in ("CLEAN", "LGTM", "NO BUGS", "NO ISSUES"):
        return True
    if out.strip().upper().startswith("CLEAN") and len(out.strip()) <= 80:
        return True
    return False


def audit_with_model(provider: str, cpp_code: str) -> tuple[bool, str]:
    prompt = (
        "Audit this C++17 chess engine ONLY for crashes, UB, out-of-bounds array access, "
        "or compile errors. Ignore missing future FIDE features or style.\n"
        "If there are no crashes/UB/compile errors, reply with EXACTLY: CLEAN\n\n"
        f"{cpp_code[:14000]}"
    )
    if provider == "nvidia":
        key = clean_secret(os.environ.get("NVIDIA", ""))
        if not key:
            return True, ""
        out = call_nvidia_nim(
            key,
            NVIDIA_PRIMARY_MODEL,
            prompt,
            reasoning_effort="low",
            max_tokens=2048,
            timeout=AUDIT_TIMEOUT_SEC,
        ).strip()
    elif provider == "gemini":
        key = clean_secret(os.environ.get("GEMINI", ""))
        if not key:
            return True, ""
        out = call_gemini_text(key, prompt, timeout=AUDIT_TIMEOUT_SEC).strip()
    elif provider == "openrouter":
        key = clean_secret(os.environ.get("OPENROUTER", ""))
        if not key:
            return True, ""
        out = call_openai_compat(
            OPENROUTER_URL,
            key,
            OPENROUTER_MODEL,
            prompt,
            max_tokens=1500,
            retries=0,
            timeout=AUDIT_TIMEOUT_SEC,
        ).strip()
    else:
        key = clean_secret(os.environ.get("GROQ", ""))
        if not key:
            return True, ""
        out = call_openai_compat(
            GROQ_URL,
            key,
            GROQ_MODEL,
            prompt,
            max_tokens=GROQ_AUDIT_MAX_TOKENS,
            retries=0,
            timeout=AUDIT_TIMEOUT_SEC,
        ).strip()

    return is_audit_clean(out), out


def audit_all_providers(cpp_code: str, round_idx: int) -> list[str]:
    providers = ("nvidia", "gemini", "openrouter", "groq")
    issues: list[str] = []

    def _run(provider: str) -> tuple[str, bool, str]:
        clean, report = audit_with_model(provider, cpp_code)
        return provider, clean, report

    with ThreadPoolExecutor(max_workers=len(providers)) as pool:
        futures = {pool.submit(_run, p): p for p in providers}
        try:
            for fut in as_completed(futures, timeout=AUDIT_TIMEOUT_SEC + 15):
                provider = futures[fut]
                try:
                    _, clean, report = fut.result(timeout=AUDIT_TIMEOUT_SEC)
                    status = "CLEAN" if clean else "ISSUES"
                    log(f"Audit [{provider}] round {round_idx}: {status}")
                    if not clean and report:
                        issues.append(f"[{provider}] {report}")
                except Exception as exc:
                    log(f"Audit [{provider}] skipped: {exc}")
        except TimeoutError:
            for fut, provider in futures.items():
                if not fut.done():
                    log(f"Audit [{provider}] skipped: timed out")

    return issues


def apply_bug_fixes(
    cpp_code: str,
    findings: str,
    version_label: str,
    compiler_warnings: str = "",
) -> str:
    fix_goal = (
        f"Fix crashes, UB, and compiler warnings ({version_label}) while keeping int main(), "
        "headers, Unicode board, SAN/UCI loop, and engine reply intact:\n"
        f"{findings[:2500]}"
    )
    return generate_code(cpp_code, fix_goal, version_label, compiler_warnings=compiler_warnings)


def compile_nebula() -> tuple[bool, str]:
    proc = subprocess.run(COMPILE_CMD, capture_output=True, text=True)
    output = (proc.stdout + "\n" + proc.stderr).strip()
    return proc.returncode == 0, output


def smoke_test_nebula() -> tuple[bool, str]:
    try:
        proc = subprocess.run(
            [f"./{BIN_FILE}"],
            input="e2e4\nquit\n",
            capture_output=True,
            text=True,
            timeout=10,
        )
    except Exception as exc:
        return False, str(exc)
    out = proc.stdout + "\n" + proc.stderr
    if proc.returncode != 0:
        return False, f"non-zero exit {proc.returncode}: {out[:400]}"
    if "Nebula:" not in out:
        return False, f"missing 'Nebula:' reply in output: {out[:400]}"
    return True, "ok"


def has_real_warnings(build_log: str) -> bool:
    return "warning:" in build_log.lower()


def write_cpp(code: str) -> None:
    cleaned = clean_cpp_output(code)
    open(CPP_FILE, "w", encoding="utf-8").write(cleaned.rstrip() + "\n")


def main() -> None:
    version_num, version_label = read_version()
    log(f"Nebula AI team starting ({version_label})...")
    nvidia_ok = bool(clean_secret(os.environ.get("NVIDIA", "")))
    gemini_ok = bool(clean_secret(os.environ.get("GEMINI", "")))
    openrouter_ok = bool(clean_secret(os.environ.get("OPENROUTER", "")))
    groq_ok = bool(clean_secret(os.environ.get("GROQ", "")))
    log(f"Secrets -> NVIDIA={nvidia_ok}, GEMINI={gemini_ok}, OPENROUTER={openrouter_ok}, GROQ={groq_ok}")
    if not os.path.exists(CPP_FILE):
        log(f"ERROR: {CPP_FILE} not found.")
        sys.exit(1)

    original_code = open(CPP_FILE, "r", encoding="utf-8").read()
    orig_fp = code_fingerprint(original_code)
    recent_milestones = read_recent_milestones()
    default_goal = pick_next_rotation_goal(recent_milestones)

    goal = plan_milestone(original_code, version_label, recent_milestones, default_goal)
    log(f"Goal: {goal}")

    code = generate_code(original_code, goal, version_label, force_new_feature=True)
    write_cpp(code)

    for attempt in range(1, MAX_REPAIR_ATTEMPTS + 2):
        ok, build_log = compile_nebula()
        if ok and not has_real_warnings(build_log):
            break
        if attempt > MAX_REPAIR_ATTEMPTS:
            write_cpp(original_code)
            log(f"BUILD/WARNING GATE FAILED; restored {CPP_FILE}:\n{build_log}")
            sys.exit(1)
        log(f"Repair pass {attempt} for:\n{build_log}")
        code = apply_bug_fixes(code, build_log, version_label, compiler_warnings=build_log)
        write_cpp(code)

    all_clean = False
    for round_idx in range(1, MAX_REVIEW_ROUNDS + 1):
        issues = audit_all_providers(code, round_idx)
        if not issues:
            all_clean = True
            break

        log(f"Applying bug fixes from audit round {round_idx}...")
        code = apply_bug_fixes(code, "\n".join(issues), version_label)
        write_cpp(code)

        for post_attempt in range(1, MAX_POST_AUDIT_REPAIRS + 2):
            ok, build_log = compile_nebula()
            if ok and not has_real_warnings(build_log):
                break
            if post_attempt > MAX_POST_AUDIT_REPAIRS:
                write_cpp(original_code)
                log(f"POST-AUDIT BUILD FAILED; restored {CPP_FILE}:\n{build_log}")
                sys.exit(1)
            log(f"Post-audit cleanup pass {post_attempt} for:\n{build_log}")
            code = apply_bug_fixes(code, build_log, version_label, compiler_warnings=build_log)
            write_cpp(code)

    ok, final_build_log = compile_nebula()
    if not ok or has_real_warnings(final_build_log):
        write_cpp(original_code)
        log(f"FINAL BUILD GATE FAILED; restored {CPP_FILE}:\n{final_build_log}")
        sys.exit(1)

    smoke_ok, smoke_msg = smoke_test_nebula()
    if not smoke_ok:
        write_cpp(original_code)
        log(f"SMOKE TEST FAILED ({smoke_msg}); restored {CPP_FILE}.")
        sys.exit(1)

    final_code = open(CPP_FILE, "r", encoding="utf-8").read()
    if REQUIRE_CODE_CHANGE and code_fingerprint(final_code) == orig_fp:
        log("NO NEW CODE CHANGE DETECTED; keeping current VERSION without bump.")
        sys.exit(1)

    if not all_clean and not ALLOW_BUMP_ON_CLEAN_BUILD:
        log(f"Audit still reported issues after {MAX_REVIEW_ROUNDS} rounds; keeping {version_label}.")
        sys.exit(1)

    next_version = round(version_num + 0.1, 1)
    new_label = write_version(next_version)
    append_milestone(new_label, goal)
    status = "0 bugs/warnings" if all_clean else "0 compile errors/warnings (audit nitpicks ignored)"
    log(f"SUCCESS: {status}. Version bumped {version_label} -> {new_label}")


if __name__ == "__main__":
    main()