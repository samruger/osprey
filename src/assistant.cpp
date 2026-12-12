#include "assistant.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

Assistant::Assistant(QObject *parent) : QObject(parent) {
    m_program = findClaude();
    m_workDir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/claude";
    m_idle.setSingleShot(true);
    m_idle.setInterval(5 * 60 * 1000);
    connect(&m_idle, &QTimer::timeout, this, [this] {
        if (!m_asking)
            stop();
    });
}

Assistant::~Assistant() { stop(); }

QString Assistant::findClaude() {
    QString found = QStandardPaths::findExecutable("claude");
    if (!found.isEmpty())
        return found;
    // Started from the app launcher, osprey may not have the shell's PATH:
    // look where installers put it.
    const QString h = QDir::homePath();
    for (const QString &p : {h + "/.local/bin/claude", h + "/.claude/local/claude",
                             h + "/.local/share/mise/installs/claude/latest/claude", h + "/.local/share/mise/shims/claude",
                             h + "/.npm-global/bin/claude", QString("/usr/local/bin/claude"), QString("/usr/bin/claude")})
        if (QFileInfo(p).isExecutable())
            return p;
    return {};
}

QString Assistant::systemPrompt() {
    return QStringLiteral(
        "You are Claude, built into osprey, a desk of live crypto price charts from Kraken's public market data. "
        "Osprey only shows charts: it doesn't trade.\n\n"
        "With each question, osprey sends the charts on the person's screen inside <charts> tags. Each <chart> gives "
        "its market, timeframe, indicators with their settings, any lines the person drew, and its candles as CSV, "
        "oldest first, with each indicator's value at each candle. The last candle is still forming. Times are the "
        "person's local time. The chart marked selected=\"yes\" is the one the person has selected: \"this chart\", "
        "\"the chart\" or \"it\" means that one. The others are on the same desk, with fewer candles.\n\n"
        "Read numbers from the data rather than guessing, and say when the data doesn't cover the question (for "
        "example, an indicator that isn't on the chart). Answer in Markdown. Keep answers short unless asked for "
        "detail.");
}

QString Assistant::compose(const QString &question, const QString &charts) {
    QString m;
    if (!charts.trimmed().isEmpty())
        m += "<charts>\n" + charts.trimmed() + "\n</charts>\n\n";
    return m + question.trimmed();
}

void Assistant::start() {
    stop();
    if (m_program.isEmpty())
        m_program = findClaude();
    if (m_program.isEmpty()) {
        fail(tr("Claude Code isn't installed, or osprey can't find the `claude` command."));
        return;
    }
    QDir().mkpath(m_workDir);
    m_proc = new QProcess(this);
    // An empty folder to run in, so no project's CLAUDE.md is read in.
    m_proc->setWorkingDirectory(m_workDir);
    connect(m_proc, &QProcess::readyReadStandardOutput, this, &Assistant::readOut);
    connect(m_proc, &QProcess::readyReadStandardError, this, [this] {
        if (m_proc)
            m_errText = (m_errText + QString::fromUtf8(m_proc->readAllStandardError())).right(2000);
    });
    connect(m_proc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            fail(tr("Couldn't start Claude Code (%1).").arg(m_program));
    });
    connect(m_proc, &QProcess::finished, this, [this, p = m_proc](int code, QProcess::ExitStatus) {
        if (p != m_proc)
            return;
        if (m_asking) {
            const QString why = m_errText.trimmed().isEmpty() ? tr("Claude Code stopped (exit %1).").arg(code)
                                                               : m_errText.trimmed().section('\n', -3);
            fail(why);
        }
        m_proc->deleteLater();
        m_proc = nullptr;
    });
    m_proc->start(m_program, {"-p", "--input-format", "stream-json", "--output-format", "stream-json", "--verbose",
                              "--include-partial-messages",
                              "--tools", "",  // it can only read what osprey sends
                              "--strict-mcp-config", "--setting-sources", "", "--disable-slash-commands",
                              "--no-session-persistence",  // nothing of the conversation is written to disk
                              "--model", m_model, "--effort", m_effort, "--system-prompt", systemPrompt()});
}

