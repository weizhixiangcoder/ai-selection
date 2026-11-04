#!/usr/bin/env python3
import csv
import hashlib
import itertools
import json
import re
import runpy
from pathlib import Path


ROOT = Path(__file__).resolve().parent
PROJECT_ROOT = ROOT.parent.parent
contract = json.loads((ROOT / "design-contract.json").read_text())
requirements = list(csv.DictReader((ROOT / "04-requirements.csv").open(newline="")))
design = {
    name: (ROOT / name).read_text()
    for name in ("01-architecture.md", "02-detailed-design.md", "03-verification-and-delivery.md", "05-decisions-and-risks.md")
}
errors = []
checks = []


def check(name, condition, detail):
    checks.append((name, detail))
    if not condition:
        errors.append(name)


requirement_ids = {row["id"] for row in requirements}
lock_scope = contract["session_lock_scope"]
check(
    "session_lock_out_of_current_scope",
    lock_scope["version"] == "0.1.17"
    and lock_scope["design_id"] == "D27"
    and lock_scope["requirement_id"] == "R46"
    and lock_scope["acceptance_id"] == "T44"
    and not any(lock_scope[field] for field in (
        "query_enabled", "subscription_enabled", "polling_enabled", "unknown_blocks_capture",
        "automatic_lock_pause_supported", "fabricated_unlocked_state"))
    and all(lock_scope[field] for field in (
        "x11_connection_required", "disconnect_cancels_work", "source_and_writeback_guards_preserved")),
    "no lock service dependency or false unlocked claim; keep X11 and source/writeback guards",
)
experiment = contract["uos_primary_experiment"]
experiment_evidence = json.loads((ROOT / experiment["verification"]["evidence"]).read_text())
experiment_capture = experiment["capture"]
experiment_process = experiment["process_restrictions"]
experiment_risks = experiment["risk_limits"]
check(
    "uos_experiment_explicit_activation_and_rollback",
    experiment["cli_flag"] == "--uos-compat-experiment"
    and not any(experiment[field] for field in ("enabled_by_default", "persistent_setting", "autostart_flag"))
    and experiment["restart_required"] and experiment["capture_requires_primary_compatibility"]
    and experiment["disabled_compatibility_capture"] == "strict_default"
    and experiment["full_rollback"] == "exit_and_restart_without_flag"
    and experiment["backend"] == "existing_xrecord_xcb_primary_real_gui"
    and not experiment["uos_dependency"] and not experiment["host_bridge"],
    "explicit nonpersistent process flag plus PRIMARY compatibility; strict capture rollback does not end process restrictions",
)
check(
    "uos_experiment_release_join_and_frozen_readonly_snapshot",
    experiment_capture["new_primary_and_release_join"] == "schedule_immediately_after_both"
    and experiment_capture["maximum_primary_requests_per_gesture"] == 1
    and experiment_capture["capture_release_deadline_ms"] == contract["timing_ms"]["capture_release_deadline"] == 1200
    and all(experiment_capture[field] for field in (
        "original_source_binding_required", "single_read_in_flight", "read_only", "ready_snapshot_frozen"))
    and not any(experiment_capture[field] for field in (
        "atspi_precondition", "atspi_range_or_privacy_read", "active_host_equality_required",
        "read_before_release", "automatic_retry", "deadline_extension", "privacy_verified",
        "focus_change_alone_invalidates_ready", "later_primary_updates_snapshot", "rebind_to_new_active_window"))
    and experiment_capture["capture_method"] == "primary-compat"
    and experiment_capture["write_capability"] == "unsupported",
    "one PRIMARY read after both signals, no AT-SPI precondition, original binding retained across focus changes; frozen unverified read-only result",
)
check(
    "uos_experiment_preserves_source_and_cancellation_guards",
    set(experiment_capture["preserved_guards"]) == {
        "original_source_xres_pid_executable_start_time", "viewable_parent_chain",
        "original_coordinate_hit", "host_and_document_hidden_policy",
        "original_press_timestamp_and_ordering", "fresh_related_owner_revision",
        "reply_owner_revision_consistency", "candidate_session_generation",
        "length_utf8_validation", "sensitive_classification", "cancel_and_late_reply_isolation",
    }
    and set(experiment_capture["terminal_events"]) == {
        "source_destroy", "source_unmap", "source_reparent", "source_identity_invalid",
        "outside_click", "scroll", "escape", "hidden", "disabled",
        "desktop_disconnected", "ipc_end", "new_gesture", "policy_update",
    },
    "original source identity, visible ancestry, coordinate, fresh revision and terminal cancellation remain required",
)
check(
    "uos_experiment_process_wide_no_model_or_write",
    experiment_process["scope"] == "entire_flagged_process_even_when_primary_compatibility_disabled"
    and not any(experiment_process[field] for field in (
        "model_requests_allowed", "connection_test_requests_allowed", "writeback_allowed",
        "fcitx_lease_allowed", "consent_or_policy_can_override")),
    "all model requests including connection tests and every write/lease prohibited for the entire flagged process",
)
check(
    "uos_experiment_risks_and_unverified_host_are_explicit",
    experiment_risks["local_password_capture_possible"]
    and experiment_risks["single_primary_may_not_be_final_selection"]
    and not any(experiment_risks[field] for field in (
        "protected_control_exclusion_guaranteed", "all_keyboard_input_invalidates_snapshot",
        "model_write_block_eliminates_local_capture_risk", "content_or_secret_logging",
        "clipboard_read", "simulated_copy", "ocr_fallback", "trim_text", "clear_host_primary",
        "pdf_in_acceptance_scope", "real_wps_verified", "formal_host_or_write_certification"))
    and experiment["status"] == "installed_synthetic_docx_minimal_passed_not_certified"
    and experiment["verification"]["drag_monitored_passed"] == 20
    and experiment["verification"]["double_click_monitored_passed"] == 20
    and experiment["verification"]["same_anchor_minimum_observed_span_ms"] >= 2100
    and experiment["verification"]["model_and_writeback_log_events"] == 0
    and not experiment["verification"]["full_debug_regression_passed"]
    and not experiment["verification"]["formal_default_adoption_approved"]
    and experiment_evidence["monitored_summary"]["all_passed"]
    and len(experiment_evidence["same_anchor_monitored"]) == 40
    and all(sum(item["gesture"] == gesture for item in experiment_evidence["same_anchor_monitored"]) == 20
            for gesture in ("drag", "double"))
    and all(item["highlight_positive"] and item["agent_ready"] and item["gui_ready"]
            and item["same_anchor_sampled_2s"] and item["observed_span_ms"] >= 2100
            and item["anchor_at_2s"] and item["menu_after_click"]
            for item in experiment_evidence["same_anchor_monitored"]),
    "local password/keyboard/intermediate-selection risks remain; installed synthetic DOCX 20+20 evidence is not formal host/default certification or full regression PASS",
)
experiment_spec = ROOT / experiment["design_document"]
experiment_requirements = [row for row in requirements if row["id"] == experiment["requirement_id"]]
check(
    "uos_experiment_document_and_requirement_traceability",
    experiment["design_document"] == "17-uos-primary-experiment.md" and experiment_spec.exists()
    and experiment["requirement_id"] == "R36" and len(experiment_requirements) == 1
    and experiment["design_section"] == "D20" and experiment["decision_id"] == "ADR-030"
    and experiment["acceptance_id"] == "T37"
    and "D20." in design["02-detailed-design.md"]
    and "ADR-030" in design["05-decisions-and-risks.md"]
    and "T37." in design["03-verification-and-delivery.md"]
    and experiment_requirements[0]["design_sections"] == "D20;P01"
    and experiment_requirements[0]["acceptance_tests"] == "T37",
    "17th chapter is the approved authority; D20/ADR-030/T37 and R36 trace the isolated experiment, not a runtime PASS",
)
capture = contract["selection_capture"]
check(
    "uos_experiment_does_not_replace_default_strict_contracts",
    capture["preferred"] == "atspi" and capture["recognized_unknown_and_password_rejected"]
    and capture["primary_compatibility"]["explicit_denial_blocks"]
    and capture["primary_event_wakeup"]["existing_privacy_routes_required"]
    and not capture["primary_event_wakeup"]["snapshot_retention_changed"]
    and contract["fcitx_compatible_writeback"]["enabled_by_default"]
    and contract["prd_chapters_8_10"]["explicit_privacy_denials_not_configurable"],
    "base capture/privacy/write contracts remain intact; explicit experiment and chapter-18 Writer exceptions are separately scoped",
)
writer = contract.get("wps_writer_primary", {})
writer_identity = writer.get("identity", {})
writer_capture = writer.get("capture", {})
writer_model = writer.get("model_policy", {})
writer_risks = writer.get("risk_limits", {})
writer_verification = writer.get("verification", {})
writer_evidence = json.loads((ROOT / writer_verification["evidence"]).read_text())
writer_compatibility_lease = writer_capture.get("compatibility_lease", {})
check(
    "wps_writer_normal_start_and_strict_rollback",
    all(writer.get(field) is True for field in (
        "enabled_on_normal_start", "autostart_uses_same_route", "primary_compatibility_required",
        "disabled_compatibility_clears_consent"))
    and writer.get("experiment_flag_required") is False
    and writer.get("compatibility_configuration_key") == "capture/primaryCompatibility"
    and writer.get("disabled_or_unmatched_route") == "selection_capture",
    "normal/autostart Writer route requires existing compatibility setting; disabling revokes consent and restores strict capture",
)
check(
    "wps_writer_exact_identity_and_bounded_class",
    writer_identity.get("host_executable") == "/opt/kingsoft/wps-office/office6/wpsoffice"
    and writer_identity.get("document_executable") == "/opt/kingsoft/wps-office/office6/wps"
    and writer_identity.get("wm_class") == "wps\0wps\0"
    and writer_identity.get("wm_class_window") == "bound_document"
    and writer_identity.get("wm_class_type") == "STRING"
    and writer_identity.get("wm_class_format") == 8 and writer_identity.get("wm_class_maximum_bytes") == 256
    and all(writer_identity.get(field) is True for field in (
        "positive_distinct_pids", "nonzero_distinct_windows", "nonempty_start_times",
        "valid_embedded_binding_required", "xres_and_viewable_parent_chain_required", "reject_truncated_class"))
    and all(writer_identity.get(field) is False for field in (
        "title_or_extension_matching", "similar_path_matching", "same_pid_popup_association")),
    "only exact current wpsoffice/wps identities and complete STRING/8 document WM_CLASS; no title, path-prefix or popup inference",
)
check(
    "wps_writer_primary_first_frozen_readonly_route",
    writer_capture.get("route") == "wps-writer-primary" and writer_capture.get("route_metadata") == "capture_route"
    and writer_capture.get("route_messages") == ["Candidate", "SelectionReady"]
    and writer_capture.get("new_primary_and_release_join") == "schedule_immediately_after_both"
    and writer_capture.get("maximum_primary_requests_per_gesture") == 1
    and writer_capture.get("capture_release_deadline_ms") == contract["timing_ms"]["capture_release_deadline"] == 1200
    and writer_capture.get("capture_method") == "primary-compat"
    and writer_capture.get("write_capability") == "unsupported"
    and all(writer_capture.get(field) is True for field in (
        "primary_first", "route_bound_to_candidate", "route_cleared_on_invalidation",
        "original_source_binding_required", "single_read_in_flight", "read_only", "ready_snapshot_frozen"))
    and all(writer_capture.get(field) is False for field in (
        "atspi_precondition", "atspi_control_or_password_check", "active_host_equality_required",
        "read_before_release", "automatic_retry", "deadline_extension", "privacy_verified",
        "focus_change_alone_invalidates_ready", "later_primary_updates_snapshot", "rebind_to_new_active_window",
        "fcitx_lease_allowed", "writeback_allowed")),
    "one primaryFirst read after release/new PRIMARY without AT-SPI or active-host equality; capture stays read-only with no certified write, compatibility lease checked separately",
)
check(
    "wps_writer_compatibility_lease_is_narrow_exception",
    writer_capture.get("read_only") is True
    and writer_capture.get("fcitx_lease_allowed") is False
    and writer_capture.get("writeback_allowed") is False
    and writer_compatibility_lease.get("allowed") is True
    and writer_compatibility_lease.get("scope") == "normal_mode_exact_wps_writer_route_only"
    and writer_compatibility_lease.get("capture_remains_read_only") is True
    and writer_compatibility_lease.get("authenticated_writeback") is False
    and writer_compatibility_lease.get("independent_configuration") == "writeback/fcitxEnabled"
    and writer_compatibility_lease.get("independent_configuration") == contract["fcitx_compatible_writeback"]["configuration_key"]
    and writer_compatibility_lease.get("configuration_required") is True
    and writer_compatibility_lease.get("marker") == "compatibility=true"
    and writer_compatibility_lease.get("identity_matcher") == "X11SelectionSource::wpsWriter"
    and writer_compatibility_lease.get("host_executable") == writer_identity.get("host_executable")
    and writer_compatibility_lease.get("document_executable") == writer_identity.get("document_executable")
    and writer_compatibility_lease.get("host_document_dual_binding_required") is True
    and writer_compatibility_lease.get("bound_identities_revalidated") is True
    and writer_compatibility_lease.get("valid_xres_parent_chain_match_required") is True
    and writer_compatibility_lease.get("active_and_activation_identity") == "host"
    and writer_compatibility_lease.get("capture_program_identity") == "document_basename"
    and writer_compatibility_lease.get("capture_program_basename") == "wps"
    and all(writer_compatibility_lease.get(field) is True for field in (
        "ordinary_embedded_rejected", "ordinary_read_only_rejected", "experiment_rejected",
        "final_agent_check_and_active_guard"))
    and writer_compatibility_lease.get("hide_delay_ms") == 200
    and writer_compatibility_lease.get("hide_delay_is_focus_guarantee") is False
    and writer_compatibility_lease.get("explicit_original_host_activation_request") is True
    and writer_compatibility_lease.get("activation_transport") == "x11_net_active_window"
    and writer_compatibility_lease.get("focused_user_confirmation_required_for_restore") is False
    and writer_compatibility_lease.get("focused_explicit_writeback_click_required_for_restore") is True
    and writer_compatibility_lease.get("external_active_window_blocks_restore") is True
    and writer_compatibility_lease.get("focus_gap_authorizes_commit") is False
    and writer_compatibility_lease.get("focus_only_change_cancels_lease") is False
    and writer_compatibility_lease.get("outside_click_cancels_lease") is True
    and writer_compatibility_lease.get("auxiliary_windows_authorized_as_target") is False
    and writer_compatibility_lease.get("unknown_outcome_retries") is False,
    "normal-mode exact WPS alone may open an explicit compatibility lease; capture stays read-only, host/document checks remain separate, and final agent guards plus no-retry unknown semantics remain required",
)
check(
    "wps_writer_preserves_source_and_terminal_guards",
    set(writer_capture.get("preserved_guards", [])) == {
        "original_source_xres_pid_executable_start_time", "viewable_parent_chain",
        "original_coordinate_hit", "host_and_document_hidden_policy",
        "original_press_timestamp_and_ordering", "fresh_related_owner_revision",
        "reply_owner_revision_consistency", "candidate_session_generation",
        "length_utf8_validation", "sensitive_classification", "cancel_and_late_reply_isolation",
    }
    and set(writer_capture.get("terminal_events", [])) == {
        "source_destroy", "source_unmap", "source_reparent", "source_identity_invalid",
        "outside_click", "scroll", "escape", "hidden", "disabled",
        "desktop_disconnected", "ipc_end", "new_gesture", "policy_update",
    },
    "original verified source, fresh revision, fixed deadline and all terminal cancellation remain; focus is not a new source",
)
check(
    "wps_writer_ai_consent_policy_and_experiment_isolation",
    all(writer_model.get(field) is True for field in (
        "user_action_required", "normal_requests_allowed_without_experiment",
        "sensitive_and_cloud_policy_unchanged", "read_only_controller_enforced",
        "late_atspi_capability_preserves_writer_candidate_and_ready", "experiment_process_block_unchanged"))
    and writer_model.get("existing_persistent_consent_required") is False
    and writer_model.get("new_confirmation_layer") is False
    and writer_model.get("all_target_invalidations_ignored") is False
    and capture["primary_compatibility"]["confirmation_scope"] == "compatibility_switch"
    and not any(experiment_process[field] for field in (
        "model_requests_allowed", "connection_test_requests_allowed", "writeback_allowed", "fcitx_lease_allowed")),
    "formal Writer reuses explicit skill actions and compatibility switch/sensitive policy, not experiment permissions; late capability is narrowly handled",
)
check(
    "wps_writer_verified_synthetic_scope_and_privacy_limits",
    writer.get("status") == "installed_synthetic_docx_and_fake_model_passed_not_certified"
    and writer_risks.get("local_password_capture_possible") is True
    and writer_risks.get("single_primary_may_not_be_final_selection") is True
    and all(writer_risks.get(field) is False for field in (
        "body_control_certified", "protected_control_exclusion_guaranteed", "content_filter_covers_all_passwords",
        "all_keyboard_input_invalidates_snapshot", "content_or_secret_logging", "clipboard_read", "simulated_copy",
        "ocr_fallback", "pdf_spreadsheet_presentation_in_scope", "formal_host_or_write_certification"))
    and all(writer_verification.get(field) is True for field in (
        "installed_verified", "real_wps_verified", "full_debug_regression_passed",
        "initial_debug_regression_failure_retained", "fake_model_chain_passed"))
    and not writer_verification["real_cloud_model_verified"]
    and not writer_verification["experiment_evidence_reused_as_acceptance"],
    "installed synthetic DOCX and fake-model chain passed; first regression failure and privacy limits retained, not host/cloud certification",
)
check(
    "wps_writer_compatibility_verification_not_overclaimed",
    writer_verification.get("installed_writer_compatibility_writeback_verified") is False
    and writer_verification.get("installed_end_to_end_claim") is False
    and writer_verification.get("full_acceptance_distinct_from_observed_compatible_submission") is True
    and writer_verification.get("actual_session_services_private_display_writeback") == {
        "evidence": "../research/fcitx-installed-session-validation-20261103.md",
        "fixed_package_installed": True,
        "actual_session_bridge_owner_verified": True,
        "actual_session_lock_service": True,
        "private_display": True,
        "fake_model": True,
        "batch_fresh_selections": 10,
        "batch_visible_replacements": 8,
        "batch_capability_unavailable": 2,
        "native_undo_passed": False,
        "daily_main_display_full_acceptance": False,
    }
    and writer_verification.get("installed_private_xorg_writeback") == {
        "evidence": "../research/wps-installed-writeback-validation-20261103.md",
        "product_ui_to_real_wps_observed": True,
        "synthetic_session_services_and_fake_model": True,
        "batch_fresh_selections": 10,
        "batch_visible_replacements": 9,
        "batch_capability_unavailable": 1,
        "regular_session_verified": False,
        "native_undo_redo_passed": False,
    }
    and writer.get("status") == "installed_synthetic_docx_and_fake_model_passed_not_certified",
    "private-services historical WPS 9/10 and actual-session-services private-display WPS 8/10 remain separate; Bridge restored, undo failed, no full acceptance",
)
check(
    "wps_writer_independent_installed_trial_evidence",
    writer_evidence["normal_start_arguments"] == ["/usr/bin/ai-selection", "--background", "--debug"]
    and writer_evidence["version"] == writer_evidence["build"]["installed_version"] == "0.1.12"
    and writer_evidence["build"]["members_match_installed_files"]
    and writer_evidence["build"]["installed_with_normal_polkit"]
    and writer_evidence["summary"]["all_passed"]
    and writer_verification["drag_monitored_passed"] == writer_evidence["summary"]["drag_passed"] == 20
    and writer_verification["double_click_monitored_passed"] == writer_evidence["summary"]["double_click_passed"] == 20
    and writer_verification["same_anchor_minimum_observed_span_ms"] == writer_evidence["summary"]["minimum_observed_span_ms"] >= 2100
    and len(writer_evidence["normal_start_trials"]) == 40
    and all(sum(item["gesture"] == gesture for item in writer_evidence["normal_start_trials"]) == 20 for gesture in ("drag", "double"))
    and all(all(item[field] for field in (
        "highlight_positive", "writer_route", "source_bound", "agent_ready", "gui_ready",
        "anchor_at_2s", "menu_after_click", "same_anchor_sampled_2s"))
        and item["observed_span_ms"] >= 2100 and item["anchor_observations"] >= 2
        for item in writer_evidence["normal_start_trials"])
    and writer_evidence["summary"]["model_and_write_events_during_capture_trials"] == 0
    and writer_evidence["ai_chain"]["all_passed"] and writer_evidence["ai_chain"]["completed_requests"] == 2
    and all(writer_evidence["ai_chain"][field] for field in (
        "first_result_visible", "followup_result_visible", "no_repeated_consent_dialog", "no_writeback_button"))
    and not writer_evidence["ai_chain"]["real_key_used"]
    and not writer_evidence["ai_chain"]["writeback_attempted"]
    and writer_evidence["ai_chain"]["requests"][0]["writing_enhancement_task"]
    and writer_evidence["ai_chain"]["requests"][1]["history_present"]
    and writer_evidence["ai_chain"]["requests"][1]["followup_present"],
    "fresh no-flag installed 20+20 trials plus visible expansion/followup results; no experimental evidence or real key reused",
)
writer_requirements = [row for row in requirements if row["id"] == "R37"]
check(
    "wps_writer_document_and_requirement_traceability",
    writer.get("design_document") == "18-wps-writer-primary-integration.md"
    and (ROOT / "18-wps-writer-primary-integration.md").exists()
    and writer.get("requirement_id") == "R37" and len(writer_requirements) == 1
    and writer.get("design_section") == "D21" and writer.get("decision_id") == "ADR-031"
    and writer.get("acceptance_id") == "T38"
    and "D21." in design["02-detailed-design.md"] and "T38." in design["03-verification-and-delivery.md"]
    and "ADR-031" in design["05-decisions-and-risks.md"]
    and "18-wps-writer-primary-integration.md" in design["01-architecture.md"]
    and writer_requirements[0]["design_sections"] == "A01;A06;D21;P01"
    and writer_requirements[0]["acceptance_tests"] == "T38",
    "chapter 18 independently traces D21/ADR-031/T38/R37 while chapter-17 experiment history remains separate",
)
wakeup = capture["primary_event_wakeup"]
check(
    "primary_event_wakeup_preserves_guards",
    wakeup["notification"] == "metadata_only_new_owner_revision"
    and all(wakeup[field] for field in (
        "released_current_candidate_required", "existing_privacy_routes_required", "single_read_in_flight"))
    and not any(wakeup[field] for field in (
        "deadline_extension", "snapshot_retention_changed", "docx_real_acceptance_passed"))
    and "T36." in design["03-verification-and-delivery.md"],
    "new PRIMARY revision wakes only the released active candidate through existing privacy routes; no host certification",
)
embedded = capture["embedded_source"]
ordering = capture["timestamped_primary_ordering"]
check(
    "timestamped_primary_dispatch_order",
    all(ordering[field] for field in (
        "preobserved_revision_allowed", "original_server_press_required",
        "ownership_not_before_press_required", "revision_after_previous_arm_required", "newer_press_required"))
    and not any(ordering[field] for field in (
        "unknown_timestamp_compensation", "repeat_arm_reuses_revision", "cancel_resets_revision_guard"))
    and "T35." in design["03-verification-and-delivery.md"],
    "preobserved PRIMARY uses original server press, a new revision and replay guards; DDE unchanged",
)
check(
    "embedded_source_read_only_guards",
    embedded["implemented"] and embedded["maximum_hit_depth"] == 32
    and embedded["host_identity"] == "managed_window_xres_pid_executable_start_time"
    and embedded["document_identity"] == "event_coordinate_hit_chain_xres_pid_executable_start_time"
    and embedded["source_window"] == "managed_host" and embedded["capture_window"] == "bound_document"
    and all(embedded[field] for field in (
        "both_hidden_policies_required", "viewable_parent_chain_required",
        "actual_release_hit_revalidated_before_read_and_reply", "owner_return_rejected",
        "unmap_reparent_destroy_terminal"))
    and not any(embedded[field] for field in (
        "unbound_popup_allowed", "sibling_process_exception", "fcitx_lease_allowed",
        "wps_full_compatibility_verified", "reader_interface_gap_resolved"))
    and "D18." in design["02-detailed-design.md"] and "T34." in design["03-verification-and-delivery.md"]
    and "ADR-029" in design["05-decisions-and-risks.md"]
    and (ROOT / "16-x11-embedded-source-binding.md").exists(),
    "event-coordinate/XRes host-document binding, terminal structural guards, no popup/write or full-host claims",
)
check(
    "fresh_primary_safety",
    capture["preferred"] == "atspi" and capture["fallback"] == "fresh_primary_utf8"
    and not capture["clipboard_read"] and not capture["simulated_copy"]
    and capture["owner_pid"] == "same_or_descendant"
    and capture["new_owner_revision_required"] and capture["safe_atspi_ancestry_required"] == "verified_routes_only"
    and capture["recognized_unknown_and_password_rejected"]
    and capture["terminal_surface"] == "unique_safe_in_source_window"
    and capture["terminal_text_role_exception"] == "/usr/bin/deepin-terminal"
    and capture["fallback_bytes"] == 163840 and capture["fallback_timeout_ms"] == 1000
    and not capture["incr_supported"] and capture["fallback_write_capability"] == "unsupported",
    "fresh same-source PRIMARY only, verified-route ancestry, recognized denials preserved, no CLIPBOARD/copy/writeback",
)
compatibility = capture["primary_compatibility"]
check(
    "primary_compatibility_safety",
    compatibility["default_enabled"] and compatibility["configuration_key"] == "capture/primaryCompatibility"
    and set(compatibility["eligible_errors"]) == {"A11Y_UNAVAILABLE", "A11Y_TARGET_UNAVAILABLE", "SAFE_TARGET_UNAVAILABLE", "SELECT_UNAVAILABLE"}
    and compatibility["explicit_denial_blocks"] and compatibility["capture_method"] == "primary-compat"
    and not compatibility["privacy_verified"] and not compatibility["confirmation_before_any_model"]
    and compatibility["confirmation_default"] == "none" and compatibility["confirmation_scope"] == "compatibility_switch"
    and compatibility["consent_configuration_key"] == "capture/primaryCompatibilityAcknowledged"
    and compatibility["consent_default"] and compatibility["revoke_in_settings"]
    and compatibility["disable_clears_consent"] and compatibility["nonblocking_result_notice"]
    and not compatibility["consent_save_failure_blocks_request"]
    and not compatibility["modal_revalidates_panel_selection_session"] and compatibility["sensitive_and_cloud_policy_unchanged"]
    and compatibility["write_capability"] == "unsupported" and "D14." in design["02-detailed-design.md"]
    and "D17." in design["02-detailed-design.md"] and "ADR-028" in design["05-decisions-and-risks.md"]
    and "T33." in design["03-verification-and-delivery.md"] and (ROOT / "15-continuous-compatibility-capture.md").exists()
    and "ADR-025" in design["05-decisions-and-risks.md"] and "T30." in design["03-verification-and-delivery.md"],
    "missing-interface allowlist, explicit privacy uncertainty, enabled compatibility switch replaces modal consent; inline risk notice and disable remain",
)
interface = contract["interface"]
check(
    "xorg_active_selection_baseline",
    capture["active_query_freshness"] == "same_target_changed_range"
    and not capture["baseline_content_read"]
    and capture["baseline_original_candidate_and_press_required"]
    and capture["baseline_cancelled_on_completion_or_invalidation"]
    and capture["defunct_blocks_fallback"]
    and capture["browser_test_accessibility_default"] == "unforced"
    and contract["scope"]["platform"] == "DDE/X11" and not contract["scope"]["wayland"],
    "same safe object and changed range without baseline text, cancellation, no Wayland or forced-default browser claims",
)
check(
    "native_xrecord_gesture_backend",
    capture["gesture_monitor_preferred"] == "x11_record"
    and capture["gesture_monitor_fallback"] == "dde_xevent_monitor"
    and capture["x11_gesture_backend"] == "XRecord_ButtonPress_ButtonRelease",
    "native mouse XRecord by default with separate observe-only Escape, DDE fallback, no Electron/Node dependency",
)
check(
    "bounded_async_selection_wait",
    contract["timing_ms"]["capture_retry_interval"] == 80
    and contract["timing_ms"]["capture_release_deadline"] == 1200
    and set(capture["retryable_capture_errors"]) == {"SELECTION_NOT_FRESH", "SELECT_UNAVAILABLE", "SELECTION_RANGE_UNSUPPORTED", "SELECTION_CHANGED"}
    and capture["retry_revalidates_source"] and capture["retry_preserves_original_press"]
    and capture["cancel_discards_pending_retry"] and capture["late_capture_rejected"],
    "bounded wait for asynchronous events, original gesture/source guards, cancellation and deadline remain terminal",
)
check(
    "native_monitor_and_safe_viewport_hit",
    capture["dde_monitor_preferred"] == "org.deepin.dde.XEventMonitor1"
    and capture["dde_monitor_legacy"] == "com.deepin.api.XEventMonitor"
    and capture["legacy_only_without_native"] and capture["monitor_area_pattern"] == "[0-9a-f]{32}"
    and capture["invalid_area_is_failure"] and capture["safe_text_ancestor_hit"]
    and capture["unsafe_hit_blocks_ancestor_fallback"],
    "native caller identity, validated area IDs and bounded viewport fallback without bypassing unsafe targets",
)
check(
    "localized_recoverable_interface",
    interface["languages"] == ["system", "zh_CN", "en_US"]
    and interface["language_change"] == "restart_required"
    and not interface["translate_user_model_content"]
    and interface["hidden_identity"] == "executable_path"
    and interface["hidden_display"] == "localized_name_and_path"
    and interface["dpi_policy_before_application"] and interface["result_native_window"]
    and interface["internal_windows_message"] == "InternalWindows"
    and interface["outside_click_preserves_readonly_result"]
    and interface["result_restore"] == ["tray", "settings"] and not interface["restore_old_write_lease"],
    "bilingual UI, stable hidden identity, recoverable read-only results without restoring write leases",
)
diagnostics = contract["runtime_diagnostics"]
check(
    "runtime_diagnostic_privacy",
    diagnostics["default_level"] == "off"
    and diagnostics["levels"] == ["off", "error", "info", "debug"]
    and diagnostics["sink"] == "stderr_jsonl"
    and diagnostics["live_agent_update"] == "LoggingUpdate"
    and not any(diagnostics[field] for field in (
        "persistent_level", "automatic_rotation", "content_logging", "secret_logging", "url_logging", "global_qt_handler")),
    "opt-in runtime diagnostics, private agent propagation, no content/secrets or automatic files",
)
check(
    "requirement_coverage",
    requirement_ids == set(contract["required_requirement_ids"]) == {f"R{index:02d}" for index in range(1, 47)},
    f"{len(requirement_ids)} matrix rows / {len(contract['required_requirement_ids'])} contract IDs",
)
check(
    "requirement_ids_unique",
    len(requirement_ids) == len(requirements),
    f"{len(requirements)} rows",
)

