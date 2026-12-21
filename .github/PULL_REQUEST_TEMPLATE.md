## Summary


## AI use
<!-- None, or one line on which tool you used and for what. See AI_POLICY.md. -->


## Checklist
- [ ] `clang-format -i` (v22) run on touched C/H files
- [ ] `ctest --test-dir build` green locally
- [ ] New behavior has a test that fails without the change
- [ ] Hot path touched: before and after numbers are in the summary
- [ ] ASan and UBSan green, fuzzers run if input decoding changed
- [ ] Every claim above comes from something I ran, and what I could not run is stated
- [ ] No AI attribution trailers in the commits
- [ ] Conventional commit message(s)
- [ ] `ROADMAP.md` / `CHANGELOG.md` updated if behavior changed
- [ ] Windows-touching changes: MinGW cross-build checked (see CONTRIBUTING)
