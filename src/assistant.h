#pragma once

#include <QList>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QTimer>

// Claude, through the Claude Code command (`claude -p`) the person has signed
// in to: no API key. One `claude` process holds the conversation. It starts on
// the first question, takes each question as a JSON line, and streams the
// answer back. It has no tools, no MCP servers and none of the person's Claude
// Code settings, so it can only read what osprey sends: the charts on the desk,
// as numbers, with each question. After some idle minutes the process stops to
// free its memory; the next question starts a new one and replays the questions
// and answers so far, so the conversation carries on.
class Assistant : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)

public:
    struct Turn {
        QString question;
        QString answer;
    };

    explicit Assistant(QObject *parent = nullptr);
    ~Assistant() override;

    // Where `claude` is: on PATH, else where installers put it. Empty if it
    // isn't found.
    static QString findClaude();
    // One question's message: the charts, then the question.
    static QString compose(const QString &question, const QString &charts);
    static QString systemPrompt();

    void setProgram(const QString &path) { m_program = path; }
    void setWorkDir(const QString &dir) { m_workDir = dir; }
    void setIdleLimit(int ms) { m_idle.setInterval(ms); }

    // `charts` is what ChartView::describe() gave for each chart on the desk.
    Q_INVOKABLE void ask(const QString &question, const QString &charts);
    // Stops the answer being written; the question is dropped.
    Q_INVOKABLE void cancel();
    // A new conversation: forgets the turns and stops the process.
    Q_INVOKABLE void reset();
    bool busy() const { return m_asking; }
    bool running() const { return m_proc && m_proc->state() != QProcess::NotRunning; }
    const QList<Turn> &turns() const { return m_history; }

signals:
    void delta(const QString &text);  // more of the answer
    void finished();                  // the answer is complete
    void failed(const QString &why);  // the answer stopped short, or never started
    void busyChanged();

private:
    void start();
    void stop();
    void readOut();
    void line(const QByteArray &json);
    void fail(const QString &why);
    void setBusy(bool on);

    QString m_program, m_model = "claude-opus-5-5", m_effort = "low", m_workDir;
    QProcess *m_proc = nullptr;
    QByteArray m_pending;
    QString m_errText;
    QList<Turn> m_history;
    bool m_asking = false;
    QTimer m_idle;
};
