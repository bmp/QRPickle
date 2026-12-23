@AGENTS.md

## Claude Code only

- graphify skill (`.claude/skills/graphify/SKILL.md`, local, present only after graphify's own install): when the user types `/graphify`, use it before doing anything else.
- **Working with Copilot (owner 2026-12-17):** Claude leads; the owner reviews once, at the end. Hand well-defined pieces (web console, docs, tests) to the Copilot CLI in its own worktree (`copilot -s -p "<task>"` there), never in the folder Claude is editing; keep memory/threading/network firmware work yourself. Use it as the independent reviewer of Claude's diffs, read-only: `copilot -s --deny-tool write --allow-tool 'shell(git:*)' --allow-tool 'shell(grep:*)' -p "<review prompt: commits, what to look for, file:line findings or NONE>"` (about 1-2 min). Check its findings before acting on them; run tests, build and CI's clang-format before handing over. Never push, merge or flash without the owner.
