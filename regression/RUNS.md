# Regression runs

| Date (UTC) | Commit | Version | Audit | Pass | Fail | Skip | Manual due | Failing IDs | Findings | Report |
|---|---|---|---|---|---|---|---|---|---|---|
| 2026-12-28 04:15 | `a9793bc` | 1.13.0 | full (full check) | 725 | 5 | 14 | 20 | QA-005, QA-006, QA-014, QA-016, QA-015 | 1 high, 2 medium, 10 low, 2 info | [regression](https://claude.ai/artifact/UKnpszxrSkYicHpQvX7i5M) · [walkthrough](https://claude.ai/artifact/AzbUgDEn7YQuNKUserYGzg) |
| 2026-12-18 00:58 | `f7382ea` | 1.11.3 | full (full check) | 711 | 4 | 21 | 20 | QA-005, QA-006, QA-014, QA-015 | 2 low, 2 info | [regression](https://claude.ai/artifact/UKnpszxrSkYicHpQvX7i5M) · [walkthrough](https://claude.ai/artifact/AzbUgDEn7YQuNKUserYGzg) |
| 2026-12-18 00:03 | `bf39dc9` | 1.11.2 | full (full check) | 711 | 4 | 21 | 20 | QA-005, QA-006, QA-014, QA-015 | 1 medium, 10 low, 3 info | [regression](https://claude.ai/artifact/UKnpszxrSkYicHpQvX7i5M) · [walkthrough](https://claude.ai/artifact/AzbUgDEn7YQuNKUserYGzg) |
| 2026-12-17 17:27 | `3074bec` | 1.10.0 | full (full check) | 697 | 4 | 21 | 18 | QA-005, QA-006, QA-014, QA-015 | 4 low, 3 info | [regression](https://claude.ai/artifact/UKnpszxrSkYicHpQvX7i5M) · [walkthrough](https://claude.ai/artifact/AzbUgDEn7YQuNKUserYGzg) |
| 2026-12-17 15:46 | `e84152a` | 1.10.0 | full (full check) | 696 | 4 | 21 | 18 | QA-005, QA-006, QA-014, QA-015 | 2 high, 4 medium, 4 low, 2 info | [regression](https://claude.ai/artifact/UKnpszxrSkYicHpQvX7i5M) · [walkthrough](https://claude.ai/artifact/AzbUgDEn7YQuNKUserYGzg) |
| 2026-12-17 13:20 | `a6b62f2` | 1.10.0 | full (full check) | 684 | 4 | 21 | 18 | QA-005, QA-006, QA-014, QA-015 | 1 high, 8 medium, 6 low, 2 info | [regression](https://claude.ai/artifact/UKnpszxrSkYicHpQvX7i5M) · [walkthrough](https://claude.ai/artifact/AzbUgDEn7YQuNKUserYGzg) |
| 2026-12-17 01:45 | `6db09e9` | 1.9.0 | full (full check) | 641 | 0 | 30 | 16 | none | 1 medium, 2 low, 2 info | [regression](https://claude.ai/artifact/UKnpszxrSkYicHpQvX7i5M) · [walkthrough](https://claude.ai/artifact/AzbUgDEn7YQuNKUserYGzg) |
| 2026-12-17 00:33 | `7110da5` | 1.8.1 | full (full check) | 632 | 0 | 30 | 14 | none | 1 medium, 5 low, 1 info | [regression](https://claude.ai/artifact/UKnpszxrSkYicHpQvX7i5M) · [walkthrough](https://claude.ai/artifact/AzbUgDEn7YQuNKUserYGzg) |
| 2026-12-16 23:36 | `228f230` | 1.8.0 | full (full check) | 621 | 0 | 28 | 14 | none | 2 medium, 4 low, 4 info | [regression](https://claude.ai/artifact/UKnpszxrSkYicHpQvX7i5M) · [walkthrough](https://claude.ai/artifact/AzbUgDEn7YQuNKUserYGzg) |
| 2026-11-30 13:08 | `10ff478` | 1.7.0 | full (full check) | 604 | 3 | 7 | 12 | LIVE-001, LIVE-002, LIVE-008 | 2 medium, 3 low, 3 info | [regression](https://claude.ai/artifact/UKnpszxrSkYicHpQvX7i5M) · [walkthrough](https://claude.ai/artifact/AzbUgDEn7YQuNKUserYGzg) |
| 2026-11-30 12:16 | `d7a0b49` | 1.6.3 | full (full check) | 563 | 3 | 3 | 12 | LIVE-001, LIVE-002, LIVE-008 | 2 medium, 5 low, 4 info | [regression](https://claude.ai/artifact/UKnpszxrSkYicHpQvX7i5M) · [walkthrough](https://claude.ai/artifact/AzbUgDEn7YQuNKUserYGzg) |
| 2026-11-26 10:00 | `110b112` | 1.4.10 | full (full check) | 772 | 19 | 2 | 11 | QA-001, WT-002, 015, 019, 034, 040, 046, 049, 053, 060, 066, 070 +7 | medium 4, low 7, info 11 | [regression](https://claude.ai/artifact/UKnpszxrSkYicHpQvX7i5M) · [walkthrough](https://claude.ai/artifact/AzbUgDEn7YQuNKUserYGzg) |

One entry per full run (newest first): version, totals, failing check IDs, finding IDs, report link.
No real names, hosts or device ids: this file is public.

## 2026-11-26 — 1.4.10 (/full-check, commit 110b112)

- Totals: 652 pass, 1 fail, 11 manual, 2 skip in the regression stages (+ walkthrough: 120 pass, 18 fail).
- Stages: ci 18, quality 12 (+1 fail), core 13, firmware 15 (+1 skip), sim 119, device 188 (+1 skip), page 36,
  integration 37, package 104, live 8, manual 11. About 10 min locally with the compile and the walkthrough side by side.
- Failing checks: QA-001 (four unused imports in test code); walkthrough WT-002, 015, 019, 034, 040, 046, 049, 053, 060,
  066, 070, 087, 103, 109, 115, 122, 130, 136 (menu labels vs headings, phone tap targets).
- Findings: BUG-001..003 (medium), BUG-004..005 (low); SEC-002 (medium), SEC-001/003/004 (low), SEC-005..011 (info);
  LAN-001..002 (low), LAN-003..006 (info). No critical or high.
- Report: https://claude.ai/artifact/UKnpszxrSkYicHpQvX7i5M (private). Walkthrough: see WALKTHROUGHS.md.

## 2026-11-25 — 1.4.8 (reviews on 1.4.4)

- Totals: 515 pass, 0 fail, 9 manual, 2 skip (the firmware compiles: done by the release build).
- Stages: ci 16, core 12, firmware 13 (+2 skip), sim 112, device 178, page 36, integration 37, package 103, live 8,
  manual 9. About 23 min locally without the compile; a release, push to verified install, about 10 min.
- Failing checks: none (INT-013 failed once by chance: a flaky test, fixed).
- Findings (reviewed on 1.4.4; all fixed in 1.4.5/1.4.6): BUG-001..003 (1 high, 2 low), SEC-001..006 (2 low, 4 info).
  32 security claims checked on 1.4.4, 4 didn't hold (reworded or fixed in 1.4.6).
- Report: https://claude.ai/artifact/UKnpszxrSkYicHpQvX7i5M (private)

## 2026-11-24 — 1.4.3

- Totals: 491 pass, 0 fail, 9 manual, 1 skip (50 features catalogued, all passing or manual).
- Stages: ci 16, core 12, firmware 15 (+1 skip), sim 99, device 178, page 36, integration 36, package 91, live 8,
  manual 9.
- Failing checks: none.
- Findings (threat model: docs/security.md): BUG-001..003 (1 high, 2 medium), SEC-001..005 (1 low, 4 info).
  36 security claims checked, 2 don't hold (SEC-001/004, SEC-002).
- Report: https://claude.ai/artifact/JgWUwkGYu3pjQ3J6aCbPqu (private)

## 2026-11-24 — 1.4.2

- Totals: 484 pass, 0 fail, 9 manual, 1 skip (50 features catalogued, all passing or manual).
- Stages: ci 16, core 12, firmware 15 (+1 skip), sim 93, device 178, page 36, integration 36, package 90, live 8,
  manual 9.
- Failing checks: none.
- Findings (threat model: docs/security.md): BUG-001..007 (1 high, 4 medium, 2 low), SEC-001..008 (5 low, 3 info).
  34 security claims checked, 2 don't hold (SEC-002/003, SEC-006).
- Report: https://claude.ai/artifact/2xHCJUGZUhaPT4jgUGxV3f (private)

## 2026-11-24 — 1.4.0 (first run)

- Totals: 464 pass, 0 fail, 9 manual, 1 skip (465 automated checks; 50 features catalogued, all passing or manual).
- Stages: ci 16, core 12, firmware 11 (+1 skip: no-HA build is config only), sim 87, device 176, page 36,
  integration 36, package 82, live 8, manual 9.
- Failing checks: none.
- Findings: BUG-001..011 (3 medium, 7 low, 1 info), SEC-001..015 (3 medium, 8 low, 4 info). Docs: 17 security
  claims checked, 4 don't hold (SEC-002, SEC-004, SEC-007, SEC-013).
- Coverage gaps: no restart during a keep or Turbo step; the host build has no standalone component (watchdog,
  update guard, controller-side Local only only unit-tested or manual).
- Report: https://claude.ai/artifact/35m3zZqHzWSN6eNaNYwqbv (private)
