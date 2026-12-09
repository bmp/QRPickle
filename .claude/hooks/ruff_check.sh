#!/usr/bin/env bash
# PostToolUse hook (Edit|Write): lint an edited Python file in scripts/ or tools/ (ruff.toml's scope).
# Findings go back to Claude (exit 2) to fix at once; CI's pinned ruff (0.16.10) stays the authority.
f=$(jq -r '.tool_input.file_path // empty')
case "$f" in
  "$CLAUDE_PROJECT_DIR"/scripts/*.py | "$CLAUDE_PROJECT_DIR"/tools/*.py) ;;
  *) exit 0 ;;
esac
command -v ruff >/dev/null || exit 0
cd "$CLAUDE_PROJECT_DIR" || exit 0
if ! out=$(ruff check --quiet "$f" 2>&1); then
  echo "ruff check found problems in ${f#"$CLAUDE_PROJECT_DIR"/}:" >&2
  echo "$out" >&2
  exit 2
fi
exit 0
