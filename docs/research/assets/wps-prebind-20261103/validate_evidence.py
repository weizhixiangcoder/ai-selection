import json
import re
from pathlib import Path


def validate(root=None):
    root = Path(root) if root else Path(__file__).resolve().parent
    manifest = json.loads((root / "manifest.json").read_text())
    native_fields = {"event", "round", "sequence", "monotonic_us", "focused", "target_known",
                     "focused_target", "same_as_event", "same_as_latest_in", "bound_known", "bound_alive",
                     "event_same_bound", "focused_same_bound", "bound_destroyed", "foreign_focus",
                     "bound_protected", "bound_terminal"}
    names = {"READY", "BEGIN", "BARRIER", "NATIVE_CREATE", "NATIVE_DESTROY", "NATIVE_FOCUS_IN",
             "NATIVE_FOCUS_OUT", "CAPTURE_READ", "OBSERVE"}
    native = {}
    safe = {}
    base_fields = {"event", "component", "timestamp", "monotonic_ms"}
    safe_schemas = {
        "capture.gesture.press": ({"code"}, "agent", {"code": {"XRECORD"}}),
        "capture.gesture.release": ({"code"}, "agent", {"code": {"XRECORD"}}),
        "capture.ready": ({"method"}, "agent", {"method": {"primary-compat"}}),
        "selection.ready": (set(), "app", {}),
        "capture.rejected": ({"code"}, "agent", {"code": {"CAPTURE_TIMEOUT"}}),
        "selection.rejected": ({"code"}, "app", {"code": {"CAPTURE_TIMEOUT"}}),
        "writeback.capture.owner": ({"code", "elapsed_ms", "request_id"}, "agent", {"code": {"OWNER_READY"}}),
        "writeback.capture.reply": ({"code", "elapsed_ms", "request_id"}, "agent", {"code": {"CAPTURE_READY"}}),
    }
    for group in ("batch", "interrupted", "boundaries"):
        native[group] = [json.loads(line) for line in (root / group / "native-events.jsonl").read_text().splitlines()]
        safe[group] = [json.loads(line) for line in (root / group / "safe-events.jsonl").read_text().splitlines()]
        for index, event in enumerate(native[group]):
            assert set(event) == native_fields and event["event"] in names
            assert event["sequence"] == index + 1
            assert all(type(value) is bool for key, value in event.items()
                       if key not in {"event", "round", "sequence", "monotonic_us"})
            assert all(type(event[key]) is int and event[key] >= 0 for key in ("round", "sequence", "monotonic_us"))
            assert index == 0 or event["monotonic_us"] >= native[group][index - 1]["monotonic_us"]
        assert not any(event["event"].startswith("model.") or event["event"] == "writeback.finished"
                       for event in safe[group])
        for event in safe[group]:
            assert event["event"] in safe_schemas
            extra, component, enums = safe_schemas[event["event"]]
            assert set(event) == base_fields | extra and event["component"] == component
            assert re.fullmatch(r"2026-11-03T[0-9]{2}:[0-9]{2}:[0-9]{2}\.[0-9]{3}Z", event["timestamp"])
            assert all(event[key] in values for key, values in enums.items())
            assert all(type(event[key]) is int and event[key] >= 0
                       for key in ("monotonic_ms", "request_id", "elapsed_ms") if key in event)
    rows = [json.loads(line) for line in (root / "batch/rounds.jsonl").read_text().splitlines()]
    assert len(rows) == 40 and {row["round"] for row in rows} == set(range(1, 41))
    assert sum(row["capture_code"] == "CAPTURE_READY" for row in rows) == 39
    assert [row["round"] for row in rows if row["capture_code"] == "CAPTURE_TIMEOUT"] == [1]
    requests = {row["capture_request_id"] for row in rows if row["round"] != 1}
    assert len(requests) == 39 and all(type(request) is int and request > 0 for request in requests)
    assert sum(event["event"] == "CAPTURE_READ" for event in native["batch"]) == 39
    assert all(event["round"] in range(2, 41) for event in native["batch"] if event["event"] == "CAPTURE_READ")
    for row in rows:
        assert set(row) == {"round", "group", "input_started_us", "input_finished_us", "capture_code",
                            "selection_rejection", "capture_request_id", "native_capture_count",
                            "anchor_before_resume", "anchor_after_resume", "gui_resumed"}
        assert row["selection_rejection"] is None and row["gui_resumed"] is True
        assert all(type(row[key]) is bool for key in ("anchor_before_resume", "anchor_after_resume", "gui_resumed"))
        assert all(type(row[key]) is int and row[key] >= 0
                   for key in ("round", "input_started_us", "input_finished_us", "native_capture_count"))
        events = [event for event in native["batch"] if event["round"] == row["round"]]
        begins = [event for event in events if event["event"] == "BEGIN"]
        observes = [event for event in events if event["event"] == "OBSERVE"]
        captures = [event for event in events if event["event"] == "CAPTURE_READ"]
        assert len(begins) == len(observes) == 1
        for event in begins + observes + captures:
            assert event["bound_known"] and event["bound_alive"] and event["focused_same_bound"]
            assert not any(event[key] for key in ("bound_destroyed", "foreign_focus", "bound_protected", "bound_terminal"))
        assert row["group"] == ("gui_paused" if row["round"] % 2 == 0 else "normal")
        if row["round"] == 1:
            assert not captures and row["native_capture_count"] == 0 and row["capture_request_id"] is None
            rejected = [event for event in safe["batch"] if event["event"] == "selection.rejected"]
            assert len(rejected) == 1 and rejected[0]["code"] == "CAPTURE_TIMEOUT"
        else:
            assert len(captures) == row["native_capture_count"] == 1
            replies = [event for event in safe["batch"] if event["event"] == "writeback.capture.reply"
                       and event["request_id"] == row["capture_request_id"]]
            assert len(replies) == 1 and replies[0]["code"] == "CAPTURE_READY"
            assert captures[0]["event_same_bound"] and row["anchor_after_resume"]
        if row["group"] == "gui_paused":
            assert not row["anchor_before_resume"]
        next_started = next((other["input_started_us"] for other in rows
                             if other["round"] == row["round"] + 1), float("inf"))
        window = [event for event in safe["batch"]
                  if row["input_started_us"] <= event["monotonic_ms"] * 1000 < next_started]
        for name in ("capture.ready", "selection.ready", "writeback.capture.owner", "writeback.capture.reply"):
            assert sum(event["event"] == name for event in window) == (0 if row["round"] == 1 else 1)
        assert all(event["request_id"] == row["capture_request_id"] for event in window
                   if event["event"] in {"writeback.capture.owner", "writeback.capture.reply"})
    interrupted = [json.loads(line) for line in (root / "interrupted/rounds.jsonl").read_text().splitlines()]
    assert len(interrupted) == 8 and all(row["capture_code"] == "CAPTURE_READY" for row in interrupted)
    assert {row["round"] for row in interrupted} == set(range(1, 9))
    for row in interrupted:
        assert set(row) == set(rows[0])
        assert all(type(row[key]) is bool for key in ("anchor_before_resume", "anchor_after_resume", "gui_resumed"))
        assert all(type(row[key]) is int and row[key] >= 0 for key in (
            "round", "input_started_us", "input_finished_us", "native_capture_count", "capture_request_id"))
        assert row["selection_rejection"] is None and row["group"] in {"normal", "gui_paused"}
        captures = [event for event in native["interrupted"]
                    if event["round"] == row["round"] and event["event"] == "CAPTURE_READ"]
        assert len(captures) == row["native_capture_count"] == 1 and captures[0]["focused_same_bound"]
        begins = [event for event in native["interrupted"] if event["round"] == row["round"] and event["event"] == "BEGIN"]
        observes = [event for event in native["interrupted"] if event["round"] == row["round"] and event["event"] == "OBSERVE"]
        replies = [event for event in safe["interrupted"] if event["event"] == "writeback.capture.reply"
                   and event["request_id"] == row["capture_request_id"]]
        assert len(begins) == len(observes) == len(replies) == 1
        assert begins[0]["bound_known"] and begins[0]["focused_same_bound"]
        assert replies[0]["code"] == "CAPTURE_READY"
        if row["round"] == 8:
            assert observes[0]["bound_destroyed"] and not observes[0]["bound_alive"]
    assert not interrupted[-1]["anchor_after_resume"]
    boundaries = [json.loads(line) for line in (root / "boundaries/boundaries.jsonl").read_text().splitlines()]
    assert [row["scenario"] for row in boundaries] == [
        "same_uuid_restore", "same_program_other_uuid", "destroyed_then_new", "protected_at_bind",
        "terminal_at_bind", "protected_after_bind", "terminal_after_bind", "no_focus_at_bind"]
    assert all(set(row) == {"round", "scenario"} and type(row["round"]) is int
               and row["round"] == index + 1 for index, row in enumerate(boundaries))
    observations = {number: [event for event in native["boundaries"]
                             if event["round"] == number and event["event"] == "OBSERVE"] for number in range(1, 9)}
    assert all(len(observations[number]) == (2 if number == 1 else 1) for number in range(1, 9))
    for number in range(1, 9):
        begins = [event for event in native["boundaries"] if event["round"] == number and event["event"] == "BEGIN"]
        assert len(begins) == 1
        assert begins[0]["bound_known"] == begins[0]["bound_alive"] == (number not in {4, 5, 8})
        if number not in {4, 5, 8}:
            assert begins[0]["focused_same_bound"]
    assert [event["focused_same_bound"] for event in observations[1]] == [False, True]
    assert all(event["bound_known"] and event["bound_alive"] and not event["bound_destroyed"]
               for event in observations[1])
    assert observations[2][0]["foreign_focus"] and not observations[2][0]["focused_same_bound"]
    assert observations[3][0]["bound_destroyed"] and not observations[3][0]["bound_alive"]
    assert all(not observations[number][0]["bound_known"] for number in (4, 5, 8))
    assert observations[6][0]["bound_protected"] and observations[7][0]["bound_terminal"]
    assert not any(event["event"] == "CAPTURE_READ" for event in native["boundaries"])
    assert manifest["batch"] == {
        "attempts": 40, "normal_attempts": 20, "paused_attempts": 20, "ready": 39,
        "pre_capture_timeout": 1, "timeout_round": 1, "normal_ready": 19, "paused_ready": 20,
        "native_captures": 39, "no_context": 0, "bound_at_begin": 40,
        "same_UUID_at_capture": 39, "same_UUID_at_observe": 40}
    assert all(manifest[key] is False for key in (
        "production_code_changed", "UUID_values_logged", "production_binding_authenticated",
        "candidate_recovery_implemented", "production_fix_implemented", "null_context_recovery_verified",
        "boundary_refusal_implementation_tested", "native_Chinese_undo_fixed"))
    assert manifest["model_requests"] == manifest["commits_sent"] == 0
    assert manifest["interrupted"] == {"recorded_rounds": 8, "ready": 8,
                                       "round8_anchor_after_resume": False,
                                       "environment_terminated": True, "merged_with_batch": False}
    assert manifest["boundary_observations"] == 8
    assert manifest["sensitivity_fields"] == "snapshots_not_sticky_latches"
    assert set(manifest) == {
        "date", "baseline", "version", "production_code_changed", "private_bus_and_display",
        "UUID_values_logged", "native_UUID_equality_observed", "production_binding_authenticated",
        "candidate_recovery_implemented", "production_fix_implemented", "null_context_recovery_verified",
        "batch", "interrupted", "boundary_observations", "boundary_refusal_implementation_tested",
        "sensitivity_fields", "temporary_bridge_commit_hard_disabled", "model_requests", "commits_sent",
        "user_services_preserved", "private_processes_stopped", "synthetic_documents_unchanged",
        "native_Chinese_undo_fixed", "source_bridge_sha256", "source_agent_sha256", "next_gate"}
    return True


if __name__ == "__main__":
    validate()
    print("PASS prebind evidence: 40 attempts, 39 same-UUID captures, no null-recovery or production claim")