acceptance_text = design["03-verification-and-delivery.md"]
acceptance_ids = set()
for line in acceptance_text.splitlines():
    if line.startswith("### T"):
        case_id = line.split(".", 1)[0].removeprefix("### ")
        acceptance_ids.add(case_id)
check("acceptance_test_catalog", acceptance_ids == {f"T{index:02d}" for index in range(1, 45)}, f"{len(acceptance_ids)} test groups")

panel = contract["result_panel_interactions"]
check(
    "result_panel_selection_scoped_tasks",
    panel["design_id"] == "D22" and panel["requirement_id"] == "R38" and panel["acceptance_id"] == "T39"
    and panel["native_window_restorable"] and panel["initial_size"] == [420, 560] and panel["skill_count"] == 6
    and panel["content_scrollable"] and panel["minimum_question_height"] == 68
    and panel["translation_targets"] == ["auto", "zh_CN", "en_US"]
    and panel["polish_tones"] == ["preserve", "formal", "concise", "casual", "business", "academic"]
    and panel["parameter_scope"] == "current_selection_only"
    and panel["task_change_context"] == "original_selection_without_previous_task_turns"
    and panel["followup_context"] == "original_selection_and_current_task_completed_turns"
    and panel["ask_requires_explicit_send"] and panel["switching_disabled_while"] == ["generating", "writeback_pending"]
    and panel["request_guards_unchanged"] and panel["capture_and_writeback_unchanged"]
    and not panel["menu_close_takes_focus"] and "D22." in design["02-detailed-design.md"]
    and "ADR-032" in design["05-decisions-and-risks.md"],
    "panel operations preserve selection scope, explicit AI intent, current-task context and existing guards",
)

