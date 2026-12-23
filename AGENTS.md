# sk-Tech-4

id Tech 4 (Doom 3, GPLv3) turned into a modern, portable engine:
WebGPU, WebAssembly, C++23. Stages 1-2 modernize it with its soul
intact, stages 3-5 grow a successor.

- [docs/roadmap.md](docs/roadmap.md): the vision and the stages. The
  user's words, don't edit without them.
- [docs/plan.md](docs/plan.md): what is done, what is next. **Read
  first, update it in the PR that changes the state.**
- [docs/decisions.md](docs/decisions.md): choices made, and what they
  beat. Append, don't relitigate.

## Rules

- Before the `stage-2-modernized-idtech4` tag, fidelity to the original
  wins: same behaviour, same architecture, existing Doom 3 content and
  mods keep working.
- New code is C++23, in the spirit of Scott Meyers. Lines are 80 chars
  at most. Match the module you are in: `idFoo` classes, tabs.
- Keep it portable: platform calls only in `sys/`, graphics API calls
  only in that API's backend.
- No feature of a later stage, no speculative abstraction, no quick
  hack left for later.
- Keep id's copyright headers. Code taken from another GPL port says so
  in the file and in the PR.
- Never commit game data, screenshots of it, or anything made from it.
  This repo is public.

## Workflow

- One task, one PR. Branch `agents/<area>-<slug>` from a fresh
  `origin/master`, in `~/worktrees/sk-Tech-4/`.
- Titles are Conventional Commits, 72 chars at most. The footer is
  `Assisted-by: <model>` and nothing else.
- A PR says what was run to check it, and what was not checked.
- The lead reviews and squash merges.

## Test content

The free Doom 3 demo lives in `~/assets/doom3-demo/`, outside git.
