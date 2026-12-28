# Walkthroughs

| Date (UTC) | Commit | Version | Roles | Pages | UX checks failing | Findings | Report |
|---|---|---|---|---|---|---|---|
| 2026-12-28 04:15 | `a9793bc` | 1.13.0 | 1 | 38 | 0 | 22 | [walkthrough](https://claude.ai/artifact/AzbUgDEn7YQuNKUserYGzg) · [regression](https://claude.ai/artifact/UKnpszxrSkYicHpQvX7i5M) |
| 2026-12-18 00:58 | `f7382ea` | 1.11.3 | 1 | 38 | 0 | 22 | [walkthrough](https://claude.ai/artifact/AzbUgDEn7YQuNKUserYGzg) · [regression](https://claude.ai/artifact/UKnpszxrSkYicHpQvX7i5M) |
| 2026-12-18 00:03 | `bf39dc9` | 1.11.2 | 1 | 38 | 0 | 20 | [walkthrough](https://claude.ai/artifact/AzbUgDEn7YQuNKUserYGzg) · [regression](https://claude.ai/artifact/UKnpszxrSkYicHpQvX7i5M) |
| 2026-12-17 17:27 | `3074bec` | 1.10.0 | 1 | 38 | 0 | 20 | [walkthrough](https://claude.ai/artifact/AzbUgDEn7YQuNKUserYGzg) · [regression](https://claude.ai/artifact/UKnpszxrSkYicHpQvX7i5M) |
| 2026-12-17 15:46 | `e84152a` | 1.10.0 | 1 | 40 | 0 | 20 | [walkthrough](https://claude.ai/artifact/AzbUgDEn7YQuNKUserYGzg) · [regression](https://claude.ai/artifact/UKnpszxrSkYicHpQvX7i5M) |
| 2026-12-17 13:20 | `a6b62f2` | 1.10.0 | 1 | 40 | 0 | 20 | [walkthrough](https://claude.ai/artifact/AzbUgDEn7YQuNKUserYGzg) · [regression](https://claude.ai/artifact/UKnpszxrSkYicHpQvX7i5M) |
| 2026-12-17 01:45 | `6db09e9` | 1.9.0 | 1 | 40 | 0 | 20 | [walkthrough](https://claude.ai/artifact/AzbUgDEn7YQuNKUserYGzg) · [regression](https://claude.ai/artifact/UKnpszxrSkYicHpQvX7i5M) |
| 2026-12-17 00:33 | `7110da5` | 1.8.1 | 1 | 40 | 0 | 22 | [walkthrough](https://claude.ai/artifact/AzbUgDEn7YQuNKUserYGzg) · [regression](https://claude.ai/artifact/UKnpszxrSkYicHpQvX7i5M) |
| 2026-12-16 23:36 | `228f230` | 1.8.0 | 1 | 40 | 0 | 18 | [walkthrough](https://claude.ai/artifact/AzbUgDEn7YQuNKUserYGzg) · [regression](https://claude.ai/artifact/UKnpszxrSkYicHpQvX7i5M) |
| 2026-11-30 13:08 | `10ff478` | 1.7.0 | 1 | 40 | 0 | 20 | [walkthrough](https://claude.ai/artifact/AzbUgDEn7YQuNKUserYGzg) · [regression](https://claude.ai/artifact/UKnpszxrSkYicHpQvX7i5M) |
| 2026-11-30 12:16 | `d7a0b49` | 1.6.3 | 1 | 38 | 0 | 23 | [walkthrough](https://claude.ai/artifact/AzbUgDEn7YQuNKUserYGzg) · [regression](https://claude.ai/artifact/UKnpszxrSkYicHpQvX7i5M) |

One entry per `/walkthrough` (or `/full-check`) run, newest first: date, version, commit, views crawled, failing UX
checks, findings by group, the report link. Public: no names, hosts or device ids.

## 2026-11-26 — 1.4.10 (/full-check, commit 110b112)

- Views: 8 (controller page and Home Assistant dashboard × desktop 1280 / phone 390 × Basic / Advanced, each with its
  Setup page). The Home Assistant phone views were re-crawled after a harness fix (viewport tag) during the run.
- UX checks: 120 pass, 18 fail (WT-002, 015, 019, 034, 040, 046, 049, 053, 060, 066, 070, 087, 103, 109, 115, 122, 130,
  136): "Chart" leads to "Temperatures", the controller page's "Now" has no heading, phone tap targets under 40 px.
- Findings: 29 (UX-001..014 desktop, UX-101..115 phone): mobile 9, flow 6, merge 5, keep-separate 4, rename 2, move 2,
  remove 1.
- Report: https://claude.ai/artifact/AzbUgDEn7YQuNKUserYGzg (private).
