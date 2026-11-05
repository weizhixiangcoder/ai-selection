// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

// ai-selection-cli — agent interface for the AI selection (AI 划词) app.
// Capabilities: aiselection.status, aiselection.settings,
//               aiselection.diagnostic.
// Read-only status plus reversible window/diagnostic dispatch. The user's
// selection content and the AI conversation stay out of scope by design
// (see AGENTS.md privacy rules): the CLI never reads or transmits them.
//
// JSON envelope contract (agent-interface-guidelines.md):
//   success: {"ok":true,"capability":"...","result":{...},"warnings":[]}
//   failure: {"ok":false,"capability":"...","error":{"code":"...","message":"...","details":{}}}
// Exit codes: 0 success, 1 operation failed, 2 invalid args,
//             3 backend unavailable, 4 permission denied.

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTextStream>
#include "capability-catalog.h"

namespace {
using namespace Qt::StringLiterals;

QTextStream g_stdout(stdout);
QString g_capability;
bool g_useJson = true;

// ── envelope helpers ──

void emitResult(const QJsonObject &result, const QJsonArray &warnings = {}, int exitCode = 0)
{
    if (!g_useJson) {
        for (auto it = result.constBegin(); it != result.constEnd(); ++it) {
            const QJsonValue &v = it.value();
            QString text;
            if (v.isString()) {
                text = v.toString();
            } else if (v.isBool()) {
                text = v.toBool() ? u"true"_s : u"false"_s;
            } else if (v.isDouble()) {
                text = QString::number(v.toDouble());
            } else {
                text = QString::fromUtf8(QJsonDocument::fromVariant(v.toVariant()).toJson(QJsonDocument::Indented));
            }
            g_stdout << it.key() << ": " << text << Qt::endl;
        }
        g_stdout.flush();
        std::exit(exitCode);
    }
    QJsonObject envelope;
    envelope[u"ok"_s] = true;
    envelope[u"capability"_s] = g_capability;
    envelope[u"result"_s] = result;
    envelope[u"warnings"_s] = warnings;
    g_stdout << QJsonDocument(envelope).toJson(QJsonDocument::Indented) << Qt::endl;
    g_stdout.flush();
    std::exit(exitCode);
}

void emitError(const QString &capability, const QString &code, const QString &message, int exitCode = 1)
{
    QJsonObject envelope;
    envelope[u"ok"_s] = false;
    envelope[u"capability"_s] = capability;
    envelope[u"error"_s] = QJsonObject{{u"code"_s, code},
                                       {u"message"_s, message},
                                       {u"details"_s, QJsonObject{}}};
    envelope[u"warnings"_s] = QJsonArray{};
    g_stdout << QJsonDocument(envelope).toJson(QJsonDocument::Indented) << Qt::endl;
    g_stdout.flush();
    std::exit(exitCode);
}

void emitInvalidArgs(const QString &message)
{
    emitError(g_capability, u"invalid_args"_s, message, 2);
}

// ── process presence (read-only /proc scan) ──

bool processRunning(const QString &basename)
{
    const QDir proc(u"/proc"_s);
    const QStringList entries = proc.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &pid : entries) {
        bool numeric = false;
        pid.toInt(&numeric);
        if (!numeric) {
            continue;
        }
        QFile cmdline(proc.filePath(pid) + u"/cmdline"_s);
        if (!cmdline.open(QIODevice::ReadOnly)) {
            continue;
        }
        const QList<QByteArray> args = cmdline.readAll().split('\0');
        cmdline.close();
        if (args.isEmpty()) {
            continue;
        }
        const QString exe = QString::fromUtf8(args.first());
        if (QFileInfo(exe).fileName() == basename) {
            return true;
        }
    }
    return false;
}

// ── commands ──

void cmdStatus()
{
    g_capability = u"aiselection.status"_s;
    QJsonObject result;
    result[u"appRunning"_s] = processRunning(u"ai-selection"_s);
    result[u"agentRunning"_s] = processRunning(u"ai-selection-agent"_s);
    QJsonArray warnings;
    warnings.append(u"selection content and AI conversation are never read by this CLI (S2+ red line)"_s);
    emitResult(result, warnings);
}

void cmdSettings()
{
    g_capability = u"aiselection.settings"_s;
    qint64 pid = 0;
    if (!QProcess::startDetached(u"ai-selection"_s, {u"--settings"_s}, QString(), &pid)) {
        emitError(g_capability, u"backend_unavailable"_s,
                  u"Failed to launch ai-selection --settings (graphical session required)"_s, 3);
    }
    QJsonObject result;
    result[u"launched"_s] = true;
    result[u"pid"_s] = pid;
    emitResult(result);
}

