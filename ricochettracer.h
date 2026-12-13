#pragma once

// Runs "amaze --trace" on a level (see "Tracing a level" in amaze's
// README.md), in the background, to find where its ricochets go.

#include "ricochettrace.h"

#include <QString>
#include <QTemporaryDir>

#include <functional>
#include <memory>
#include <string>

class QProcess;

namespace mgo {

class RicochetTracer final {
public:
    // Called (on the GUI thread) with each trace, or why it failed, and
    // whether that's because amaze couldn't be run at all (as when its path
    // is wrong)
    RicochetTracer(
        std::function<void(const RicochetTrace&)> onTraced,
        std::function<void(const QString& message, bool couldNotRun)> onFailed);
    ~RicochetTracer();
    RicochetTracer(const RicochetTracer&) = delete;
    RicochetTracer& operator=(const RicochetTracer&) = delete;

    // amaze: its executable, or on macOS its app bundle
    void setAmazePath(const QString& path);
    // The executable for a path given as setAmazePath() takes it
    static QString amazeExecutable(const QString& path);
    // Whether a path given as setAmazePath() takes it is a program (not, say,
    // a folder)
    static bool isAmazeExecutable(const QString& path);

    // Traces the level (as JSON) for the given time, stopping any trace still
    // running, as it's out of date
    void trace(const std::string& levelJson, double seconds);
    void stop();
    bool isRunning() const;

private:
    void finished(int exitCode, bool crashed);

    std::function<void(const RicochetTrace&)> m_onTraced;
    std::function<void(const QString&, bool)> m_onFailed;
    QString m_amaze;
    QTemporaryDir m_dir; // for the level file amaze reads
    std::unique_ptr<QProcess> m_process;
};

} // namespace mgo