void Assistant::stop() {
    if (!m_proc)
        return;
    QProcess *p = m_proc;
    m_proc = nullptr;
    p->disconnect(this);
    p->closeWriteChannel();
    if (!p->waitForFinished(1500))
        p->kill();
    p->deleteLater();
}

void Assistant::ask(const QString &question, const QString &charts) {
    if (m_asking || question.trimmed().isEmpty())
        return;
    const bool fresh = !running();
    if (fresh)
        start();
    if (!m_proc)
        return;  // start() already said why
    QString text = compose(question, charts);
    if (fresh && !m_history.isEmpty()) {
        // A new process knows nothing of the earlier turns: replay them, as a
        // transcript, ahead of the question.
        QString past = "(Our conversation so far, before the charts and question below:)\n";
        for (const auto &t : std::as_const(m_history))
            past += "\n**Me:** " + t.question + "\n\n**You:** " + t.answer + "\n";
        text = past + "\n---\n\n" + text;
    }
    m_history.append({question.trimmed(), QString()});
    m_errText.clear();
    setBusy(true);
    m_idle.stop();
    const QJsonObject msg{{"type", "user"}, {"message", QJsonObject{{"role", "user"}, {"content", text}}}};
    m_proc->write(QJsonDocument(msg).toJson(QJsonDocument::Compact) + '\n');
}

void Assistant::cancel() {
    if (!m_asking)
        return;
    // The process is in the middle of the answer: it goes, and the next
    // question starts a new one that replays the finished turns.
    stop();
    if (!m_history.isEmpty())
        m_history.removeLast();
    setBusy(false);
}

void Assistant::reset() {
    stop();
    m_history.clear();
    setBusy(false);
}

void Assistant::readOut() {
    if (!m_proc)
        return;
    m_pending += m_proc->readAllStandardOutput();
    qsizetype nl;
    while ((nl = m_pending.indexOf('\n')) >= 0) {
        const QByteArray one = m_pending.left(nl).trimmed();
        m_pending.remove(0, nl + 1);
        if (!one.isEmpty())
            line(one);
    }
}

void Assistant::line(const QByteArray &json) {
    const QJsonObject o = QJsonDocument::fromJson(json).object();
    const QString type = o.value("type").toString();
    if (type == "stream_event") {
        const QJsonObject ev = o.value("event").toObject();
        if (ev.value("type") == "content_block_delta" && ev.value("delta").toObject().value("type") == "text_delta") {
            const QString t = ev.value("delta").toObject().value("text").toString();
            if (m_asking && !m_history.isEmpty()) {
                m_history.last().answer += t;
                emit delta(t);
            }
        }
    } else if (type == "result") {
        if (!m_asking)
            return;
        if (o.value("is_error").toBool() || o.value("subtype").toString() != "success") {
            QString why = o.value("result").toString();
            if (why.isEmpty())
                why = tr("Claude couldn't answer (%1).").arg(o.value("subtype").toString());
            fail(why);
            return;
        }
        // If nothing streamed (an older Claude Code), the full answer is here.
        if (!m_history.isEmpty() && m_history.last().answer.isEmpty()) {
            m_history.last().answer = o.value("result").toString();
            emit delta(m_history.last().answer);
        }
        setBusy(false);
        m_idle.start();
        emit finished();
    }
}

void Assistant::fail(const QString &why) {
    if (!m_history.isEmpty() && m_history.last().answer.isEmpty())
        m_history.removeLast();  // a question with no answer isn't worth replaying
    setBusy(false);
    emit failed(why);
}

void Assistant::setBusy(bool on) {
    if (m_asking == on)
        return;
    m_asking = on;
    emit busyChanged();
}
