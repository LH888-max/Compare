## Summary

- What does this PR change and why?
- Related issue(s): #

## Verification Checklist

- [ ] `pwsh -NoProfile -File Source/tools/lint_diff.ps1` passes
- [ ] `python Source/tools/sync_i18n.py --check` passes (`0` unwrapped CJK, `0` missing/unfinished translations)
- [ ] `pwsh -NoProfile -File Source/tools/check_refactor_ledger.ps1 -Mode All` passes
- [ ] `pwsh -NoProfile -File Source/tools/gate.ps1 -Mode Full -OffscreenTests` passes (`0` warnings, all CTest green)
- [ ] New/changed user-facing text is wrapped in `i18n::tr(...)` and translated in `Source/translations/compare_en_US.ts`
- [ ] Regression tests added for bug fixes / new behavior
- [ ] No protected gate files (`legacy_guards.cmake`, `guard_selftest/*`, `gate.ps1`, `ci.yml`) modified without authorization
- [ ] No build/temp outputs (`_build/`, `_install/`, `Final_Releases/`) committed
