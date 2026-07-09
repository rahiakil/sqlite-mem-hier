# Contributing to sqlite-mem-hier

Thank you for your interest in contributing.

## Development setup

```bash
sudo apt install build-essential cmake libsqlite3-dev sqlite3
git clone https://github.com/your-org/sqlite-mem-hier.git
cd sqlite-mem-hier
make test
```

## Code style

- C++17, `-Wall -Wextra -Werror` in CI
- Headers in `include/memhier/`, implementation in `src/`
- Prefer explicit types over `auto` in public APIs
- No comments that restate what the code does

## Pull requests

1. Fork and create a feature branch
2. Add tests for new behavior
3. Ensure `make test` passes
4. Keep PRs focused — one concern per PR

## Architecture decisions

Before large changes, open an issue describing:

- Which tier(s) are affected (L0–L3)
- Expected latency / memory impact
- Backward compatibility with existing `.db` files
