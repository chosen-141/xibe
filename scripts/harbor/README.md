# Running xibe on Terminal-Bench (Harbor)

[Harbor](https://harborframework.com) runs Terminal-Bench 2.x and the other
harness benchmarks, and is how the leaderboard numbers for Claude Code,
Codex, OpenCode and Pi are produced. `xibe_agent.py` adds xibe as a Harbor
*installed agent*, the same kind as those. It puts the static xibe release
binary in each task container and runs `xibe run` headless, with the full
agent loop, tools and subagents. It does not use an ACP bridge.

## Run

You need Docker (or a Harbor cloud sandbox: Daytona, Modal, E2B…) and a
model key.

```sh
python3 -m venv ~/.venvs/harbor && ~/.venvs/harbor/bin/pip install harbor
export ANTHROPIC_API_KEY=...        # or CLAUDE_CODE_OAUTH_TOKEN, OPENAI_API_KEY, OPENROUTER_API_KEY…

# a smoke test first
PYTHONPATH=scripts/harbor ~/.venvs/harbor/bin/harbor run \
    -t hello-world/hello-world -a xibe_agent:Xibe -m anthropic/claude-opus-4-5

# Terminal-Bench 2.0, 4 tasks at a time
PYTHONPATH=scripts/harbor ~/.venvs/harbor/bin/harbor run \
    -d terminal-bench@2.0 -a xibe_agent:Xibe -m anthropic/claude-opus-4-5 -n 4

# the same tasks with another harness, same model, for comparison
~/.venvs/harbor/bin/harbor run -d terminal-bench@2.0 -a claude-code -m anthropic/claude-opus-4-5 -n 4
```

`-m provider/model` uses Harbor's provider names. `anthropic`, `openai`,
`openrouter`, `gemini`, `groq`, `together`, `cerebras`, `deepseek`, `xai`,
`mistral` and `fireworks` map to xibe's built-in providers. `--base-url URL`
points xibe at any OpenAI-compatible server. Anthropic models can't take a
custom base URL.

## Options

Pass options as `--ak name=value`:

| option | default | |
| --- | --- | --- |
| `version` | latest release | e.g. `0.9.83`; fetched once on the host into `~/.cache/xibe-harbor/` and checked against the release's SHA256SUMS |
| `binary` | | a local Linux xibe to upload instead, e.g. an unreleased build. Task images vary, so use a static (musl) one: see the Alpine step in `.github/workflows/release.yml` |
| `reasoning_effort` | `high` | xibe `--effort`; also set by Harbor's `--effort` |
| `max_turns` | `500` | xibe `--max-turns` |
| `skip_install` | `false` | use the xibe already in the image |

Each run sets `--sandbox off --workspace /`, because the container is already
the sandbox and tasks touch any path. It also sets `--timeout 24h`, because
Harbor enforces the task's own time limit.

## Output

Each trial's `agent/` folder holds:

- `xibe.jsonl`: the stream-json transcript.
- `xibe-events.jsonl`: `--events` timing, tool and usage lines, plus stderr.
- `xibe.exit`: xibe's exit code.
- `trajectory.json`: an ATIF trajectory built from the transcript, with token totals in the trial result.

Exits 1 (gave up or ran out of turns), 5 (context full) and 124 still go to
the verifier, so they score instead of failing the trial. Provider and auth
failures (3) and bad usage (2) are harness errors.

## Test without Docker

```sh
/path/to/venv/bin/python scripts/harbor/test_xibe_agent.py build/xibe      # a local build
/path/to/venv/bin/python scripts/harbor/test_xibe_agent.py release         # the release download
```

This drives the agent class through install, run and ATIF conversion. It
runs commands on this machine instead of in a container, and uses
`tests/acp/fake_openai_server.py` as the model, so it spends nothing.
