import json
import os
import re
import subprocess
import tempfile
import urllib.error
import urllib.request

NEBULA_FILE = "Nebula.cpp"

GROQ_URL = "[https://api.groq.com/openai/v1/chat/completions](https://api.groq.com/openai/v1/chat/completions)"
GROQ_MODEL = "qwen/qwen3.8-27b"

OPENROUTER_URL = "[https://openrouter.ai/api/v1/chat/completions](https://openrouter.ai/api/v1/chat/completions)"
OPENROUTER_MODEL = "openrouter/free"

GEMINI_MODELS = [
    "gemini-3.5-flash-lite",
    "gemini-3.6-flash",
    "gemini-3.8-flash",
    "gemini-3.1-flash-lite",
]


def build_coder_prompt(cpp_code: str, goal: str) -> str:
  return (
      "You are the lead C++ programmer improving the chess engine Nebula"
      " (Nebula.cpp).\n"
      f"Task for this run: {goal}\n\n"
      "Rules:\n"
      "- Keep all existing working code and #include headers unless fixing a"
      " bug or adding the requested feature.\n"
      "- Use standard C++17 that compiles cleanly with g++ -std=c++17 -O2"
      " -Wall -Wextra.\n"
      "- Output ONLY the complete updated C++ code. Do NOT include markdown"
      " fences or explanations.\n\n"
      f"Current Nebula.cpp:\n{cpp_code}"
  )


def clean_cpp_output(text: str) -> str:
  cleaned = text.strip()
  cleaned = re.sub(r"^```(?:cpp|c\+\+|cc|h|hpp)?\s*\n?", "", cleaned)
  cleaned = re.sub(r"\n?```\s*$", "", cleaned)
  return cleaned.strip() + "\n"


def call_openai_compat(
    env_name: str,
    url: str,
    model: str,
    system_prompt: str,
    user_prompt: str,
    max_tokens: int = 3500,
) -> tuple[bool, str]:
  key = (os.environ.get(env_name) or "").strip()
  if not key:
    return False, f"{env_name}: missing"
  payload = json.dumps({
      "model": model,
      "messages": [
          {"role": "system", "content": system_prompt},
          {"role": "user", "content": user_prompt},
      ],
      "max_tokens": max_tokens,
  }).encode("utf-8")
  req = urllib.request.Request(
      url,
      data=payload,
      headers={
          "Authorization": f"Bearer {key}",
          "Content-Type": "application/json",
          "HTTP-Referer": "[https://github.com](https://github.com)",
          "X-Title": "Nebula",
          "User-Agent": "NebulaChess/1.0",
      },
      method="POST",
  )
  try:
    with urllib.request.urlopen(req, timeout=90) as resp:
      data = json.loads(resp.read().decode("utf-8"))
      msg = data["choices"][0]["message"]
      reply = (msg.get("content") or "").strip()
      if not reply:
        return False, f"{env_name}: empty content"
      return True, reply
  except urllib.error.HTTPError as e:
    body = e.read().decode("utf-8", errors="ignore")[:160]
    return False, f"{env_name}: HTTP {e.code} ({body})"
  except Exception as e:
    return False, f"{env_name}: error ({e})"


def call_gemini(prompt: str) -> tuple[bool, str]:
  key = (os.environ.get("GEMINI") or "").strip()
  if not key:
    return False, "GEMINI: missing"
  payload = json.dumps(
      {"contents": [{"parts": [{"text": prompt}]}]}
  ).encode("utf-8")
  last_err = ""
  for model in GEMINI_MODELS:
    url = (
        "[https://generativelanguage.googleapis.com/v1beta/models/](https://generativelanguage.googleapis.com/v1beta/models/)"
        f"{model}:generateContent?key={key}"
    )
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
      with urllib.request.urlopen(req, timeout=60) as resp:
        data = json.loads(resp.read().decode("utf-8"))
        parts = data["candidates"][0]["content"].get("parts", [])
        text = (parts[0].get("text") if parts else "") or ""
        text = text.strip()
        if text:
          return True, text
        last_err = f"GEMINI ({model}): empty response"
    except urllib.error.HTTPError as e:
      body = e.read().decode("utf-8", errors="ignore")[:160]
      last_err = f"GEMINI ({model}): HTTP {e.code} ({body})"
      if e.code in (429, 503):
        continue
      return False, last_err
    except Exception as e:
      last_err = f"GEMINI ({model}): error ({e})"
  return False, last_err


def test_compile(cpp_code: str) -> tuple[bool, str]:
  with tempfile.TemporaryDirectory() as tmp:
    src = os.path.join(tmp, "Nebula.cpp")
    out = os.path.join(tmp, "nebula")
    with open(src, "w", encoding="utf-8") as f:
      f.write(cpp_code)
    result = subprocess.run(
        ["g++", "-std=c++17", "-O2", "-Wall", "-Wextra", src, "-o", out],
        capture_output=True,
        text=True,
    )
    if result.returncode == 0:
      return True, "Compiled cleanly."
    return False, result.stderr.strip()[:600]


def main() -> None:
  if not os.path.exists(NEBULA_FILE):
    print(f"{NEBULA_FILE} not found.")
    return

  with open(NEBULA_FILE, "r", encoding="utf-8") as f:
    current_code = f.read()

  # 1. Gemini plans one focused goal
  planner_prompt = (
      "You are the architect for a C++17 chess engine named Nebula.\n"
      "Read Nebula.cpp below and propose ONE small, concrete improvement for"
      " this run "
      "(for example: a bug fix, cleaner board printing, better move"
      " representation, or one evaluation tweak).\n"
      "Reply with ONLY a single sentence describing the goal.\n\n"
      f"Current Nebula.cpp:\n{current_code}"
  )
  ok, goal = call_gemini(planner_prompt)
  if not ok:
    print(f"Planner failed: {goal}")
    return
  print(f"Goal: {goal}")

  # 2. Groq writes the updated C++ (fallback to OpenRouter)
  system_msg = (
      "You are a C++17 chess engine developer. Output raw C++ code only."
  )
  coder_prompt = build_coder_prompt(current_code, goal)

  ok, reply = call_openai_compat(
      "GROQ", GROQ_URL, GROQ_MODEL, system_msg, coder_prompt
  )
  coder_used = "GROQ"
  if not ok:
    print(f"GROQ failed ({reply}), trying OPENROUTER...")
    ok, reply = call_openai_compat(
        "OPENROUTER",
        OPENROUTER_URL,
        OPENROUTER_MODEL,
        system_msg,
        coder_prompt,
    )
    coder_used = "OPENROUTER"
  if not ok:
    print(f"Both coders failed: {reply}")
    return

  candidate_code = clean_cpp_output(reply)
  print(f"Received code from {coder_used}. Testing compile with g++...")

  # 3. Compile check — only save if it compiles cleanly
  compiled, msg = test_compile(candidate_code)
  if compiled:
    with open(NEBULA_FILE, "w", encoding="utf-8") as f:
      f.write(candidate_code)
    print(f"SUCCESS: {NEBULA_FILE} updated and compiled cleanly.")
  else:
    print(f"COMPILE FAILED (keeping old {NEBULA_FILE}):\n{msg}")


if __name__ == "__main__":
  main()