floating = contract["prototype_floating_ui"]
check(
    "prototype_floating_ui_without_settings_or_capability_expansion",
    floating["design_id"] == "D23" and floating["requirement_id"] == "R39"
    and floating["acceptance_id"] == "T40" and floating["decision_id"] == "ADR-033"
    and floating["implementation"] == "native_qt_dtk" and floating["anchor_size"] == [42, 42]
    and all(floating[field] for field in ("anchor_visible_with_menu", "anchor_toggle_collapses_menu",
        "group_drag_preserves_anchor_offset", "more_follows_drag", "result_restorable",
        "header_and_actions_outside_body_scroll", "capture_and_model_guards_unchanged"))
    and not any(floating[field] for field in ("menu_takes_focus", "settings_redesign_included", "new_language_or_write_capabilities"))
    and "D23." in design["02-detailed-design.md"] and "ADR-033" in design["05-decisions-and-risks.md"],
    "native prototype floating layout retains focus safety and restoration; settings and new model/write abilities excluded",
)

settings_ui = contract["prototype_settings_ui"]
check(
    "prototype_settings_layout_and_draft_semantics",
    settings_ui["design_id"] == "D24" and settings_ui["requirement_id"] == "R40"
    and settings_ui["acceptance_id"] == "T41" and settings_ui["decision_id"] == "ADR-034"
    and settings_ui["implementation"] == "native_qt_dtk" and settings_ui["page_count"] == 5
    and settings_ui["navigation_width"] == 190
    and all(settings_ui[field] for field in ("cancel_discards_unsaved_draft", "apply_keeps_window_open",
        "save_closes_only_after_success", "runtime_separate_from_draft", "partial_failure_visible", "saved_model_test_unchanged"))
    and not settings_ui["cross_file_atomicity"] and not settings_ui["new_capture_or_write_capabilities"]
    and "D24." in design["02-detailed-design.md"] and "ADR-034" in design["05-decisions-and-risks.md"]
    and "T41" in acceptance_ids,
    "native categorized settings with staged edits, explicit immediate actions and visible non-atomic persistence failures",
)