void cmdDiagnostic(int quitAfterMs)
{
    g_capability = u"aiselection.diagnostic"_s;
    QProcess proc;
    proc.start(u"ai-selection"_s,
               {u"--diagnostic-only"_s, u"--quit-after-ms"_s, QString::number(quitAfterMs)});
    if (!proc.waitForStarted(5000)) {
        emitError(g_capability, u"backend_unavailable"_s,
                  u"Failed to start ai-selection (graphical session required)"_s, 3);
    }
    const int budgetMs = quitAfterMs + 15000;
    if (!proc.waitForFinished(budgetMs)) {
        proc.kill();
        proc.waitForFinished(3000);
        emitError(g_capability, u"operation_failed"_s,
                  u"diagnostic run did not finish within the lifetime budget"_s, 1);
    }
    QJsonObject result;
    result[u"exitCode"_s] = proc.exitCode();
    result[u"quitAfterMs"_s] = quitAfterMs;
    result[u"output"_s] = QString::fromUtf8(proc.readAllStandardOutput()).left(4000);
    QJsonArray warnings;
    warnings.append(u"diagnostic mode starts without desktop monitoring: no selection is observed"_s);
    emitResult(result, warnings);
}
}  // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app{argc, argv};
    QCoreApplication::setApplicationName(u"ai-selection-cli"_s);

    QCommandLineParser parser;
    parser.setApplicationDescription(
        u"ai-selection-cli — status, settings and diagnostic entry for the AI selection app"_s);
    parser.addHelpOption();
    parser.addOption(QCommandLineOption(u"capabilities"_s,
        u"List the capability catalog (use --json for the JSON envelope)."_s));
    // 能力发现目录：元数据短路，先于语义解析
    if (QCoreApplication::arguments().contains(u"--capabilities"_s)) {
        QTextStream out(stdout);
        const QJsonObject cat = QJsonDocument::fromJson(kCapabilityCatalog).object();
        const bool asJson = QCoreApplication::arguments().contains(u"--json"_s)
            || QCoreApplication::arguments().contains(u"--pretty"_s);
        if (asJson) {
            QJsonObject envelope;
            envelope[u"ok"_s] = true;
            envelope[u"capability"_s] = u"capabilities"_s;
            envelope[u"result"_s] = cat;
            envelope[u"warnings"_s] = QJsonArray{};
            out << QJsonDocument(envelope).toJson(QJsonDocument::Indented) << Qt::endl;
        } else {
            out << "skill: " << cat[u"skill"_s].toString()
                << "\tcli: " << cat[u"cli"_s].toString() << Qt::endl;
            out << QString(u"CAPABILITY"_s).leftJustified(34)
                << QString(u"SAFETY"_s).leftJustified(8) << u"SUMMARY"_s << Qt::endl;
            const QJsonArray caps = cat[u"capabilities"_s].toArray();
            for (const QJsonValue &v : caps) {
                const QJsonObject e = v.toObject();
                out << e[u"capability"_s].toString().leftJustified(34)
                    << e[u"safety"_s].toString().leftJustified(8)
                    << e[u"summary"_s].toString() << Qt::endl;
            }
        }
        std::exit(0);
    }

    QCommandLineOption jsonOpt(u"json"_s, u"Output as JSON envelope to stdout."_s);
    QCommandLineOption prettyOpt(u"pretty"_s, u"Pretty-print JSON output."_s);
    QCommandLineOption statusOpt(u"status"_s, u"Report app/agent process presence (read-only)."_s);
    QCommandLineOption settingsOpt(u"settings"_s, u"Open the settings window (reversible)."_s);
    QCommandLineOption diagnosticOpt(u"diagnostic"_s, u"Run a headless diagnostic smoke test (no desktop monitoring)."_s);
    QCommandLineOption quitOpt(u"quit-after-ms"_s, u"Diagnostic lifetime in milliseconds."_s, u"ms"_s, u"2000"_s);
    for (const auto &opt : {jsonOpt, prettyOpt, statusOpt, settingsOpt, diagnosticOpt, quitOpt}) {
        parser.addOption(opt);
    }

    if (!parser.parse(QCoreApplication::arguments()))
        emitInvalidArgs(parser.errorText());
    if (parser.isSet(u"help"_s))
        parser.showHelp(0);

    g_useJson = parser.isSet(jsonOpt);

    const int selected = (parser.isSet(statusOpt) ? 1 : 0) + (parser.isSet(settingsOpt) ? 1 : 0)
                       + (parser.isSet(diagnosticOpt) ? 1 : 0);
    if (selected == 0) {
        g_capability = u"aiselection.status"_s;
        emitInvalidArgs(u"Specify --status, --settings or --diagnostic"_s);
    }
    if (selected > 1) {
        g_capability = u"aiselection.status"_s;
        emitInvalidArgs(u"Use only one of --status, --settings, --diagnostic per invocation"_s);
    }

    if (parser.isSet(statusOpt)) {
        cmdStatus();
    } else if (parser.isSet(settingsOpt)) {
        cmdSettings();
    } else {
        bool ok = false;
        const int ms = parser.value(quitOpt).toInt(&ok);
        if (!ok || ms <= 0 || ms > 600000) {
            g_capability = u"aiselection.diagnostic"_s;
            emitInvalidArgs(u"--quit-after-ms must be an integer in 1..600000"_s);
        }
        cmdDiagnostic(ms);
    }
}
