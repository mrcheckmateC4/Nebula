import json
import os
import urllib.error
import urllib.request

PROVIDERS = [
    (
        "OPENROUTER",
        "https://openrouter.ai/api/v1/chat/completions",
        "openrouter/free",
    ),
    (
        "GROQ",
        "https://api.groq.com/openai/v1/chat/completions",
        "llama-3.3-70b-versatile",
    ),
]


def call_openai_compat(env_name: str, url: str, model: str) -> str:
    key = (os.environ.get(env_name) or "").strip()
    if not key:
        return f"{env_name}: missing"
    payload = json.dumps(
        {
            "model": model,
            "messages": [{"role": "user", "content": "Reply with OK only."}],
            "max_tokens": 100,
        }
    ).encode("utf-8")
    req = urllib.request.Request(
        url,
        data=payload,
        headers={
            "Authorization": f"Bearer {key}",
            "Content-Type": "application/json",
            "HTTP-Referer": "https://github.com",
            "X-Title": "Nebula",
            "User-Agent": "NebulaChess/1.0",
        },
        method="POST",
    )
    try:
        with urllib.request.urlopen(req, timeout=20) as resp:
            data = json.loads(resp.read().decode("utf-8"))
            msg = data["choices"][0]["message"]
            reply = (msg.get("content") or msg.get("reasoning") or "").strip()
            return f"{env_name}: connected ({reply})"
    except urllib.error.HTTPError as e:
        body = e.read().decode("utf-8", errors="ignore")[:120]
        return f"{env_name}: HTTP {e.code} ({body})"
    except Exception as e:
        return f"{env_name}: error ({e})"


def call_gemini() -> str:
    key = (os.environ.get("GEMINI") or "").strip()
    if not key:
        return "GEMINI: missing"
    url = (
        "https://generativelanguage.googleapis.com/v1beta/models/"
        f"gemini-3.8-flash:generateContent?key={key}"
    )
    payload = json.dumps(
        {"contents": [{"parts": [{"text": "Reply with OK only."}]}]}
    ).encode("utf-8")
    req = urllib.request.Request(
        url,
        data=payload,
        headers={
            "Content-Type": "application/json",
            "User-Agent": "NebulaChess/1.0",
        },
        method="POST",
    )
    try:
        with urllib.request.urlopen(req, timeout=20) as resp:
            data = json.loads(resp.read().decode("utf-8"))
            parts = data["candidates"][0]["content"].get("parts", [])
            text = (parts[0].get("text") if parts else "") or ""
            return f"GEMINI: connected ({text.strip()})"
    except urllib.error.HTTPError as e:
        body = e.read().decode("utf-8", errors="ignore")[:120]
        return f"GEMINI: HTTP {e.code} ({body})"
    except Exception as e:
        return f"GEMINI: error ({e})"


def main() -> None:
    for env_name, url, model in PROVIDERS:
        print(call_openai_compat(env_name, url, model))
    print(call_gemini())


if __name__ == "__main__":
    main()