uos_review = contract["uos_ai_review"]
check(
    "uos_ai_review_preserves_runtime_and_write_guards",
    uos_review["source_commit"] == "7d3d6af0cc1b2ca0bd656df8762ac173db8e96cd"
    and uos_review["status"] == "design_only" and uos_review["runtime_baseline"] == "0.1.9"
    and not any(uos_review[field] for field in (
        "runtime_changed", "new_host_validation_performed", "input_method_writeback_allowed",
        "simulated_host_writeback_allowed", "clipboard_paste_writeback_allowed",
        "atspi_delete_insert_certifies_replace", "im_commit_certifies_write", "any_host_write_certified",
    ))
    and uos_review["explicit_result_copy_unchanged"]
    and uos_review["write_strategy"] == "certified_host_conditional_transaction"
    and set(uos_review["planned_improvements"]) == {
        "candidate_signal_join", "bounded_source_evidence", "bounded_primary_targets",
        "object_only_classification", "certified_host_bridge",
    }
    and "D15." in design["02-detailed-design.md"]
    and "ADR-026" in design["05-decisions-and-risks.md"] and "T31" in acceptance_ids
    and all(path.exists() for path in (
        ROOT / "13-uos-ai-technical-enhancement.md",
        ROOT.parent / "research/uos-ai-selection-audit.md",
        ROOT.parent / "research/uos-ai-writeback-audit.md",
    )),
    "design-only review; no new host certification, input-method/simulated/paste writes; explicit Copy preserved",
)

chapters = contract["prd_chapters_8_10"]
check(
    "prd_chapters_8_10_preferences_and_blockers",
    not chapters["fully_completed"]
    and chapters["default_skill_count"] == 4 and chapters["builtin_skill_count"] == 6
    and chapters["prompt_max_unicode_scalars"] == 4000
    and chapters["translation_targets"] == ["auto", "zh_CN", "en_US"]
    and chapters["polish_tones"] == ["preserve", "formal", "concise", "casual", "business", "academic"]
    and chapters["cloud_uploads_default"] and not chapters["cloud_confirmation_default"]
    and not chapters["strict_sensitive_default"] and chapters["explicit_privacy_denials_not_configurable"]
    and chapters["runtime_logging_only"] and chapters["anchor_animation_ms"] == 160
    and chapters["oversized_error"] == "SELECTION_TOO_LONG"
    and chapters["escape_observe_only"] and chapters["ordinary_keys_discarded"]
    and chapters["per_turn_instruction_preserved"] and chapters["hide_scope"] == "application"
    and chapters["writeback_status"] == contract["scope_6_1"]["writeback_status"]
    and "D13." in design["02-detailed-design.md"] and "T29." in design["03-verification-and-delivery.md"]
    and (ROOT / "11-prd-chapters-8-10-audit.md").exists(),
    "chapter settings preserve immutable privacy and per-turn prompts; certified writeback remains blocked",
)

scope_6_1 = contract["scope_6_1"]
check(
    "prd_6_1_scope_traceability",
    set(scope_6_1["required_items"]) == {
        "selection_window", "default_four_skills", "more_four_actions", "drag_handle", "drag_tooltip",
        "result_panel", "copy_replace_insert_regenerate_followup", "more_settings"
    }
    and "copy_regenerate_followup" in scope_6_1["implemented_interactions"]
    and scope_6_1["writeback_status"] == "fcitx_compatible_available_native_uncertified"
    and not scope_6_1["writeback_controls_for_unsupported_host"]
    and scope_6_1["session_turn_limit"] == contract["limits"]["conversation_turns"]
    and scope_6_1["session_input_limit_bytes"] == 65536
    and not scope_6_1["persistent_conversation_history"],
    "PRD 6.1: separate compatible Fcitx submission; certified replacement/independent insertion remain blocked",
)

credentials = contract["api_credentials"]
check(
    "api_credentials_private_json",
    credentials["storage"] == "user_json_file"
    and credentials["path"] == "XDG_CONFIG_HOME/ai-selection/credentials.json"
    and credentials["file_mode"] == "0600"
    and credentials["directory_mode"] == "0700"
    and not credentials["encrypted"]
    and credentials["input_display"] == "password"
    and not credentials["automatically_display_stored_key"]
    and not credentials["keyring_required"]
    and credentials["keyring_migration"] == "none"
    and credentials["legacy_json_migration"] == "read_version_1_in_place"
    and not credentials["log_secrets"]
    and credentials["endpoint_bound"] and credentials["atomic_file_replace"]
    and not credentials["storage_details_in_ui"]
    and "credentials.json" in design["02-detailed-design.md"],
    "Owner-only JSON API keys, atomic replacement, endpoint binding, masked input and storage-neutral UI",
)

normal_limit = contract["limits"]["normal_characters"]
hard_limit = contract["limits"]["maximum_characters"]
check("text_limit_order", 0 < normal_limit < hard_limit, f"{normal_limit} < {hard_limit}")
check(
    "hard_limit_matches_prd",
    hard_limit == 20000 and normal_limit == 5000,
    f"normal={normal_limit}, max={hard_limit}",
)

terminal = set(contract["request_terminal_states"])
transitions = contract["request_transitions"]
invalid_terminal_edges = {
    (state, target)
    for state, targets in transitions.items()
    for target in targets
    if state in terminal
}
check("terminal_request_states", not invalid_terminal_edges, f"terminal={sorted(terminal)}")
check(
    "cancel_does_not_fallback",
    "CANCELLED" in contract["fallback_forbidden_errors"]
    and "not_cancelled" in contract["fallback_required_gates"],
    "cancelled request is terminal and every fallback requires not_cancelled",
)
check(
    "fallback_bounded_to_two_attempts",
    contract["maximum_attempts"] == {"local": 1, "cloud": 1},
    str(contract["maximum_attempts"]),
)
check(
    "sensitive_data_cannot_fallback",
    "privacy_is_normal" in contract["fallback_required_gates"]
    and set(contract["privacy_labels"]) == {"Normal", "LocalOnly", "Restricted"},
    str(contract["privacy_labels"]),
)
check(
    "write_requires_certified_conditional_target",
    {"certified_adapter", "conditional_host_transaction", "same_active_selection", "complete_success"}
    <= set(contract["write_required_gates"]),
    ", ".join(contract["write_required_gates"]),
)
check(
    "history_cannot_reactivate_write",
    "not_history_replay" in contract["write_required_gates"]
    and "旧结果" in design["02-detailed-design.md"],
    "historical result is not a live write target",
)
check(
    "no_wayland_no_global_shortcut",
    not contract["scope"]["wayland"]
    and not contract["scope"]["global_activation_shortcut"]
    and contract["scope"]["input_method_integration"] and not contract["scope"]["input_method_capture"],
    "DDE/X11, no global activation shortcut; capture independent of optional IM writeback",
)

fcitx_writeback = contract["fcitx_compatible_writeback"]
check(
    "fcitx_compatible_submission_not_native_edit_transaction",
    fcitx_writeback["version"] == "0.1.10" and fcitx_writeback["enabled_by_default"]
    and fcitx_writeback["configuration_key"] == "writeback/fcitxEnabled"
    and fcitx_writeback["backend"] == "bundled_fcitx5_addon"
    and fcitx_writeback["service"] == "org.deepin.AISelection.FcitxBridge1"
    and fcitx_writeback["service_name_acquisition"] == "Queue"
    and not fcitx_writeback["replace_existing_owner"]
    and not fcitx_writeback["leases_transfer_across_restart"]
    and fcitx_writeback["confirmation_default"] == "none"
    and fcitx_writeback["explicit_writeback_click_required"]
    and all(fcitx_writeback[field] for field in (
        "capture_independent_of_input_method", "source_identity_revalidated",
        "service_owner_pinned", "surrounding_selection_checked_when_valid",
        "unverified_selection_is_compatibility_only", "protected_terminal_denied", "complete_untransformed_result_only",
    ))
    and fcitx_writeback["original_context_uuid_required"] == "ordinary_lease_only"
    and fcitx_writeback["caller_bound_one_shot_token"] == "ordinary_lease_only"
    and fcitx_writeback["writer_current_submission"] == {
        "method": "CommitCurrent", "signature": "sss_to_s", "early_ic_capture": False,
        "owner_pinned": True, "active_original_host_required": True,
        "agent_guard_after_owner_lookup": True, "poll_transaction_isolation": True,
        "original_context_certified": False,
        "document_identity_certified": False, "client_one_shot": True, "automatic_retry": False}
    and (ROOT / "25-current-writeback-keyring.md").exists()
    and not any(fcitx_writeback[field] for field in (
        "third_application_focus_steal", "automatic_retry", "clipboard_paste", "simulated_input",
        "native_atomic_replace_certified", "independent_insert_supported", "commit_sent_is_host_ack",
    ))
    and fcitx_writeback["lease_ttl_ms"] == 300000 and fcitx_writeback["maximum_leases"] == 64
    and fcitx_writeback["focus_restore_deadline_ms"] == 1500 and fcitx_writeback["ui_deadline_ms"] == 4000
    and set(fcitx_writeback["terminal_outcomes"]) == {"CommitSent", "RejectedNoChange", "OutcomeUnknown"}
    and "D16." in design["02-detailed-design.md"] and "ADR-027" in design["05-decisions-and-risks.md"]
    and "T32" in acceptance_ids and (ROOT / "14-fcitx-compatible-writeback.md").exists(),
    "ordinary UUID lease and approved Writer click-time context, final host guard, explicit writeback click without modal, honest sent/unknown, no paste or atomic claim",
)

