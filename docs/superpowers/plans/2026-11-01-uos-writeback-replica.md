# UOS AI Writeback Replica Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Replicate the UOS AI writeback interaction for the already validated WPS Writer Fcitx path without weakening the existing target binding, one-shot submission, privacy, or unknown-outcome protections.

**Architecture:** Keep the existing `Capture / Check / Commit` private bridge as the transport boundary. Add a WPS Writer compatibility capability separate from certified replacement: the result window asks for confirmation, hides before submission, waits approximately 200 ms, then sends exactly one commit bound to the original session and selection. `COMMIT_SENT` remains an unconfirmed host outcome.

**Tech Stack:** C++17, Qt 6 Widgets, DTK6, QtTest, existing Xorg/Fcitx5 bridge.

**Spec:** `docs/design/14-fcitx-compatible-writeback.md`, `docs/design/18-wps-writer-primary-integration.md`, and `docs/design/06-implementation-status.md`.

## Progress checkpoint (2026-11-02)

Tasks 1–3 are implemented in source with focused regression evidence. The follow-up original-host focus restoration is committed as `5610804`; phase diagnostics are the current minimal slice. Installed prior-payload UI failure, source/extracted-payload visible replacement, intermittent focus timeout and incomplete WPS single-step undo remain separate findings. Task 4 is not fully accepted: the newest package still requires normal administrator installation and installed-product WPS verification; the full desktop suite is not certified. See `docs/research/wps-writeback-installed-focus-validation-20261102.md` and `docs/research/wps-focus-diagnostics-validation-20261102.md`.

## Global Constraints

- Support Xorg only; Wayland is out of scope for this increment.
- Do not use CLIPBOARD, simulate Ctrl+C/Ctrl+V, or use AT-SPI delete-plus-insert as replacement.
- Do not call a compatibility submission an authenticated atomic replacement or independent insertion.
- Preserve token/session/target binding, one-shot submission, sensitive/terminal guards, and no automatic retry after an unknown outcome.
- Keep the WPS Writer compatibility route opt-in and separately labeled from certified writeback.
- Update `docs/design/`, `debian/changelog`, and Git history with each implementation slice.

### Task 1: Lock the WPS compatibility capability in tests

**Files:**
- Modify: `tests/integration/scope_controller_tests.cpp`
- Modify: `tests/integration/agent_wake_tests.cpp`
- Modify: `tests/unit/result_visual_tests.cpp`

- [x] Add failing coverage proving a WPS Writer read-only snapshot can expose compatibility writeback only after explicit confirmation.
- [x] Add failing coverage proving normal non-WPS read-only and experiment mode remain blocked.
- [x] Add failing coverage proving the result panel is hidden while the delayed commit is pending.
- [x] Add failing coverage proving one transaction cannot be submitted twice and unknown outcomes are not retried.

### Task 2: Add UOS-style interaction timing

**Files:**
- Modify: `src/app/controller.h`
- Modify: `src/app/controller.cpp`
- Modify: `src/ui/resultpanel.h`
- Modify: `src/ui/resultpanel.cpp`

- [x] Add a dedicated WPS compatibility capability flag and keep certified capability semantics unchanged.
- [x] On confirmed writeback, hide the result panel and schedule the existing bound commit after 200 ms.
- [x] Revalidate session, selection, capability, and target state before sending the single commit.
- [x] Restore the panel with a bilingual status on pre-submit failure; preserve unknown-outcome handling after dispatch.

### Task 3: Open only the validated WPS Fcitx lease

**Files:**
- Modify: `src/selection-agent/agent.cpp`
- Modify: `src/selection-agent/agent.h`

- [x] Allow a Fcitx write lease for WPS Writer compatibility snapshots while retaining read-only capture semantics.
- [x] Keep the experiment, embedded sources, terminals, sensitive/password guards, and all source identity checks intact.
- [x] Report capability metadata that distinguishes compatibility submission from certified replacement.

### Task 4: Verify and record the slice

**Files:**
- Modify: `docs/design/06-implementation-status.md`
- Modify: `docs/design/14-fcitx-compatible-writeback.md`
- Modify: `debian/changelog`

- [ ] Run focused tests, the full CTest suite, design validation, and the Debian build.
- [ ] Install the resulting package and repeat the open WPS Writer DOCX validation without saving user data.
- [ ] Record any failed or unverified host behavior explicitly; do not expand the certification claim.
- [ ] Commit the completed slice with a focused message.
