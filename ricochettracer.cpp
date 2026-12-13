#include "ricochettracer.h"
#include "log.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>

#include <exception>

namespace mgo {

RicochetTracer::RicochetTracer(
    std::function<void(const RicochetTrace&)> onTraced,
    std::function<void(const QString&, bool)> onFailed)
    : m_onTraced(std::move(onTraced))
    , m_onFailed(std::move(onFailed))
{
}

RicochetTracer::~RicochetTracer()
{
    stop();
}

void RicochetTracer::setAmazePath(const QString& path)
{
    m_amaze = amazeExecutable(path);
}

QString RicochetTracer::amazeExecutable(const QString& path)
{
    // An app bundle's executable is Contents/MacOS/<name>. (Cleaned, as a file
    // dialog may give a bundle as "amaze.app/", which has no suffix.)
    const QFileInfo info(QDir::cleanPath(path));
    if (info.isDir() && info.suffix() == "app") {
        return QDir(info.absoluteFilePath()).filePath("Contents/MacOS/" + info.completeBaseName());
    }
    return path;
}

bool RicochetTracer::isAmazeExecutable(const QString& path)
{
    const QFileInfo info(amazeExecutable(path));
    return info.isFile() && info.isExecutable();
}

void RicochetTracer::trace(const std::string& levelJson, double seconds)
{
    stop();
    if (!m_dir.isValid()) {
        m_onFailed("Couldn't make a temporary folder for the level to trace", false);
        return;
    }
    const QString levelFile = m_dir.filePath("trace.lvl");
    QFile file(levelFile);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)
        || file.write(QByteArray::fromStdString(levelJson))
            != static_cast<qint64>(levelJson.size())) {
        m_onFailed("Couldn't write the level to trace to " + levelFile, false);
        return;
    }
    file.close();

    m_process = std::make_unique<QProcess>();
    QProcess* process = m_process.get();
    QObject::connect(
        process,
        &QProcess::finished,
        process,
        [this](int exitCode, QProcess::ExitStatus status) {
            finished(exitCode, status == QProcess::CrashExit);
        });
    QObject::connect(process, &QProcess::errorOccurred, process, [this](QProcess::ProcessError error) {
        // (Otherwise finished() reports it)
        if (error == QProcess::FailedToStart) {
            const QString message = "Couldn't run amaze (" + m_amaze + ")";
            Log::warn("{}", message.toStdString());
            // It won't finish, so it's done with (deleted later, as this is
            // called from one of its signals)
            m_process->disconnect();
            m_process.release()->deleteLater();
            m_onFailed(message, true);
        }
    });
    process->start(
        m_amaze, { "--trace", levelFile, "--seconds", QString::number(seconds) });
}

void RicochetTracer::stop()
{
    if (!m_process) {
        return;
    }
    // Its results are out of date, so it's not reported
    m_process->disconnect();
    if (m_process->state() != QProcess::NotRunning) {
        m_process->kill();
        m_process->waitForFinished(1000);
    }
    m_process.reset();
}

bool RicochetTracer::isRunning() const
{
    return m_process && m_process->state() != QProcess::NotRunning;
}

void RicochetTracer::finished(int exitCode, bool crashed)
{
    const QByteArray output = m_process->readAllStandardOutput();
    const QString errors = QString::fromUtf8(m_process->readAllStandardError()).trimmed();
    // (Deleted later, as this is called from one of its signals)
    m_process.release()->deleteLater();
    if (crashed || exitCode != 0) {
        QString message = crashed ? "amaze crashed while tracing"
                                  : QString("amaze couldn't trace the level (exit code %1)").arg(exitCode);
        if (!errors.isEmpty()) {
            message += ": " + errors;
        }
        Log::warn("{}", message.toStdString());
        m_onFailed(message, false);
        return;
    }
    try {
        m_onTraced(parseRicochetTrace(output));
    } catch (const std::exception& e) {
        Log::warn("{}", e.what());
        m_onFailed(QString::fromStdString(e.what()), false);
    }
}

} // namespace mgo