capture_diagnostics = fcitx_writeback.get("capture_diagnostics", {})
check(
    "fcitx_capture_diagnostics_without_retry_or_guard_changes",
    capture_diagnostics.get("events") == ["writeback.capture.owner", "writeback.capture.reply"]
    and capture_diagnostics.get("level") == "info"
    and capture_diagnostics.get("request_id") == "local_capture_attempt"
    and capture_diagnostics.get("elapsed_ms") == "per_stage_monotonic"
    and capture_diagnostics.get("owner_timeout_ms") == 500
    and capture_diagnostics.get("capture_timeout_ms") == 500
    and capture_diagnostics.get("capture_signature") == "ss_to_s"
    and capture_diagnostics.get("success_token") == "32_lowercase_hex"
    and capture_diagnostics.get("rejection_encoding") == "bounded_uppercase_code"
    and capture_diagnostics.get("legacy_empty_reply") == "CAPTURE_LEGACY_REJECTED"
    and capture_diagnostics.get("unknown_reply") == "CAPTURE_PROTOCOL_INVALID"
    and capture_diagnostics.get("stale_reply") == "CAPTURE_CANCELLED"
    and all(capture_diagnostics.get(field) is False for field in (
        "raw_error_or_content_logged", "additional_capture_calls", "guards_changed", "historical_WPS_failures_explained",
    ))
    and (PROJECT_ROOT / "tests/integration/fcitx_capture_diagnostics_tests.cpp").exists()
    and (ROOT.parent / "research/fcitx-capture-diagnostics-validation-20261103.md").exists(),
    "bounded capture-stage diagnostics preserve timeout, protocol compatibility, original guards and historical failure boundaries",
)

prebind_validator = ROOT.parent / "research/assets/wps-prebind-20261103/validate_evidence.py"
source_link_validator = ROOT.parent / "research/assets/wps-source-link-20261103/validate_evidence.py"
check(
    "wps_IC_process_source_link_not_document_or_recovery_certification",
    runpy.run_path(str(source_link_validator))["validate"](),
    "two independent 20-round source-PID trials retain null-context/same-UUID observations and same-process IC ambiguity",
)
check(
    "wps_prebind_observation_not_recovery_certification",
    runpy.run_path(str(prebind_validator))["validate"](),
    "40 attempts with one pre-Capture timeout; UUID observation is not authenticated binding or null-context recovery",
)

native_wps = contract["wps_native_focus_validation"]
native_wps_root = ROOT / native_wps["asset_directory"]
native_wps_manifest = json.loads((native_wps_root / "manifest.json").read_text())
native_wps_rounds = [json.loads(line) for line in (native_wps_root / "rounds.jsonl").read_text().splitlines()]
native_wps_events = [json.loads(line) for line in (native_wps_root / "native-events.jsonl").read_text().splitlines()]
native_wps_safe = [json.loads(line) for line in (native_wps_root / "safe-events.jsonl").read_text().splitlines()]
native_wps_captures = [row for row in native_wps_events if row["event"] == "CAPTURE_READ"]
native_wps_replies = [row for row in native_wps_safe if row["event"] == "writeback.capture.reply"]
native_wps_binding_ok = (
    len(native_wps_rounds) == len(native_wps_captures) == len(native_wps_replies) == 40
    and {row["round"] for row in native_wps_rounds} == set(range(1, 41))
    and len({row["capture_request_id"] for row in native_wps_rounds}) == 40
    and [row["sequence"] for row in native_wps_events] == list(range(1, len(native_wps_events) + 1))
)
for row in native_wps_rounds:
    captures = [event for event in native_wps_captures if event["round"] == row["round"]]
    replies = [event for event in native_wps_replies if event["request_id"] == row["capture_request_id"]]
    owners = [event for event in native_wps_safe if event["event"] == "writeback.capture.owner"
              and event["request_id"] == row["capture_request_id"]]
    ready = row["capture_code"] == "CAPTURE_READY"
    native_wps_binding_ok &= (
        len(captures) == len(replies) == len(owners) == row["native_capture_count"] == 1
        and replies[0]["code"] == row["capture_code"] and owners[0]["code"] == "OWNER_READY"
        and captures[0]["focused"] == ready and captures[0]["event_wps"] == ready
        and captures[0]["focused_wps"] == ready and row["selection_rejection"] is None
        and row["gui_resumed"] and row["anchor_after_resume"]
        and row["group"] == ("gui_paused" if row["round"] % 2 == 0 else "normal")
        and (row["group"] != "gui_paused" or not row["anchor_before_resume"])
    )
    next_started = next((other["input_started_us"] for other in native_wps_rounds
                         if other["round"] == row["round"] + 1), float("inf"))
    window = [event for event in native_wps_safe
              if row["input_started_us"] <= event["monotonic_ms"] * 1000 < next_started]
    capture_ready = [event for event in window if event["event"] == "capture.ready"]
    selection_ready = [event for event in window if event["event"] == "selection.ready"]
    native_wps_binding_ok &= (
        len(capture_ready) == len(selection_ready) == 1
        and capture_ready[0]["monotonic_ms"] <= owners[0]["monotonic_ms"] <= replies[0]["monotonic_ms"]
        and capture_ready[0]["monotonic_ms"] <= selection_ready[0]["monotonic_ms"]
        and window.index(capture_ready[0]) < window.index(owners[0]) < window.index(replies[0])
    )
native_wps_groups = {}
for group in ("normal", "gui_paused"):
    rows = [row for row in native_wps_rounds if row["group"] == group]
    native_wps_groups[group] = {
        "attempts": len(rows),
        "capture_ready": sum(row["capture_code"] == "CAPTURE_READY" for row in rows),
        "capture_no_context": sum(row["capture_code"] == "CAPTURE_NO_CONTEXT" for row in rows),
    }
native_wps_failures = []
for row in native_wps_rounds:
    if row["capture_code"] != "CAPTURE_NO_CONTEXT":
        continue
    capture = next(event for event in native_wps_captures if event["round"] == row["round"])
    previous_out = next(event for event in reversed(native_wps_events)
                        if event["sequence"] < capture["sequence"]
                        and event["event"] == "NATIVE_FOCUS_OUT" and event["event_wps"])
    next_in = next(event for event in native_wps_events if event["sequence"] > capture["sequence"]
                   and event["event"] == "NATIVE_FOCUS_IN" and event["event_wps"])
    interval = [event for event in native_wps_events
                if previous_out["sequence"] < event["sequence"] < next_in["sequence"]]
    native_wps_binding_ok &= (
        previous_out["round"] == next_in["round"] == row["round"]
        and previous_out["monotonic_us"] < capture["monotonic_us"] < next_in["monotonic_us"]
        and not any(event["event"] == "NATIVE_FOCUS_IN" for event in interval)
    )
    native_wps_failures.append({
        "round": row["round"], "group": row["group"],
        "focus_out_before_capture_us": capture["monotonic_us"] - previous_out["monotonic_us"],
        "focus_in_after_capture_us": next_in["monotonic_us"] - capture["monotonic_us"],
        "destroy_before_recovery": any(event["event"] == "NATIVE_DESTROY" for event in interval),
    })
check(
    "wps_native_focus_numbered_samples_and_null_intervals",
    native_wps_binding_ok and native_wps_manifest["attempts"] == native_wps["attempts"] == 40
    and native_wps_groups == native_wps_manifest["group_summary"] == {
        "normal": {"attempts": 20, "capture_ready": 18, "capture_no_context": 2},
        "gui_paused": {"attempts": 20, "capture_ready": 17, "capture_no_context": 3}}
    and native_wps["normal_ready"] == 18 and native_wps["paused_ready"] == 17
    and native_wps_manifest["native_capture_count"] == 40
    and native_wps_manifest["capture_ready"] == 35 and native_wps_manifest["capture_no_context"] == 5
    and native_wps_failures == native_wps_manifest["native_failures"]
    and [row["round"] for row in native_wps_failures] == native_wps["failed_rounds"] == [2, 3, 4, 14, 27]
    and all(not row["destroy_before_recovery"] for row in native_wps_failures),
    "40 unique rounds, one native Capture/reply each; paused GUI still has three native null-context gaps",
)
native_wps_safe_fields = {
    "event", "component", "timestamp", "monotonic_ms", "request_id", "code",
    "elapsed_ms", "mode", "reason", "method",
}
native_wps_native_fields = {
    "event", "round", "sequence", "monotonic_us", "focused", "target_known", "focused_target",
    "same_as_event", "same_as_latest_in", "event_wps", "focused_wps",
}
native_wps_base_fields = {"event", "component", "monotonic_ms", "timestamp"}
native_wps_safe_schemas = {
    "capture.gesture.press": ({"code"}, "agent", {"code": {"XRECORD"}}),
    "capture.gesture.release": ({"code"}, "agent", {"code": {"XRECORD"}}),
    "capture.ready": ({"method"}, "agent", {"method": {"primary-compat"}}),
    "selection.ready": (set(), "app", {}),
    "writeback.capture.owner": ({"code", "elapsed_ms", "request_id"}, "agent", {"code": {"OWNER_READY"}}),
    "writeback.capture.reply": ({"code", "elapsed_ms", "request_id"}, "agent",
                                {"code": {"CAPTURE_READY", "CAPTURE_NO_CONTEXT"}}),
}
native_wps_schemas_ok = True
for event in native_wps_safe:
    extra, component, enums = native_wps_safe_schemas.get(event["event"], (set(), None, {}))
    native_wps_schemas_ok &= (
        set(event) == native_wps_base_fields | extra and event["component"] == component
        and type(event["monotonic_ms"]) is int and event["monotonic_ms"] >= 0
        and bool(re.fullmatch(r"2026-11-03T[0-9]{2}:[0-9]{2}:[0-9]{2}\.[0-9]{3}Z", event["timestamp"]))
        and all(event.get(key) in values for key, values in enums.items())
        and all(type(event[key]) is int and event[key] >= 0
                for key in ("elapsed_ms", "request_id") if key in event)
    )
