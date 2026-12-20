def looks_complete_cpp(code: str) -> bool:
    return (
        "int main(" in code
        and code.count("{") >= code.count("}")
        and abs(code.count("{") - code.count("}")) <= 1
        and len(code.splitlines()) >= 30
    )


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
                    "HTTP-Referer": "https://github.com/Nebula",
                    "X-Title": "Nebula AI Team",
                },
                max_tokens=6144,
                retries=1,
            )
            if looks_complete_cpp(code):
                return code
            errors.append("OpenRouter: output looked truncated or missing main()")
        except Exception as exc:
            errors.append(f"OpenRouter: {exc}")
            log(f"OpenRouter failed: {exc}")

    if groq_key and len(cpp_code) < 3500:
        try:
            log(f"Coding with Groq fallback (max_tokens={GROQ_MAX_TOKENS})...")
            return call_openai_compat(
                GROQ_URL,
                groq_key,
                GROQ_MODEL,
                prompt,
                max_tokens=GROQ_MAX_TOKENS,
                retries=0,
            )
        except Exception as exc:
            errors.append(f"Groq: {exc}")
            log(f"GROQ failed: {exc}")

    raise RuntimeError("All coders failed: " + " | ".join(errors))