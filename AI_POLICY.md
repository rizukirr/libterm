# AI policy

You may use AI tools to work on libterm: coding assistants, agents, chat models. This page says what we expect when you do. The rules for the code itself are the same for everyone and live in [CONTRIBUTING.md](CONTRIBUTING.md) and [AGENTS.md](AGENTS.md).

## You are the author

You are responsible for every line you submit, whoever or whatever wrote it. Before you open a PR you should be able to explain each change in review without asking the tool again: what it does, why it is needed, and what happens on the edge cases. If you cannot, the PR is not ready.

## Disclose it in the PR

Say in the PR description whether you used AI and for what, in one line. For example: "Claude Code wrote the first draft of the fix and the test, I reviewed and reworked both." This helps reviewers and is not held against you.

Do not put AI attribution in commits. No `Co-Authored-By: <model>`, `Claude-Session:`, `Generated-by:` or similar trailers. Commit history records the people who stand behind the change. Maintainers remove such trailers before merging.

## Verify every claim

AI tools state things confidently that nobody checked. Everything in a commit message or PR description must come from something you ran:

- "The test fails without the fix" means you ran it on `main` and saw it fail.
- A benchmark number means you measured it, before and after, on the same machine.
- "Works on Windows" or "works in kitty" means you ran it there. If you could only cross-build or could not test a terminal, say so.

A PR that claims a check that was not run will be sent back.

## The quality bar does not move

AI-written code is held to the same standard as hand-written code, and reviewers look hardest where tools are weakest:

- No slowdown on the common path. Changes to rendering or input come with before and after numbers.
- No allocation per frame, cell or event, and no unbounded growth.
- No new way for terminal input to crash libterm, read out of bounds, overflow or hang. Run the sanitizers and, for decoding changes, the fuzzers.
- A test that fails without the change.

The details and commands are in [AGENTS.md](AGENTS.md). Point your agent at it: most agents read `AGENTS.md` on their own.

## Keep PRs reviewable

One logical change per PR, sized so a person can review it in one sitting. Do not let a tool reformat, rename or refactor code the change did not need. Large generated PRs that nobody can review in full will be closed with a request to split them.

## Issues and comments

Reproduce a bug yourself before reporting it. An issue should contain what you ran and what you saw, not a tool's guess at what might be wrong. Write review replies yourself, or check every word of a generated one before posting it.