native_wps_round_ints = {"round", "input_started_us", "input_finished_us", "capture_request_id", "native_capture_count"}
native_wps_round_bools = {"anchor_after_resume", "anchor_before_resume", "gui_resumed"}
for row in native_wps_rounds:
    native_wps_schemas_ok &= (
        set(row) == native_wps_round_ints | native_wps_round_bools | {"group", "capture_code", "selection_rejection"}
        and all(type(row[key]) is int and row[key] >= 0 for key in native_wps_round_ints)
        and all(type(row[key]) is bool for key in native_wps_round_bools)
        and row["group"] in {"normal", "gui_paused"}
        and row["capture_code"] in {"CAPTURE_READY", "CAPTURE_NO_CONTEXT"}
        and row["selection_rejection"] is None
    )
native_wps_event_names = {
    "READY", "BEGIN", "BARRIER", "CAPTURE_READ", "NATIVE_CREATE", "NATIVE_DESTROY",
    "NATIVE_FOCUS_IN", "NATIVE_FOCUS_OUT", "GATE_ENTER", "GATE_RELEASE",
}


def native_focus_schema_valid(events, extra_fields):
    boolean_fields = {"focused", "target_known", "focused_target", "same_as_event", "same_as_latest_in"} | extra_fields
    integer_fields = {"round", "sequence", "monotonic_us"}
    return all(
        set(event) == boolean_fields | integer_fields | {"event"}
        and event["event"] in native_wps_event_names
        and all(type(event[key]) is bool for key in boolean_fields)
        and all(type(event[key]) is int and event[key] >= 0 for key in integer_fields)
        and event["sequence"] == index + 1
        and (index == 0 or event["monotonic_us"] >= events[index - 1]["monotonic_us"])
        for index, event in enumerate(events)
    )


check(
    "wps_native_focus_evidence_boundaries_and_privacy",
    native_wps_schemas_ok and native_focus_schema_valid(native_wps_events, {"event_wps", "focused_wps"})
    and all(set(row) <= native_wps_safe_fields for row in native_wps_safe)
    and all(set(row) <= native_wps_native_fields for row in native_wps_events)
    and all(sum(row["event"] == name for row in native_wps_safe) == 40
            for name in ("capture.ready", "writeback.capture.owner", "writeback.capture.reply", "selection.ready"))
    and {row["event"] for row in native_wps_safe} <= {
        "capture.gesture.press", "capture.gesture.release", "capture.ready",
        "writeback.capture.owner", "writeback.capture.reply", "selection.ready"}
    and all(native_wps_manifest[field] is False for field in (
        "production_code_changed", "installed_payload_changed", "actual_user_session_bus",
        "same_original_IC_recovery_proven", "all_failure_causes_explained", "publish_after_capture_fix_validated",
        "production_fix_implemented", "capture_retry_added", "guards_relaxed", "native_Chinese_undo_fixed",
        "full_main_display_acceptance"))
    and all(native_wps_manifest[field] is True for field in (
        "private_bus", "private_display", "synthetic_lock_service", "native_real_WPS_events",
        "capture_read_instrumented", "shared_bridge_connection", "paused_gui_only_agent_runs",
        "paused_group_anchor_hidden_before_resume", "all_GUI_resumed", "synthetic_document_unchanged",
        "private_processes_stopped", "user_background_Agent_Fcitx_preserved"))
    and native_wps_manifest["model_requests"] == native_wps_manifest["commits_sent"] == 0
    and all(native_wps[field] is False for field in (
        "production_fix_implemented", "same_original_IC_recovery_proven", "capture_retry_added", "native_Chinese_undo_fixed"))
    and native_wps["next_candidate"] == "earlier_authenticated_original_IC_binding_same_transaction_recovery_design_only"
    and (ROOT / native_wps["evidence"]).exists(),
    "private diagnostic only; no model/commit, same-IC recovery, production fix or undo claim",
)
native_wps_negative = json.loads((native_wps_root / "negative/manifest.json").read_text())
native_wps_negative_rounds = [json.loads(line) for line in (native_wps_root / "negative/rounds.jsonl").read_text().splitlines()]
native_wps_negative_events = [json.loads(line) for line in (native_wps_root / "negative/native-events.jsonl").read_text().splitlines()]
native_wps_negative_ok = len(native_wps_negative_rounds) == 201
native_wps_negative_summary = {}
for row in native_wps_negative_rounds:
    events = [event for event in native_wps_negative_events if event["round"] == row["round"]]
    names = [event["event"] for event in events]
    captures = [event for event in events if event["event"] == "CAPTURE_READ"]
    native_wps_negative_ok &= len(captures) == 1
    capture = captures[0]
    expected = "CAPTURE_NO_CONTEXT" if not capture["focused"] else (
        "CAPTURE_READY" if capture["focused_target"] else "CAPTURE_PROGRAM_MISMATCH")
    native_wps_negative_ok &= (
        row["code"] == expected and names[0] == "BEGIN" and "BARRIER" in names
        and set(row) == {"round", "client_topology", "scenario", "code", "in_after_capture", "out_before_capture"}
        and type(row["round"]) is int and type(row["in_after_capture"]) is bool
        and type(row["out_before_capture"]) is bool
        and row["in_after_capture"] == ("NATIVE_FOCUS_IN" in names[names.index("CAPTURE_READ") + 1:])
        and row["out_before_capture"] == ("NATIVE_FOCUS_OUT" in names[:names.index("CAPTURE_READ")])
    )
    if row["scenario"] in {"in_then_out", "explicit_gap"}:
        native_wps_negative_ok &= names.index("NATIVE_FOCUS_IN") < names.index("NATIVE_FOCUS_OUT") < names.index("CAPTURE_READ")
    if row["scenario"].startswith("queued_"):
        native_wps_negative_ok &= names.index("GATE_ENTER") < names.index("GATE_RELEASE") < names.index("CAPTURE_READ")
    if row["scenario"] == "queued_cycle":
        restored = names.index("NATIVE_FOCUS_IN", names.index("NATIVE_FOCUS_OUT") + 1)
        native_wps_negative_ok &= names.index("GATE_RELEASE") < names.index("NATIVE_FOCUS_OUT") < restored < names.index("CAPTURE_READ")
    key = row["client_topology"] + "/" + row["scenario"]
    summary = native_wps_negative_summary.setdefault(key, {})
    summary[row["code"]] = summary.get(row["code"], 0) + 1
    if row["scenario"] in {"settled_out", "in_then_out", "explicit_gap", "destroyed"}:
        native_wps_negative_ok &= row["code"] == "CAPTURE_NO_CONTEXT"
    elif row["scenario"] == "other_ic":
        native_wps_negative_ok &= row["code"] == "CAPTURE_PROGRAM_MISMATCH"
native_wps_expected_negative = {}
for topology in ("same_client", "separate_clients"):
    for scenario in ("settled_in", "settled_out", "in_then_out", "explicit_gap", "other_ic",
                     "queued_in", "queued_cycle", "queued_burst", "ungated_in", "ungated_cycle"):
        expected = "CAPTURE_NO_CONTEXT" if scenario in {"settled_out", "in_then_out", "explicit_gap"} else (
            "CAPTURE_PROGRAM_MISMATCH" if scenario == "other_ic" else "CAPTURE_READY")
        native_wps_expected_negative[topology + "/" + scenario] = {expected: 10}
native_wps_expected_negative["same_client/destroyed"] = {"CAPTURE_NO_CONTEXT": 1}
check(
    "wps_native_focus_synthetic_rejection_boundaries",
    native_wps_negative_ok and native_wps_negative_summary == native_wps_negative["summary"] == native_wps_expected_negative
    and native_focus_schema_valid(native_wps_negative_events, set())
    and {row["round"] for row in native_wps_negative_rounds} == set(range(1, 202))
    and native_wps_negative["completed"] and native_wps_negative["server_connections_shared"]
    and native_wps_negative["repetitions"] == 10 and native_wps_negative["commits_sent"] == 0
    and native_wps_manifest["negative_control_captures"] == 201
    and not native_wps_negative["production_changed"] and not native_wps_negative["desktop_input"]
    and all(set(row) <= native_wps_native_fields for row in native_wps_negative_events),
    "201 separate synthetic captures preserve explicit focus-loss/program/destroy refusals, zero commits",
)

live_shared = contract["fcitx_shared_installed_validation"]
live_shared_root = ROOT.parent / "research/assets/fcitx-shared-installed-20261103"
live_shared_manifest = json.loads((live_shared_root / "manifest.json").read_text())
live_shared_rounds = [json.loads(line) for line in (live_shared_root / "rounds.jsonl").read_text().splitlines()]
live_shared_events = [json.loads(line) for line in (live_shared_root / "safe-events.jsonl").read_text().splitlines()]
live_shared_fixed = [row for row in live_shared_rounds if row["group"] == "fixed_batch"]
live_shared_replies = [row for row in live_shared_events if row["event"] == "writeback.capture.reply"]
live_shared_cancel_reply = next(row for row in live_shared_replies if row["request_id"] == 11)
live_shared_next_reply = next(row for row in live_shared_replies if row["request_id"] == 12)
live_shared_cancel_events = [row for row in live_shared_events
                             if live_shared_cancel_reply["monotonic_ms"] <= row["monotonic_ms"]
                             < live_shared_next_reply["monotonic_ms"]]
live_shared_binding_ok = len(live_shared_rounds) == 12 and {row["round"] for row in live_shared_rounds} == set(range(1, 13))
for row in live_shared_rounds:
    replies = [event for event in live_shared_replies if event["request_id"] == row["request_id"]]
    owners = [event for event in live_shared_events if event["event"] == "writeback.capture.owner"
              and event["request_id"] == row["request_id"]]
    live_shared_binding_ok &= (len(replies) == 1 and len(owners) == 1
                               and owners[0]["code"] == "OWNER_READY" and replies[0]["code"] == row["capture_code"])
check_events = {
    "writeback.capture.owner": 12, "writeback.capture.reply": 12, "selection.ready": 12,
    "model.request.completed": 12, "model.request.failed": 0, "writeback.finished": 10,
    "selection.rejected": 0, "writeback.focus.request": 10,
}
live_shared_binding_ok &= all(sum(event["event"] == name for event in live_shared_events) == count
                              for name, count in check_events.items())
