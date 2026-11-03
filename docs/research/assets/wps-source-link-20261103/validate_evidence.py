import json
import re
from pathlib import Path


def validate():
    root = Path(__file__).resolve().parent
    manifest = json.loads((root / "manifest.json").read_text())
    assert set(manifest) == {
        "date", "baseline", "version", "production_code_changed", "private_bus_and_display", "model_requests",
        "commits_sent", "process_ownership_observed", "document_semantic_identity_proven",
        "production_source_binding_authenticated", "null_capture_same_UUID_observed",
        "recovery_algorithm_implemented", "production_fix_implemented", "native_Chinese_undo_fixed",
        "private_processes_stopped", "user_services_preserved", "synthetic_documents_unchanged",
        "source_bridge_sha256", "source_agent_sha256", "groups", "upstream_sources"}
    assert manifest["date"] == "2026-11-03"
    assert manifest["baseline"] == "bf59740" and manifest["version"] == "0.1.15"
    assert all(manifest[key] is False for key in (
        "production_code_changed", "document_semantic_identity_proven", "production_source_binding_authenticated",
        "recovery_algorithm_implemented", "production_fix_implemented", "native_Chinese_undo_fixed"))
    assert manifest["model_requests"] == manifest["commits_sent"] == 0
    assert set(manifest["groups"]) == {"interface_only", "strict_focus_in"}
    native_boolean_fields = {
        "focused", "target_known", "focused_target", "same_as_event", "same_as_latest_in",
        "bound_known", "bound_alive", "event_same_bound", "focused_same_bound", "bound_destroyed",
        "foreign_focus", "bound_protected", "bound_terminal"}
    native_integer_fields = {"round", "sequence", "monotonic_us"}
    event_names = {"READY", "BEGIN", "BARRIER", "CAPTURE_READ", "OBSERVE", "NATIVE_CREATE",
                   "NATIVE_DESTROY", "NATIVE_FOCUS_IN", "NATIVE_FOCUS_OUT"}
    for group, expected_failures in (("interface_only", [6, 15, 16]), ("strict_focus_in", [14])):
        rows = [json.loads(line) for line in (root / group / "source-rounds.jsonl").read_text().splitlines()]
        native = [json.loads(line) for line in (root / group / "native-events.jsonl").read_text().splitlines()]
        safe = [json.loads(line) for line in (root / group / "safe-events.jsonl").read_text().splitlines()]
        assert len(rows) == 20 and {row["round"] for row in rows} == set(range(1, 21))
        for row in rows:
            assert set(row) == {"round", "host_and_document_pid_differ", "document_before",
                                "document_after", "host_before", "unrelated_before"}
            assert type(row["round"]) is int and row["host_and_document_pid_differ"] is True
            assert row["document_before"] == row["document_after"] == "PID_MATCH"
            assert row["host_before"] == row["unrelated_before"] == "PID_MISMATCH"
        for index, event in enumerate(native):
            assert set(event) == native_boolean_fields | native_integer_fields | {"event"}
            assert event["event"] in event_names and event["sequence"] == index + 1
            assert all(type(event[key]) is bool for key in native_boolean_fields)
            assert all(type(event[key]) is int and event[key] >= 0 for key in native_integer_fields)
            assert index == 0 or event["monotonic_us"] >= native[index - 1]["monotonic_us"]
        base = {"event", "component", "timestamp", "monotonic_ms"}
        schemas = {
            "capture.ready": ({"method"}, "agent", {"method": {"primary-compat"}}),
            "selection.ready": (set(), "app", {}),
            "writeback.capture.owner": ({"code", "request_id", "elapsed_ms"}, "agent", {"code": {"OWNER_READY"}}),
            "writeback.capture.reply": ({"code", "request_id", "elapsed_ms"}, "agent",
                                        {"code": {"CAPTURE_READY", "CAPTURE_NO_CONTEXT"}}),
        }
        for event in safe:
            assert event["event"] in schemas
            extra, component, enums = schemas[event["event"]]
            assert set(event) == base | extra and event["component"] == component
            assert re.fullmatch(r"2026-11-03T[0-9]{2}:[0-9]{2}:[0-9]{2}\.[0-9]{3}Z", event["timestamp"])
            assert all(event[key] in values for key, values in enums.items())
            assert all(type(event[key]) is int and event[key] >= 0
                       for key in ("monotonic_ms", "request_id", "elapsed_ms") if key in event)
        captures = [event for event in native if event["event"] == "CAPTURE_READ"]
        replies = [event for event in safe if event["event"] == "writeback.capture.reply"]
        assert len(captures) == len(replies) == 20
        assert {event["round"] for event in captures} == set(range(1, 21))
        assert {event["request_id"] for event in replies} == set(range(1, 21))
        assert all(sum(event["event"] == name for event in safe) == 20 for name in schemas)
        failures = []
        for number in range(1, 21):
            events = [event for event in native if event["round"] == number]
            begins = [event for event in events if event["event"] == "BEGIN"]
            observes = [event for event in events if event["event"] == "OBSERVE"]
            captured = [event for event in captures if event["round"] == number]
            assert len(begins) == len(observes) == len(captured) == 1
            capture = captured[0]
            assert begins[0]["sequence"] < capture["sequence"] < observes[0]["sequence"]
            interval = [event for event in events
                        if begins[0]["sequence"] <= event["sequence"] <= observes[0]["sequence"]]
            assert all(event["event_same_bound"] for event in interval if event["event"] == "NATIVE_FOCUS_IN")
            for key in ("foreign_focus", "bound_destroyed"):
                sticky = False
                for event in interval:
                    assert not sticky or event[key]
                    sticky = sticky or event[key]
            reply = next(event for event in replies if event["request_id"] == number)
            owners = [event for event in safe if event["event"] == "writeback.capture.owner"
                      and event["request_id"] == number]
            assert len(owners) == 1
            assert begins[0]["monotonic_us"] - 1000 <= owners[0]["monotonic_ms"] * 1000
            assert owners[0]["monotonic_ms"] * 1000 <= capture["monotonic_us"] + 1000
            assert capture["monotonic_us"] - 1000 <= reply["monotonic_ms"] * 1000
            assert reply["monotonic_ms"] * 1000 <= observes[0]["monotonic_us"] + 1000
            assert reply["code"] == ("CAPTURE_READY" if capture["focused"] else "CAPTURE_NO_CONTEXT")
            for event in begins + observes + captured:
                assert event["bound_known"] and event["bound_alive"]
                assert not any(event[key] for key in ("bound_destroyed", "foreign_focus", "bound_protected", "bound_terminal"))
            assert begins[0]["focused_same_bound"] and observes[0]["focused_same_bound"]
            assert capture["focused_same_bound"] == capture["focused"]
            if not capture["focused"]:
                previous = next(event for event in reversed(native) if event["sequence"] < capture["sequence"]
                                and event["event"] == "NATIVE_FOCUS_OUT")
                after = next(event for event in native if event["sequence"] > capture["sequence"]
                             and event["event"] == "NATIVE_FOCUS_IN")
                assert previous["round"] == after["round"] == number
                assert begins[0]["sequence"] <= previous["sequence"] < capture["sequence"] < after["sequence"] <= observes[0]["sequence"]
                assert previous["event_same_bound"] and after["event_same_bound"]
                assert not any(event["event"] == "NATIVE_DESTROY" for event in native
                               if previous["sequence"] < event["sequence"] < after["sequence"])
                failures.append({"round": number,
                                 "out_before_us": capture["monotonic_us"] - previous["monotonic_us"],
                                 "in_after_us": after["monotonic_us"] - capture["monotonic_us"],
                                 "next_focus_same_bound": after["event_same_bound"],
                                 "bound_alive_at_capture": capture["bound_alive"]})
        assert [row["round"] for row in failures] == expected_failures
        assert manifest["groups"][group] == {
            "attempts": 20, "document_PID_matches_before": 20, "document_PID_matches_after": 20,
            "host_PID_mismatches": 20, "unrelated_PID_mismatches": 20, "native_captures": 20,
            "capture_ready": 20 - len(failures), "capture_no_context": len(failures),
            "null_intervals": failures, "same_process_distinct_UUIDs_both_match": True}
        counterexample = json.loads((root / group / "same-process.json").read_text())
        assert counterexample == {"distinct_UUIDs": True, "same_program": True, "same_sender_process": True,
                                  "results": ["PID_MATCH", "PID_MATCH"], "document_identity_proven": False}
    return True


if __name__ == "__main__":
    validate()
    print("PASS source-link evidence: separate 20-round groups, process-only match, same-UUID gaps not a recovery implementation")
