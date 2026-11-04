#include "bridge.h"
#include <fcitx/inputcontextmanager.h>
#include <fcitx/surroundingtext.h>
#include <fcitx-utils/capabilityflags.h>
#include <fcitx-utils/utf8.h>
#include <sys/random.h>

namespace Selection {
static constexpr auto Service = "org.deepin.AISelection.FcitxBridge1";
static bool denied(fcitx::InputContext *context)
{
    return !context || context->capabilityFlags().testAny(fcitx::CapabilityFlag::PasswordOrSensitive)
        || context->capabilityFlags().test(fcitx::CapabilityFlag::Terminal);
}
static std::string basename(const std::string &program)
{
    return program.substr(program.find_last_of('/') == std::string::npos ? 0 : program.find_last_of('/') + 1);
}
FcitxBridge::FcitxBridge(fcitx::Instance *instance, fcitx::dbus::Bus &connection)
    : instance_(instance), connection_(connection)
{
    if (!connection_.addObjectVTable("/org/deepin/AISelection/FcitxBridge1", Service, *this)) return;
    nameRequested_ = connection_.requestName(Service, fcitx::dbus::RequestNameFlag::Queue);
    if (!nameRequested_) {
        releaseSlot();
        return;
    }
    try {
        cleanup_ = instance_->eventLoop().addTimeEvent(CLOCK_MONOTONIC, fcitx::now(CLOCK_MONOTONIC) + 1000000, 0,
            [this](fcitx::EventSourceTime *source, uint64_t) {
                expire();
                source->setNextInterval(1000000);
                source->setEnabled(true);
                return true;
            });
    } catch (...) {
        releaseSlot();
        connection_.releaseName(Service);
        throw;
    }
}
FcitxBridge::~FcitxBridge()
{
    cleanup_.reset();
    releaseSlot();
    if (nameRequested_) connection_.releaseName(Service);
}
std::string FcitxBridge::caller() const
{
    return currentMessage() ? currentMessage()->sender() : std::string{};
}
void FcitxBridge::expire()
{
    const auto now = std::chrono::steady_clock::now();
    for (auto lease = leases_.begin(); lease != leases_.end();) {
        if (lease->second.deadline <= now) lease = leases_.erase(lease);
        else ++lease;
    }
}
std::string FcitxBridge::capture(const std::string &selection, const std::string &program)
{
    expire();
    auto *context = instance_->inputContextManager().lastFocusedInputContext();
    const auto sender = caller();
    if (sender.empty()) return "CAPTURE_CALLER_INVALID";
    if (selection.empty() || selection.size() > 256 * 1024 || selection.find('\0') != std::string::npos
        || !fcitx::utf8::validate(selection)) return "CAPTURE_INPUT_INVALID";
    if (!context) return "CAPTURE_NO_CONTEXT";
    if (context->capabilityFlags().testAny(fcitx::CapabilityFlag::PasswordOrSensitive)) return "CAPTURE_PROTECTED";
    if (context->capabilityFlags().test(fcitx::CapabilityFlag::Terminal)) return "CAPTURE_TERMINAL";
    if (!context->hasFocus()) return "CAPTURE_NOT_FOCUSED";
    if (program.empty() || basename(context->program()) != basename(program)) return "CAPTURE_PROGRAM_MISMATCH";
    const auto &surrounding = context->surroundingText();
    const bool verified = surrounding.isValid();
    if (verified && surrounding.selectedText() != selection) return "CAPTURE_SELECTION_MISMATCH";
    for (auto lease = leases_.begin(); lease != leases_.end();) {
        if (lease->second.caller == sender) lease = leases_.erase(lease);
        else ++lease;
    }
    if (leases_.size() >= 64) return "CAPTURE_CAPACITY";
    std::array<unsigned char, 16> random;
    if (getrandom(random.data(), random.size(), 0) != ssize_t(random.size())) return "CAPTURE_RANDOM_FAILED";
    std::string token;
    constexpr char digits[] = "0123456789abcdef";
    for (const auto byte : random) { token += digits[byte >> 4]; token += digits[byte & 15]; }
    leases_.emplace(token, Lease{context->uuid(), sender, selection, verified,
        verified ? surrounding.cursor() : 0, verified ? surrounding.anchor() : 0,
        std::chrono::steady_clock::now() + std::chrono::minutes(5)});
    return token;
}
std::string FcitxBridge::commitCurrent(const std::string &selection, const std::string &program, const std::string &text)
{
    if (caller().empty()) return "CURRENT_CALLER_INVALID";
    if (selection.empty() || selection.size() > 256 * 1024 || selection.find('\0') != std::string::npos
        || !fcitx::utf8::validate(selection)) return "CURRENT_INPUT_INVALID";
    if (text.empty() || text.size() > 128 * 1024 || text.find('\0') != std::string::npos
        || !fcitx::utf8::validate(text)) return "OUTPUT_INVALID";
    auto *context = instance_->inputContextManager().lastFocusedInputContext();
    if (!context) return "CURRENT_NO_CONTEXT";
    if (!context->hasFocus()) return "CURRENT_NOT_FOCUSED";
    if (context->capabilityFlags().testAny(fcitx::CapabilityFlag::PasswordOrSensitive)) return "CURRENT_PROTECTED";
    if (context->capabilityFlags().test(fcitx::CapabilityFlag::Terminal)) return "CURRENT_TERMINAL";
    if (program.empty() || basename(program).empty() || basename(context->program()) != basename(program))
        return "CURRENT_PROGRAM_MISMATCH";
    const auto &surrounding = context->surroundingText();
    if (surrounding.isValid() && surrounding.selectedText() != selection) return "CURRENT_SELECTION_MISMATCH";
    try { context->commitString(text); }
    catch (...) { return "OUTCOME_UNKNOWN"; }
    return "COMMIT_SENT";
}
std::string FcitxBridge::validate(const Lease &lease) const
{
    if (lease.deadline <= std::chrono::steady_clock::now()) return "LEASE_EXPIRED";
    auto *context = instance_->inputContextManager().findByUUID(lease.context);
    if (denied(context)) return "TARGET_BLOCKED";
    if (!context->hasFocus() || instance_->inputContextManager().lastFocusedInputContext() != context)
        return "TARGET_NOT_FOCUSED";
    const auto &surrounding = context->surroundingText();
    if (lease.surroundingVerified && (!surrounding.isValid() || surrounding.cursor() != lease.cursor
        || surrounding.anchor() != lease.anchor || surrounding.selectedText() != lease.selection))
        return "SELECTION_CHANGED";
    if (!lease.surroundingVerified && surrounding.isValid() && surrounding.selectedText() != lease.selection)
        return "SELECTION_CHANGED";
    return "READY";
}
std::string FcitxBridge::check(const std::string &token)
{
    const auto lease = leases_.find(token);
    if (lease == leases_.end() || lease->second.caller != caller()) return "LEASE_INVALID";
    return validate(lease->second);
}
std::string FcitxBridge::commit(const std::string &token, const std::string &text)
{
    const auto lease = leases_.find(token);
    if (lease == leases_.end() || lease->second.caller != caller()) return "LEASE_INVALID";
    const auto saved = lease->second;
    leases_.erase(lease);
    if (text.empty() || text.size() > 128 * 1024 || text.find('\0') != std::string::npos
        || !fcitx::utf8::validate(text)) return "OUTPUT_INVALID";
    const auto status = validate(saved);
    if (status != "READY") return status;
    auto *context = instance_->inputContextManager().findByUUID(saved.context);
    try { context->commitString(text); }
    catch (...) { return "OUTCOME_UNKNOWN"; }
    return "COMMIT_SENT";
}
void FcitxBridge::cancel(const std::string &token)
{
    const auto lease = leases_.find(token);
    if (lease != leases_.end() && lease->second.caller == caller()) leases_.erase(lease);
}
}