check(
    "installed_shared_bus_preserves_remaining_failure_and_undo_boundaries",
    live_shared_binding_ok and live_shared["installed_payload_verified"] and live_shared["actual_session_bus_and_lock"]
    and live_shared["default_No_verified"] and live_shared["fixed_batch_attempts"] == 10
    and live_shared["visible_replacements"] == 9 and live_shared["capture_no_context"] == 1
    and all(live_shared[field] is False for field in (
        "main_display_background_verified", "native_Chinese_undo_fixed", "all_no_context_fixed",
        "automatic_retry_or_guard_relaxation"))
    and all(live_shared_manifest[field] is True for field in (
        "system_install_completed", "installed_payload_matches_final_package", "bridge_and_frontend_same_owner",
        "bridge_owner_pid_matches_user_Fcitx", "actual_session_bus", "actual_session_lock", "private_display",
        "temporary_product_config", "fake_model", "synthetic_DOCX_not_saved_unchanged", "private_test_processes_exited"))
    and all(live_shared_manifest[field] is False for field in (
        "production_code_changed", "synthetic_session_services", "user_Fcitx_restarted_by_tester",
        "main_display_AI_background_observed_before_test", "native_Chinese_undo_fixed", "WPS_all_no_context_fixed",
        "real_WPS_native_failure_cause_proven", "full_main_display_acceptance", "guard_relaxation", "automatic_retry"))
    and live_shared_manifest["actual_bridge_Qt"] == "3_of_3"
    and live_shared_manifest["fixed_batch"] == {
        "attempts": 10, "entry_visible": 10, "capture_ready": 9, "capture_no_context": 1,
        "visible_replacements": 9, "commit_sent": 9, "pre_capture_timeout": 0, "commit_focus_timeout": 0}
    and len(live_shared_fixed) == 10 and {row["round"] for row in live_shared_fixed} == set(range(1, 11))
    and sum(row.get("visible_replacement") is True and row.get("outcome") == "COMMIT_SENT"
            for row in live_shared_fixed) == 9
    and [row["round"] for row in live_shared_fixed if row["capture_code"] == "CAPTURE_NO_CONTEXT"
         and row.get("no_submission") is True] == [8]
    and live_shared_manifest["total"] == {
        "owner_ready": 12, "capture_ready": 11, "capture_no_context": 1, "selection_ready": 12,
        "model_completed": 12, "commit_sent": 10, "capture_timeout": 0, "commit_focus_timeout": 0}
    and len(live_shared_replies) == 12
    and sum(row["code"] == "CAPTURE_READY" for row in live_shared_replies) == 11
    and sum(row["event"] == "writeback.finished" and row.get("code") == "COMMIT_SENT"
            for row in live_shared_events) == 10
    and [row["round"] for row in live_shared_rounds if row["group"] == "extra_default_no"
         and row.get("cancel_no_submit") is True] == [11]
    and not any(row["event"] in ("writeback.focus.request", "writeback.finished") for row in live_shared_cancel_events)
    and [row["round"] for row in live_shared_rounds if row["group"] == "extra_chinese"
         and row.get("visible_replacement") is True] == [12]
    and live_shared_manifest["extra_chinese"]["single_undo_restored_original"] is False
    and (ROOT / live_shared["evidence"]).exists(),
    "installed actual-session WPS 9/10 keeps NO_CONTEXT, default-No cancellation and failed native undo separate from private-bus history",
)

shared_bus = contract["fcitx_shared_bus_integration"]
shared_bridge = (PROJECT_ROOT / "src/fcitx-bridge/bridge.cpp").read_text()
shared_factory = (PROJECT_ROOT / "src/fcitx-bridge/factory.cpp").read_text()
check(
    "shared_fcitx_bus_borrowing_preserves_protocol_and_guards",
    shared_bus["dependency"] == "dbus" and shared_bus["exported_call"] == "DBusModule::bus"
    and shared_bus["public_signature"] == "fcitx::dbus::Bus *()"
    and shared_bus["connection_ownership"] == "borrowed" and shared_bus["request_name"] == "Queue"
    and shared_bus["release_own_name_on_teardown"]
    and all(shared_bus[field] is False for field in (
        "attach_or_close_shared_connection", "fallback_independent_bus", "capture_or_commit_retry",
        "guards_relaxed", "real_WPS_historical_cause_proven", "native_undo_fixed"))
    and 'callWithSignature<fcitx::dbus::Bus *()>("DBusModule::bus")' in shared_factory
    and "releaseName(Service)" in shared_bridge and "attachEventLoop" not in shared_bridge
    and "BusType::Session" not in shared_bridge
    and "[Addon/Dependencies]\n0=dbus" in (PROJECT_ROOT / "src/fcitx-bridge/ai-selection-bridge.conf").read_text(),
    "borrow module Bus without new connection/retry; release own queued name and keep historical-WPS/undo boundaries",
)

shared_evidence = ROOT.parent / "research/assets/fcitx-shared-bus-integration-20261103"
shared_manifest = json.loads((shared_evidence / "manifest.json").read_text())
shared_wps = [json.loads(line) for line in (shared_evidence / "wps-rounds.jsonl").read_text().splitlines()]
shared_fixed = [row for row in shared_wps if row["group"] == "first_ten"]
shared_cancel = [row for row in shared_wps if row["group"] == "additional_cancel_preparation"]
shared_native = json.loads((shared_evidence / "native/manifest.json").read_text())
shared_rounds = [json.loads(line) for line in (shared_evidence / "native/rounds.jsonl").read_text().splitlines()]
shared_events = [json.loads(line) for line in (shared_evidence / "native/native-events.jsonl").read_text().splitlines()]
shared_groups = {}
for event in shared_events:
    shared_groups.setdefault(event["round"], []).append(event)
shared_native_ok = len(shared_rounds) == 2001 and {row["round"] for row in shared_rounds} == set(range(1, 2002))
for row in shared_rounds:
    captures = [event for event in shared_groups[row["round"]] if event["event"] == "CAPTURE_READ"]
    shared_native_ok &= len(captures) == 1
    if len(captures) == 1:
        capture = captures[0]
        expected = "CAPTURE_NO_CONTEXT" if not capture["focused"] else (
            "CAPTURE_READY" if capture["focused_target"] else "CAPTURE_PROGRAM_MISMATCH")
        shared_native_ok &= row["code"] == expected
        if row["scenario"] == "queued_cycle":
            restored = [event for event in shared_groups[row["round"]]
                        if event["event"] == "NATIVE_FOCUS_IN" and event["focused_target"]]
            shared_native_ok &= (row["code"] == "CAPTURE_READY" and bool(restored)
                                 and max(event["sequence"] for event in restored) < capture["sequence"])
for topology in ("same_client", "separate_clients"):
    for scenario in ("settled_in", "settled_out", "in_then_out", "explicit_gap", "other_ic",
                     "queued_in", "queued_cycle", "queued_burst", "ungated_in", "ungated_cycle"):
        shared_native_ok &= sum(row["client_topology"] == topology and row["scenario"] == scenario
                                for row in shared_rounds) == 100
check(
    "shared_integration_evidence_keeps_denominators_and_installation_gate",
    shared_native_ok and shared_native["completed"] and shared_native["private_bus"]
    and shared_native["server_connections_shared"] and not shared_native["production_changed"]
    and not shared_native["desktop_input"] and shared_native["commits_sent"] == 0
    and shared_native["source_sha256"] == "5849cf02014eb852e0b63b46a12748c39067524a7502e0ef2a9748cee27a988f"
    and all(shared_manifest[field] is True for field in (
        "production_shared_bus_integrated", "synthetic_session_lock", "private_display", "fake_model",
        "package_payload_mapped", "bridge_and_frontend_same_owner", "user_background_preserved",
        "synthetic_DOCX_not_saved_unchanged", "final_package_actual_Qt_and_private_restart_passed"))
    and all(shared_manifest[field] is False for field in (
        "guards_relaxed", "automatic_retry_added", "actual_session_bus", "system_install_completed",
        "user_Fcitx_restarted", "native_Chinese_undo_fixed", "full_main_display_acceptance"))
    and shared_manifest["native_rounds"] == 2001 and shared_manifest["polkit_attempt_exit"] == 124
    and shared_manifest["WPS_first_ten"] == {
        "attempts": 10, "capture_ready": 8, "commit_sent": 8, "visible_replacements": 8,
        "pre_capture_primary_timeout": 2, "capture_no_context": 0}
    and len(shared_fixed) == 10 and {row["round"] for row in shared_fixed} == set(range(1, 11))
    and sum(row["capture_code"] == "CAPTURE_READY" and row["outcome"] == "COMMIT_SENT"
            and row.get("visible_replacement") is True for row in shared_fixed) == 8
    and {row["round"] for row in shared_fixed if row["capture_code"] is None
         and row.get("no_submission") is True} == {6, 9}
    and len(shared_cancel) == 2
    and all(row["confirmation_reached"] is False and row["no_submission"] is True for row in shared_cancel),
    "historical shared-bus source baseline and WPS 8/10 retain pre-Capture failures, failed cancel preparation and uninstalled boundary; not current CommitCurrent validation",
)

native_experiment = contract["fcitx_native_focus_experiment"]
native_evidence = ROOT.parent / "research/assets/fcitx-native-focus-order-20261103"
native_ok = True
for variant, shared in (("independent", False), ("shared", True)):
    manifest = json.loads((native_evidence / variant / "manifest.json").read_text())
    rounds = [json.loads(line) for line in (native_evidence / variant / "rounds.jsonl").read_text().splitlines()]
    events = [json.loads(line) for line in (native_evidence / variant / "native-events.jsonl").read_text().splitlines()]
    event_keys = {"event", "round", "sequence", "monotonic_us", "focused", "target_known", "focused_target",
                  "same_as_event", "same_as_latest_in"}
    event_names = {"READY", "BEGIN", "BARRIER", "GATE_ENTER", "GATE_RELEASE", "CAPTURE_READ",
                   "NATIVE_CREATE", "NATIVE_DESTROY", "NATIVE_FOCUS_IN", "NATIVE_FOCUS_OUT"}
    grouped = {}
    for index, event in enumerate(events):
        grouped.setdefault(event["round"], []).append(event)
        native_ok &= (set(event) == event_keys and event["event"] in event_names
                      and event["sequence"] == index + 1
                      and (not index or event["monotonic_us"] >= events[index - 1]["monotonic_us"]))
    native_ok &= (manifest["completed"] and manifest["private_bus"] and not manifest["production_changed"]
                  and not manifest["desktop_input"] and manifest["commits_sent"] == 0
                  and manifest["server_connections_shared"] is shared and manifest["repetitions"] == 100
                  and len(rounds) == 2001 and {row["round"] for row in rounds} == set(range(1, 2002))
                  and manifest["source_sha256"] == "ece648ba14a70b1deab8ce45eeac6c80826450cd3c8e4df730dbef921075a20a")
    for row in rounds:
        captures = [event for event in grouped[row["round"]] if event["event"] == "CAPTURE_READ"]
        native_ok &= len(captures) == 1
        if len(captures) != 1:
            continue
        capture = captures[0]
        expected = "CAPTURE_NO_CONTEXT" if not capture["focused"] else (
            "CAPTURE_READY" if capture["focused_target"] else "CAPTURE_PROGRAM_MISMATCH")
        native_ok &= row["code"] == expected
    for topology in ("same_client", "separate_clients"):
        cycle = [row for row in rounds if row["client_topology"] == topology and row["scenario"] == "queued_cycle"]
        native_ok &= len(cycle) == 100 and all(row["code"] == (
            "CAPTURE_READY" if shared else "CAPTURE_NO_CONTEXT") for row in cycle)
        native_ok &= shared or all(row["in_after_capture"] and row["out_before_capture"] for row in cycle)
check(
    "native_fcitx_focus_AB_is_test_only_with_read_point_evidence",
    native_ok and native_experiment["scope"] == "private_bus_real_frontend_synthetic_IC"
    and native_experiment["captures_per_variant"] == 2001
    and native_experiment["repetitions_per_scenario"] == 100 and native_experiment["shared_bus_test_only"]
    and all(native_experiment[field] is False for field in (
        "production_changed", "real_WPS_cause_proven", "automatic_retry", "guards_relaxed", "native_undo_fixed"))
    and (ROOT / native_experiment["evidence"]).exists(),
    "private real-frontend native read evidence and shared-bus comparison do not imply production or real-WPS/undo fixes",
)

