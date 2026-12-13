#pragma once

// The application's main window: menus, status bar and the editing canvas,
// plus file handling (new / open / save) and the dialogs.

#include "level.h"
#include "ricochettrace.h"

#include <QMainWindow>

#include <map>
#include <memory>
#include <optional>
#include <string>

class QAction;
class QLabel;
class QMenu;
class QTimer;

namespace mgo {

class LevelWidget;
class RicochetTracer;

class MainWindow final : public QMainWindow {
public:
    MainWindow(int defaultWidth, int defaultHeight, const QString& fontFamily);
    ~MainWindow() override;

    // Loads a level file, replacing the current level. If the file doesn't
    // exist, it will be created on save. Returns false (having told the user)
    // on failure.
    bool loadFile(const QString& fileName);
    // Loads the most recently opened / saved file, if there is one and it
    // still exists. Returns true if a file was loaded.
    bool loadMostRecentFile();

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    void createMenus();
    // Updates everything which reflects the level's state, e.g. title, status
    // bar, menu items' enabled / checked states
    void updateUi();

    // If there are unsaved changes, asks the user whether to save them.
    // Returns false if the user cancelled.
    bool maybeSave();
    void newLevel();
    void open();
    void openRecentFile(const QString& fileName);
    // Recently opened / saved files, most recent first, are kept in the settings
    void addRecentFile(const QString& fileName);
    void updateRecentFilesMenu();
    bool save();
    bool saveAs();
    bool saveTo(const QString& fileName);
    void revert();

    void setMode(Mode mode);
    void choosePolygon();
    void editTitle();
    void editIntroduction();
    // Opens the special object properties dialog, with the given field focused
    enum class SpecialField {
        Motion,
        YSpeed,
        Spin,
        Gravity
    };
    void editSpecialObject(SpecialField focusField);
    void editShipAngle();
    void showHelp();

    // Showing ricochets' paths, as traced by amaze (see RicochetTracer). The
    // level is traced again shortly after each change to it.
    void setShowRicochetPaths(bool show);
    // Asks the user where amaze is (first saying why, if given a reason);
    // returns false if they cancelled
    bool locateAmaze(const QString& why = {});
    // Traces the level if it has changed since it was last traced (or is
    // being traced)
    void traceIfChanged();
    void traced(const RicochetTrace& trace);
    void traceFailed(const QString& message, bool couldNotRun);

    Level m_level;
    LevelWidget* m_canvas;
    QLabel* m_modeLabel;
    QLabel* m_snapLabel;
    QLabel* m_positionLabel;
    QMenu* m_recentFilesMenu { nullptr };

    std::map<Mode, QAction*> m_modeActions;
    std::map<SnapMode, QAction*> m_snapActions;
    QAction* m_revertAction { nullptr };
    QAction* m_undoAction { nullptr };
    QAction* m_redoAction { nullptr };
    QAction* m_deleteAction { nullptr };
    QAction* m_makeSpecialAction { nullptr };
    QAction* m_makeDecorationAction { nullptr };
    QAction* m_makeWallsAction { nullptr };
    QAction* m_makeSoftWallsAction { nullptr };
    QAction* m_specialPropertiesAction { nullptr };
    QAction* m_shipAngleAction { nullptr };

    std::unique_ptr<RicochetTracer> m_tracer;
    QAction* m_showRicochetPathsAction { nullptr };
    QLabel* m_traceLabel { nullptr };
    QTimer* m_traceTimer { nullptr }; // so editing doesn't trace at every step
    std::string m_tracedJson; // the level as last traced (or being traced)
    std::optional<RicochetTrace> m_ricochetTrace;
    bool m_relocatingAmaze { false }; // asking where amaze is, as it couldn't be run
};

} // namespace mgo