installed_diagnostics_path = ROOT.parent / "research/assets/fcitx-diagnostics-installed-20261103"
installed_diagnostics = json.loads((installed_diagnostics_path / "manifest.json").read_text())
installed_diagnostics_rounds = [json.loads(line) for line in (installed_diagnostics_path / "rounds.jsonl").read_text().splitlines()]
installed_diagnostics_events = [json.loads(line) for line in (installed_diagnostics_path / "safe-events.jsonl").read_text().splitlines()]
installed_diagnostics_fixed = [row for row in installed_diagnostics_rounds if row["group"] == "fixed_batch"]
installed_diagnostics_owner = [row for row in installed_diagnostics_events if row["event"] == "writeback.capture.owner"]
installed_diagnostics_reply = [row for row in installed_diagnostics_events if row["event"] == "writeback.capture.reply"]
installed_diagnostics_sent = [row for row in installed_diagnostics_events if row["event"] == "writeback.finished"]
installed_diagnostics_controls = [
    ("probes.jsonl", "code", 20, 20, 0),
    ("trace-ui-rounds.jsonl", "capture_code", 10, 7, 3),
    ("xtrace-ui-rounds.jsonl", "capture_code", 10, 9, 1),
]
check(
    "installed_capture_diagnostics_keep_failure_denominators_and_causal_limits",
    installed_diagnostics["code_baseline"] == "8b37acb"
    and all(installed_diagnostics[field] is True for field in (
        "actual_session_bus", "actual_session_lock", "private_display",
    ))
    and all(installed_diagnostics[field] is False for field in (
        "production_code_changed", "synthetic_services", "full_main_display_acceptance",
        "historical_two_failures_explained", "native_fcitx_dispatch_order_verified",
        "shared_bus_change_implemented", "guard_relaxation", "automatic_retry",
    ))
    and installed_diagnostics["fixed_batch"] == {
        "attempts": 10, "capture_ready": 8, "no_context": 2, "focus_timeout": 1, "visible_replacements": 7,
    }
    and installed_diagnostics["total"] == {
        "capture_attempts": 52, "owner_ready": 52, "capture_ready": 46, "no_context": 6,
        "product_ready": 52, "model_completed": 32, "model_failed": 0, "commit_sent": 8, "focus_timeout": 1,
    }
    and installed_diagnostics["extra_chinese"]["native_single_undo"] is False
    and all(installed_diagnostics["cleanup"].values())
    and len(installed_diagnostics_fixed) == 10
    and {row["round"] for row in installed_diagnostics_fixed} == set(range(1, 11))
    and all(row["entry_visible"] for row in installed_diagnostics_fixed)
    and sum(row["visible_replacement"] for row in installed_diagnostics_fixed) == 7
    and {row["round"] for row in installed_diagnostics_fixed if row["capture_code"] == "CAPTURE_NO_CONTEXT"} == {1, 6}
    and {row["round"] for row in installed_diagnostics_fixed if row.get("outcome") == "FOCUS_TIMEOUT"} == {9}
    and len(installed_diagnostics_owner) == len(installed_diagnostics_reply) == 52
    and all(row["code"] == "OWNER_READY" for row in installed_diagnostics_owner)
    and {row["request_id"] for row in installed_diagnostics_owner} == set(range(1, 53))
    and {row["request_id"] for row in installed_diagnostics_reply} == set(range(1, 53))
    and sum(row["code"] == "CAPTURE_NO_CONTEXT" for row in installed_diagnostics_reply) == 6
    and sum(row["code"] == "CAPTURE_READY" for row in installed_diagnostics_reply) == 46
    and sum(row["code"] == "COMMIT_SENT" for row in installed_diagnostics_sent) == 8
    and sum(row["code"] == "FOCUS_TIMEOUT" for row in installed_diagnostics_sent) == 1
    and all(set(row) <= {
        "event", "component", "timestamp", "monotonic_ms", "code", "request_id", "elapsed_ms",
        "available", "success", "known", "locked", "mode",
    } for row in installed_diagnostics_events)
    and all(
        len(rows) == count
        and sum(row[field] == "CAPTURE_READY" for row in rows) == ready
        and sum(row[field] == "CAPTURE_NO_CONTEXT" for row in rows) == missing
        for filename, field, count, ready, missing in installed_diagnostics_controls
        for rows in [[json.loads(line) for line in (installed_diagnostics_path / filename).read_text().splitlines()]]
    ),
    "installed live Bridge/private-display WPS: fixed 7 replacements, 2 no-context, 1 focus timeout; separate controls, no causal or undo overclaim",
)

known_sections = set()
for text in design.values():
    known_sections.update(re.findall(r"^## ([ADVP]\d+)\.", text, re.MULTILINE))
bad_references = []
for row in requirements:
    sections = set(row["design_sections"].split(";"))
    cases = set(row["acceptance_tests"].split(";"))
    if not sections <= known_sections or not cases <= acceptance_ids:
        bad_references.append(row["id"])
check(
    "requirement_references_exist",
    not bad_references,
    f"all {len(requirements)} rows map to actual sections and test groups; invalid={bad_references}",
)

invalid_edges = []
for state, targets in transitions.items():
    for target in targets:
        if state not in contract["request_states"] or target not in contract["request_states"]:
            invalid_edges.append((state, target))
check("state_graph_has_only_known_states", not invalid_edges, str(invalid_edges))

reachable = {"Idle"}
while True:
    expanded = reachable | {target for state in reachable for target in transitions[state]}
    if expanded == reachable:
        break
    reachable = expanded
check(
    "request_states_reachable",
    reachable == set(contract["request_states"]),
    f"{len(reachable)} request states reachable",
)
check(
    "error_categories_disjoint",
    not set(contract["fallback_eligible_errors"]) & set(contract["fallback_forbidden_errors"]),
    "eligible failures and forbidden failures do not overlap",
)

fallback_cases = 0
fallback_allowed = 0
for values in itertools.product([False, True], repeat=len(contract["fallback_required_gates"])):
    gates = dict(zip(contract["fallback_required_gates"], values))
    decision = all(gates.values())
    if decision:
        fallback_allowed += 1
        assert gates["privacy_is_normal"] and gates["not_cancelled"] and gates["cloud_enabled"]
    fallback_cases += 1
check(
    "fallback_gate_truth_table",
    fallback_allowed == 1 and fallback_cases == 2 ** len(contract["fallback_required_gates"]),
    f"{fallback_cases} gate combinations, {fallback_allowed} all-guards-true combination",
)

fallback_edges = {
    f"{state}->FallbackPending"
    for state, targets in transitions.items()
    if "FallbackPending" in targets
}
check(
    "fallback_transition_guards",
    fallback_edges == {"LocalConnecting->FallbackPending", "Streaming->FallbackPending"}
    and all(
        contract["request_transition_guards"].get(edge) == ["all_fallback_gates"]
        for edge in fallback_edges
    )
    and {"attempt_is_local", "cloud_attempt_unused"} <= set(contract["fallback_required_gates"]),
    "both fallback edges require every gate, including local attempt and unused cloud attempt",
)

pending_states = [("Idle", 0, 0, None)]
visited_states = set()
attempt_violations = []
while pending_states:
    current = pending_states.pop()
    if current in visited_states:
        continue
    visited_states.add(current)
    state, local_count, cloud_count, attempt_kind = current
    if local_count > 1 or cloud_count > 1:
        attempt_violations.append(current)
        continue
    for target in transitions[state]:
        if target == "FallbackPending":
            edge = f"{state}->{target}"
            gates = {name: True for name in contract["fallback_required_gates"]}
            gates["attempt_is_local"] = attempt_kind == "local"
            gates["cloud_attempt_unused"] = cloud_count == 0
            if "all_fallback_gates" in contract["request_transition_guards"].get(edge, []):
                if not all(gates.values()):
                    continue
        next_local = local_count + (target == "LocalConnecting")
        next_cloud = cloud_count + (target == "CloudConnecting")
        next_kind = "local" if target == "LocalConnecting" else "cloud" if target == "CloudConnecting" else attempt_kind
        pending_states.append((target, next_local, next_cloud, next_kind))
check(
    "guarded_attempt_graph_is_bounded",
    not attempt_violations
    and ("Streaming", 1, 1, "cloud") in visited_states
    and ("Streaming", 0, 1, "cloud") in visited_states,
    f"{len(visited_states)} augmented states explored; violations={attempt_violations}",
)

content = contract["content_contract"]
check(
    "content_projection_and_history_isolation",
    content["raw_response_immutable"]
    and content["default_copy_field"] == content["write_field"] == "plain_text"
    and content["projection_required"]
    and content["history_followup_session"] == "detached"
    and not content["history_restores_target_lease"]
    and not content["host_bridge_reads_full_document"]
    and "plain_text_projection_success" in contract["write_required_gates"]
    and "ContentProjector" in design["02-detailed-design.md"],
    "copy/write use projected text; historical followup never restores a live target",
)

write_gate_count = len(contract["write_required_gates"])
missing_guard_cases = []
for omitted in contract["write_required_gates"]:
    gates = {name: name != omitted for name in contract["write_required_gates"]}
    if all(gates.values()):
        missing_guard_cases.append(omitted)
check(
    "each_write_guard_is_required",
    not missing_guard_cases,
    f"{write_gate_count} single-failed-guard cases prohibit write",
)

broken_links = []
markdown_paths = [PROJECT_ROOT / "README.md", PROJECT_ROOT / "AGENTS.md", *ROOT.parent.rglob("*.md")]
for markdown_path in markdown_paths:
    for target in re.findall(r"\]\(([^)]+)\)", markdown_path.read_text()):
        if "://" not in target and not (markdown_path.parent / target.split("#", 1)[0]).exists():
            broken_links.append(f"{markdown_path.relative_to(PROJECT_ROOT)}: {target}")
check("document_links_resolve", not broken_links, str(broken_links))

expected_hashes = {
    "AI划词产品需求文档-完整版.docx": "eb230159a653c8cedf0016be792810af9f4bc5821addf4fa7c91413aea840e61",
    "AI划词交互原型.html": "d36fcccb78ce91a19c46e80415171e876926940482c42908147366bfcaf26d84",
}
input_hash_failures = []
for filename, expected in expected_hashes.items():
    input_path = PROJECT_ROOT / "docs" / "reference" / filename
    if not input_path.exists() or hashlib.sha256(input_path.read_bytes()).hexdigest() != expected:
        input_hash_failures.append(filename)
check("input_baseline_hashes", not input_hash_failures, str(input_hash_failures))

for name, detail in checks:
    print(f"{'PASS' if name not in errors else 'FAIL'} {name}: {detail}")
print(f"Summary: {len(checks) - len(errors)}/{len(checks)} design checks passed")
if errors:
    raise SystemExit(1)
