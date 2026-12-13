#include "mainwindow.h"
#include "levelwidget.h"
#include "log.h"
#include "ricochettracer.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QSettings>
#include <QStatusBar>
#include <QTimer>

#include <algorithm>
#include <array>
#include <cmath>
#include <exception>

namespace mgo {

namespace {

constexpr const char* WINDOW_GEOMETRY = "window/geometry";
constexpr const char* LAST_DIRECTORY = "files/lastDirectory";
constexpr const char* RECENT_FILES = "files/recent";
constexpr qsizetype MAX_RECENT_FILES = 10;
constexpr const char* AMAZE_PATH = "trace/amazePath";
constexpr const char* SHOW_RICOCHET_PATHS = "trace/showRicochetPaths";
// How long the level is traced for, in seconds of play
constexpr double TRACE_SECONDS = 60.0;
// After a change to the level, it's traced once there's been no change for
// this long, so dragging something doesn't trace it at every step
constexpr int TRACE_DELAY_MS = 200;

#ifdef Q_OS_MACOS
constexpr const char* CMD = "Cmd";
constexpr const char* ALT = "Option";
#else
constexpr const char* CMD = "Ctrl";
constexpr const char* ALT = "Alt";
#endif

QString modeName(Mode mode)
{
    switch (mode) {
        case Mode::LINE:
            return "Line";
        case Mode::SOFT_WALL:
            return "Soft Wall";
        case Mode::BREAKABLE:
            return "Breakable Line";
        case Mode::DECORATION:
            return "Decoration";
        case Mode::EDIT:
            return "Select";
        case Mode::START:
            return "Start Position";
        case Mode::EXIT:
            return "Exit";
        case Mode::FUEL:
            return "Fuel";
        case Mode::SPECIAL:
            return "Special Object";
        case Mode::RICOCHET:
            return "Ricochet Object";
        case Mode::EJECTOR:
            return "Ejector";
        case Mode::POLYGON_CENTRE:
        case Mode::POLYGON_RADIUS:
            return "Polygon";
    }
    return {};
}

// A short reminder of how to use the current mode
QString modeHint(Mode mode)
{
    switch (mode) {
        case Mode::LINE:
        case Mode::SOFT_WALL:
        case Mode::BREAKABLE:
        case Mode::DECORATION:
            return "Click to start a line, then click to add each point. Right-click to finish; "
                   "Esc to return to Select.";
        case Mode::SPECIAL:
            return "Click to start a line, then click to add each point. Right-click finishes "
                   "the object; Esc returns to Select.";
        case Mode::EDIT:
            return QString(
                       "Click or drag a box to select (%1 adds to the selection). Drag the "
                       "selection to move it, its handle to rotate it (Shift: 15\u00b0 "
                       "steps), or a vertex to reshape. Right-click for more.")
                .arg(CMD);
        case Mode::START:
            return "Click to place the ship; it's then selected, so it can be moved or rotated (double-click it to type an exact angle).";
        case Mode::EXIT:
            return "Click to place the exit; it's then selected, so it can be moved.";
        case Mode::FUEL:
            return "Click to place fuel; click existing fuel to remove it.";
        case Mode::RICOCHET:
            return "Click to place a ricochet object; it's then selected, so its direction and "
                   "speed can be set with Special Object Properties.";
        case Mode::EJECTOR:
            return "Click to place an ejector; it's then selected, so it can be rotated, and what "
                   "it ejects set with Special Object Properties.";
        case Mode::POLYGON_CENTRE:
            return "Click to place the polygon's centre.";
        case Mode::POLYGON_RADIUS:
            return "Move to size and rotate the polygon, then click to place it.";
    }
    return {};
}

QString snapName(SnapMode snapMode)
{
    switch (snapMode) {
        case SnapMode::AUTO:
            return "Auto";
        case SnapMode::GRID:
            return "Grid";
        case SnapMode::LINE:
            return "Line";
        case SnapMode::NONE:
            return "None";
    }
    return {};
}

// The special object properties dialog's motion choices
enum Motion {
    NONE,
    PATH,
    BOX,
    RICOCHET,
    DIFFERING // only when editing several objects whose motions differ
};

// The fields of the special object properties dialog, for one object
struct SpecialProperties {
    int motion { NONE };
    // Path. The dialog edits the end of the path; there can be more points,
    // added from the canvas's context menu.
    double pathSpeed { 0 };
    double endX { 0 };
    double endY { 0 };
    bool pathLoops { false };
    // Box
    double xSpeed { 0 };
    double xRange { 0 };
    double ySpeed { 0 };
    double yRange { 0 };
    // Ricochet
    double ricochetAngle { 0 };
    double ricochetSpeed { 0 };
    double timeToLive { 0 };
    // Ejecting ricochets
    bool ejects { false };
    double ejectAngle { 0 };
    double ejectSpeed { 0 };
    double ejectPeriod { 0 };
    double ejectTimeToLive { 0 };
    double spin { 0 };
    double gravity { 0 };
};

SpecialProperties specialProperties(const SpecialObject& object)
{
    SpecialProperties p;
    const bool hasBox = object.xDelta != 0 || object.yDelta != 0 || object.xMaxDifference != 0
        || object.yMaxDifference != 0;
    p.motion = object.ricochets ? RICOCHET
        : !object.pathOffsets.empty() ? PATH
        : hasBox                      ? BOX
                                      : NONE;

    QPointF end(100, 0);
    double pathSpeed = object.pathSpeed;
    if (!object.pathOffsets.empty()) {
        end = object.pathOffsets.back();
    } else if (object.xMaxDifference != 0 || object.yMaxDifference != 0) {
        // Start from the box's corner, in the direction it moves initially
        end = QPointF(
            std::copysign(object.xMaxDifference, object.xDelta),
            std::copysign(object.yMaxDifference, object.yDelta));
        pathSpeed = std::hypot(object.xDelta, object.yDelta);
    }
    p.pathSpeed = pathSpeed > 0 ? pathSpeed : 0.5;
    p.endX = end.x();
    p.endY = end.y();
    p.pathLoops = object.pathLoops;

    p.xSpeed = object.xDelta;
    p.xRange = object.xMaxDifference;
    p.ySpeed = object.yDelta;
    p.yRange = object.yMaxDifference;

    p.ricochetAngle = object.ricochetAngle;
    p.ricochetSpeed = object.ricochets ? object.ricochetSpeed : 1;
    p.timeToLive = object.timeToLive;

    p.ejects = object.ejects;
    p.ejectAngle = object.ejectAngle;
    p.ejectSpeed = object.ejectSpeed;
    p.ejectPeriod = object.ejectPeriod;
    p.ejectTimeToLive = object.ejectTimeToLive;

    p.spin = object.rotationDelta;
    p.gravity = object.gravity;
    return p;
}

// The object with its motion set from the properties
SpecialObject withSpecialProperties(const SpecialObject& object, const SpecialProperties& p)
{
    SpecialObject result = object;
    result.xDelta = result.xMaxDifference = result.yDelta = result.yMaxDifference = 0;
    result.pathOffsets.clear();
    result.pathSpeed = 0;
    result.pathLoops = false;
    result.ricochets = false;
    result.ricochetAngle = result.ricochetSpeed = result.timeToLive = 0;
    if (p.motion == PATH) {
        result.pathOffsets = object.pathOffsets;
        const QPointF newEnd(p.endX, p.endY);
        if (result.pathOffsets.empty()) {
            result.pathOffsets.push_back(newEnd);
        } else {
            result.pathOffsets.back() = newEnd;
        }
        result.pathSpeed = p.pathSpeed;
        result.pathLoops = p.pathLoops;
    } else if (p.motion == BOX) {
        result.xDelta = p.xSpeed;
        result.xMaxDifference = p.xRange;
        result.yDelta = p.ySpeed;
        result.yMaxDifference = p.yRange;
    } else if (p.motion == RICOCHET) {
        result.ricochets = true;
        result.ricochetAngle = p.ricochetAngle;
        result.ricochetSpeed = p.ricochetSpeed;
        result.timeToLive = p.timeToLive;
    }
    result.ejects = p.motion != RICOCHET && p.ejects;
    result.ejectAngle = p.ejectAngle;
    result.ejectSpeed = p.ejectSpeed;
    result.ejectPeriod = p.ejectPeriod;
    result.ejectTimeToLive = p.ejectTimeToLive;
    result.rotationDelta = p.spin;
    result.gravity = p.gravity;
    return result;
}

// A spin box for a property of one or more special objects. If their values
// differ, it shows "Differs" (at a value just below the real minimum) until
// it's changed; going back down to "Differs" leaves the property as it was on
// each object. There can also be text shown for 0, e.g. "For ever".
class PropertySpinBox final : public QDoubleSpinBox {
public:
    PropertySpinBox(QWidget* parent, double min, double max, int decimals)
        : QDoubleSpinBox(parent)
        , m_min(min)
    {
        setDecimals(decimals);
        setRange(min, max);
    }

    void setZeroText(const QString& text)
    {
        m_zeroText = text;
        lineEdit()->setText(textFromValue(value()));
    }

    // Shows the value, if they're all the same, else "Differs"
    void setValues(const std::vector<double>& values)
    {
        if (std::ranges::all_of(values, [&](double v) { return v == values.front(); })) {
            setValue(values.front());
        } else {
            m_differing = true;
            setMinimum(m_min - 1);
            setValue(minimum());
        }
    }

    // Whether it's (still) showing "Differs", so the property shouldn't change
    bool isDiffering() const { return m_differing && value() <= minimum(); }

    // The value chosen, if it's not differing
    double propertyValue() const { return std::max(value(), m_min); }

protected:
    QString textFromValue(double value) const override
    {
        if (m_differing && value <= minimum()) {
            return DIFFERS;
        }
        if (!m_zeroText.isEmpty() && value == 0) {
            return m_zeroText;
        }
        return QDoubleSpinBox::textFromValue(value);
    }

    double valueFromText(const QString& text) const override
    {
        if (m_differing && text == DIFFERS) {
            return minimum();
        }
        if (!m_zeroText.isEmpty() && text == m_zeroText) {
            return 0;
        }
        return QDoubleSpinBox::valueFromText(text);
    }

    QValidator::State validate(QString& text, int& pos) const override
    {
        const QValidator::State state = QDoubleSpinBox::validate(text, pos);
        if (state != QValidator::Invalid) {
            return state;
        }
        for (const QString& special : { m_differing ? DIFFERS : QString(), m_zeroText }) {
            if (special.isEmpty() || !special.startsWith(text)) {
                continue;
            }
            return text == special ? QValidator::Acceptable : QValidator::Intermediate;
        }
        return state;
    }

private:
    inline static const QString DIFFERS = "Differs";
    double m_min;
    bool m_differing { false };
    QString m_zeroText;
};

} // namespace

MainWindow::MainWindow(int defaultWidth, int defaultHeight, const QString& fontFamily)
{
    m_canvas = new LevelWidget(m_level, this);
    if (!fontFamily.isEmpty()) {
        m_canvas->setFont(QFont(fontFamily));
    }
    setCentralWidget(m_canvas);
    m_canvas->setChangedCallback([this] { updateUi(); });
    m_canvas->setSpecialObjectDoubleClickedCallback(
        [this] { editSpecialObject(SpecialField::Motion); });
    m_canvas->setShipDoubleClickedCallback([this] { editShipAngle(); });
    m_canvas->setFocus();

    m_modeLabel = new QLabel(this);
    m_snapLabel = new QLabel(this);
    m_positionLabel = new QLabel(this);
    m_positionLabel->setMinimumWidth(
        m_positionLabel->fontMetrics().horizontalAdvance("0000, 0000"));
    m_traceLabel = new QLabel(this);
    m_traceLabel->hide();
    statusBar()->addPermanentWidget(m_traceLabel);
    statusBar()->addPermanentWidget(m_modeLabel);
    statusBar()->addPermanentWidget(m_snapLabel);
    statusBar()->addPermanentWidget(m_positionLabel);

    m_tracer = std::make_unique<RicochetTracer>(
        [this](const RicochetTrace& trace) { traced(trace); },
        [this](const QString& message, bool couldNotRun) { traceFailed(message, couldNotRun); });
    m_traceTimer = new QTimer(this);
    m_traceTimer->setSingleShot(true);
    m_traceTimer->setInterval(TRACE_DELAY_MS);
    connect(m_traceTimer, &QTimer::timeout, this, [this] { traceIfChanged(); });

    createMenus();

    QSettings settings;
    if (!restoreGeometry(settings.value(WINDOW_GEOMETRY).toByteArray())) {
        resize(defaultWidth, defaultHeight);
    }
    // Showing ricochets' paths, as when last run, if amaze is still there
    const QString amaze = settings.value(AMAZE_PATH).toString();
    if (settings.value(SHOW_RICOCHET_PATHS, false).toBool() && !amaze.isEmpty()
        && RicochetTracer::isAmazeExecutable(amaze)) {
        m_showRicochetPathsAction->setChecked(true);
        setShowRicochetPaths(true);
    }
    updateUi();
}

MainWindow::~MainWindow() = default;

void MainWindow::createMenus()
{
    // Adds an action to the menu, calling fn when triggered
    auto add = [this](
                   QMenu* menu,
                   const QString& text,
                   QList<QKeySequence> shortcuts,
                   std::function<void()> fn) {
        QAction* action = menu->addAction(text);
        action->setShortcuts(shortcuts);
        // By default, on macOS Qt guesses from their text which actions belong
        // in the application menu, e.g. it would make Insert > Exit the Quit
        // item. Roles are set explicitly where needed instead.
        action->setMenuRole(QAction::NoRole);
        connect(action, &QAction::triggered, this, [this, fn = std::move(fn)] {
            fn();
            m_canvas->viewport()->update();
            updateUi();
        });
        return action;
    };

    // File
    QMenu* fileMenu = menuBar()->addMenu("&File");
    add(fileMenu, "&New", { QKeySequence::New }, [this] { newLevel(); });
    add(fileMenu, "&Open...", { QKeySequence::Open }, [this] { open(); });
    m_recentFilesMenu = fileMenu->addMenu("Open &Recent");
    updateRecentFilesMenu();
    fileMenu->addSeparator();
    add(fileMenu, "&Save", { QKeySequence::Save }, [this] { save(); });
    add(fileMenu, "Save &As...", { QKeySequence::SaveAs }, [this] { saveAs(); });
    m_revertAction = add(fileMenu, "&Revert to Saved", {}, [this] { revert(); });
    fileMenu->addSeparator();
    QAction* quitAction = add(fileMenu, "&Quit", { QKeySequence::Quit }, [this] { close(); });
    quitAction->setMenuRole(QAction::QuitRole);

    // Edit
    QMenu* editMenu = menuBar()->addMenu("&Edit");
    m_undoAction = add(editMenu, "&Undo", { QKeySequence::Undo }, [this] { m_level.undo(); });
    m_redoAction = add(
        editMenu, "&Redo", { QKeySequence::Redo, QKeySequence(Qt::CTRL | Qt::Key_Y) }, [this] {
            m_level.redo();
        });
    editMenu->addSeparator();
    m_deleteAction = add(
        editMenu,
        "&Delete Selection",
        { QKeySequence(Qt::Key_Delete), QKeySequence(Qt::Key_Backspace) },
        [this] { m_level.deleteSelection(); });
    editMenu->addSeparator();
    add(editMenu, "Level &Title...", { QKeySequence(Qt::Key_T) }, [this] { editTitle(); });
    add(editMenu, "Level &Introduction...", { QKeySequence(Qt::Key_I) }, [this] {
        editIntroduction();
    });

    // Insert (and select): these are the editing modes
    auto* modeGroup = new QActionGroup(this);
    auto addMode = [&](QMenu* menu, const QString& text, QKeySequence shortcut, Mode mode) {
        QAction* action = add(menu, text, { shortcut }, [this, mode] { setMode(mode); });
        action->setCheckable(true);
        modeGroup->addAction(action);
        m_modeActions[mode] = action;
    };
    editMenu->addSeparator();
    addMode(editMenu, "&Select", QKeySequence(Qt::SHIFT | Qt::Key_E), Mode::EDIT);
    QAction* selectAllAction = add(editMenu, "Select &All", { QKeySequence::SelectAll }, [this] {
        m_level.changeMode(Mode::EDIT);
        m_level.selectAll();
    });

    QMenu* insertMenu = menuBar()->addMenu("&Insert");
    addMode(insertMenu, "&Line", QKeySequence(Qt::SHIFT | Qt::Key_L), Mode::LINE);
    addMode(insertMenu, "Soft &Wall", QKeySequence(Qt::SHIFT | Qt::Key_W), Mode::SOFT_WALL);
    addMode(insertMenu, "&Breakable Line", QKeySequence(Qt::SHIFT | Qt::Key_B), Mode::BREAKABLE);
    addMode(insertMenu, "&Decoration", QKeySequence(Qt::SHIFT | Qt::Key_D), Mode::DECORATION);
    addMode(insertMenu, "Special &Object", QKeySequence(Qt::SHIFT | Qt::Key_V), Mode::SPECIAL);
    addMode(insertMenu, "&Ricochet Object", QKeySequence(Qt::SHIFT | Qt::Key_R), Mode::RICOCHET);
    addMode(insertMenu, "E&jector", QKeySequence(Qt::SHIFT | Qt::Key_J), Mode::EJECTOR);
    // Polygon asks for the number of sides first, so isn't a plain mode change
    QAction* polygonAction
        = add(insertMenu, "&Polygon...", { QKeySequence(Qt::SHIFT | Qt::Key_P) }, [this] {
              choosePolygon();
          });
    polygonAction->setCheckable(true);
    modeGroup->addAction(polygonAction);
    m_modeActions[Mode::POLYGON_CENTRE] = polygonAction;
    insertMenu->addSeparator();
    addMode(insertMenu, "&Fuel", QKeySequence(Qt::SHIFT | Qt::Key_F), Mode::FUEL);
    addMode(insertMenu, "&Start Position", QKeySequence(Qt::SHIFT | Qt::Key_S), Mode::START);
    addMode(insertMenu, "E&xit", QKeySequence(Qt::SHIFT | Qt::Key_X), Mode::EXIT);

    // Object: operations on the selection
    QMenu* objectMenu = menuBar()->addMenu("&Object");
    m_makeSpecialAction = add(
        objectMenu, "&Make Special Object from Selection", { QKeySequence(Qt::Key_V) }, [this] {
            m_level.convertSelectionToSpecialObject();
        });
    m_makeDecorationAction = add(objectMenu, "Make &Decoration from Selection", {}, [this] {
        m_level.convertSelectionToDecoration();
    });
    m_makeWallsAction = add(objectMenu, "Make &Solid Lines from Selection", {}, [this] {
        m_level.convertSelectionToWalls();
    });
    m_makeSoftWallsAction = add(objectMenu, "Make Soft &Walls from Selection", {}, [this] {
        m_level.convertSelectionToSoftWalls();
    });
    objectMenu->addSeparator();
    m_specialPropertiesAction
        = add(objectMenu, "Special Object &Properties...", { QKeySequence(Qt::Key_X) }, [this] {
              editSpecialObject(SpecialField::Motion);
          });
    m_shipAngleAction = add(objectMenu, "Ship Start &Angle...", {}, [this] { editShipAngle(); });
    // Old shortcuts for editing individual properties, which open the same
    // dialog at the relevant field
    for (auto [key, field] : std::array<std::pair<Qt::Key, SpecialField>, 3> {
             { { Qt::Key_Y, SpecialField::YSpeed },
               { Qt::Key_R, SpecialField::Spin },
               { Qt::Key_G, SpecialField::Gravity } } }) {
        auto* action = new QAction(this);
        action->setShortcut(QKeySequence(key));
        connect(action, &QAction::triggered, this, [this, field] {
            editSpecialObject(field);
            updateUi();
        });
        addAction(action);
    }

    // The context menu has the operations on the selection, and the modes
    // (sharing the menu bar's actions, so they're checked and enabled alike)
    auto separator = [this] {
        auto* action = new QAction(this);
        action->setSeparator(true);
        return action;
    };
    auto* contextInsertMenu = new QMenu("Insert", this);
    contextInsertMenu->addActions(
        { m_modeActions.at(Mode::LINE),
          m_modeActions.at(Mode::SOFT_WALL),
          m_modeActions.at(Mode::BREAKABLE),
          m_modeActions.at(Mode::DECORATION),
          m_modeActions.at(Mode::SPECIAL),
          m_modeActions.at(Mode::RICOCHET),
          m_modeActions.at(Mode::EJECTOR),
          m_modeActions.at(Mode::POLYGON_CENTRE),
          separator(),
          m_modeActions.at(Mode::FUEL),
          m_modeActions.at(Mode::START),
          m_modeActions.at(Mode::EXIT) });
    m_canvas->setContextMenuActions(
        { m_deleteAction,
          m_makeSpecialAction,
          m_makeDecorationAction,
          m_makeWallsAction,
          m_makeSoftWallsAction,
          m_specialPropertiesAction,
          separator(),
          selectAllAction,
          separator(),
          m_modeActions.at(Mode::EDIT),
          contextInsertMenu->menuAction() });

    // View
    QMenu* viewMenu = menuBar()->addMenu("&View");
    add(viewMenu, "Zoom &In", { QKeySequence::ZoomIn, QKeySequence(Qt::Key_Equal) }, [this] {
        m_canvas->zoomIn();
    });
    add(viewMenu, "Zoom &Out", { QKeySequence::ZoomOut, QKeySequence(Qt::Key_Minus) }, [this] {
        m_canvas->zoomOut();
    });
    viewMenu->addSeparator();
    m_showRicochetPathsAction = add(viewMenu, "Show Ricochet &Paths", { QKeySequence(Qt::Key_P) }, [this] {
        setShowRicochetPaths(m_showRicochetPathsAction->isChecked());
    });
    m_showRicochetPathsAction->setCheckable(true);
    add(viewMenu, "&Locate amaze...", {}, [this] { locateAmaze(); });
    editMenu->addSeparator();
    QMenu* snapMenu = editMenu->addMenu("S&nap To");
    auto* snapGroup = new QActionGroup(this);
    for (SnapMode snapMode : { SnapMode::AUTO, SnapMode::GRID, SnapMode::LINE, SnapMode::NONE }) {
        QString text = snapMode == SnapMode::AUTO ? "Grid and Lines" : snapName(snapMode);
        QAction* action
            = add(snapMenu, text, {}, [this, snapMode] { m_level.setSnapMode(snapMode); });
        action->setCheckable(true);
        snapGroup->addAction(action);
        m_snapActions[snapMode] = action;
    }
    snapMenu->addSeparator();
    add(snapMenu, "&Next Snap Mode", { QKeySequence(Qt::Key_S) }, [this] {
        m_level.cycleSnapMode();
    });

    // Help
    QMenu* helpMenu = menuBar()->addMenu("&Help");
    add(helpMenu, "&Mouse and Keyboard", {}, [this] { showHelp(); });
}

void MainWindow::updateUi()
{
    const std::string& fileName = m_level.fileName();
    QString title
        = fileName.empty() ? "Untitled" : QFileInfo(QString::fromStdString(fileName)).fileName();
    title += "[*]";
    if (!m_level.description().empty()) {
        title += " - " + QString::fromStdString(m_level.description());
    }
    setWindowTitle(title);
    setWindowFilePath(QString::fromStdString(fileName));
    setWindowModified(m_level.isDirty());

    const Mode mode
        = m_level.mode() == Mode::POLYGON_RADIUS ? Mode::POLYGON_CENTRE : m_level.mode();
    m_modeActions.at(mode)->setChecked(true);
    m_snapActions.at(m_level.snapMode())->setChecked(true);

    statusBar()->showMessage(modeHint(m_level.mode()));
    m_canvas->refreshCursor();
    m_modeLabel->setText("Mode: " + modeName(m_level.mode()));
    m_snapLabel->setText("Snap: " + snapName(m_level.snapMode()));
    if (auto pos = m_canvas->cursorPosition()) {
        m_positionLabel->setText(QString("%1, %2").arg(qRound(pos->x())).arg(qRound(pos->y())));
    } else {
        m_positionLabel->clear();
    }

    m_revertAction->setEnabled(
        m_level.isDirty() && QFileInfo::exists(QString::fromStdString(fileName)));
    m_undoAction->setEnabled(m_level.canUndo());
    m_redoAction->setEnabled(m_level.canRedo());
    m_deleteAction->setEnabled(m_level.hasSelection());
    m_makeSpecialAction->setEnabled(m_level.hasSelectedLines());
    m_makeDecorationAction->setEnabled(m_level.canConvertSelectionToDecoration());
    m_makeWallsAction->setEnabled(m_level.canConvertSelectionToWalls());
    m_makeSoftWallsAction->setEnabled(m_level.canConvertSelectionToSoftWalls());
    m_specialPropertiesAction->setEnabled(!m_level.selectedSpecialObjects().empty());
    m_shipAngleAction->setEnabled(m_level.shipRotation().has_value());

    // (Traced once the changes stop)
    if (m_showRicochetPathsAction->isChecked() && m_level.toJson() != m_tracedJson) {
        m_traceTimer->start();
    }
}

// ---------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------

bool MainWindow::loadFile(const QString& fileName)
{
    const QString path = QFileInfo(fileName).absoluteFilePath();
    Level level;
    try {
        level.load(path.toStdString());
    } catch (const std::exception& e) {
        Log::error("Failed to load {}: {}", path.toStdString(), e.what());
        QMessageBox::warning(
            this, "Open Level", QString("Could not open %1:\n%2").arg(path, e.what()));
        return false;
    }
    Log::info("Loaded {}", path.toStdString());
    // Keep the user's editing preferences
    level.setSnapMode(m_level.snapMode());
    level.setPolygonSides(m_level.polygonSides());
    level.changeMode(
        m_level.mode() == Mode::POLYGON_RADIUS ? Mode::POLYGON_CENTRE : m_level.mode());
    m_level = std::move(level);
    QSettings().setValue(LAST_DIRECTORY, QFileInfo(path).absolutePath());
    if (QFileInfo::exists(path)) { // else it's a new file, to be created on save
        addRecentFile(path);
    }
    m_canvas->viewport()->update();
    updateUi();
    return true;
}

bool MainWindow::maybeSave()
{
    if (!m_level.isDirty()) {
        return true;
    }
    const auto answer = QMessageBox::warning(
        this,
        "Unsaved Changes",
        "The level has unsaved changes. Do you want to save them?",
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
        QMessageBox::Save);
    switch (answer) {
        case QMessageBox::Save:
            return save();
        case QMessageBox::Discard:
            return true;
        default:
            return false;
    }
}

void MainWindow::newLevel()
{
    if (!maybeSave()) {
        return;
    }
    Level level;
    level.setSnapMode(m_level.snapMode());
    level.setPolygonSides(m_level.polygonSides());
    m_level = std::move(level);
}

void MainWindow::open()
{
    if (!maybeSave()) {
        return;
    }
    const QString fileName = QFileDialog::getOpenFileName(
        this,
        "Open Level",
        QSettings().value(LAST_DIRECTORY, QDir::homePath()).toString(),
        "Level files (*.lvl);;All files (*)");
    if (!fileName.isEmpty()) {
        loadFile(fileName);
    }
}

void MainWindow::openRecentFile(const QString& fileName)
{
    if (!maybeSave()) {
        return;
    }
    if (!QFileInfo::exists(fileName)) {
        QMessageBox::warning(this, "Open Recent", QString("%1 no longer exists.").arg(fileName));
        QStringList files = QSettings().value(RECENT_FILES).toStringList();
        files.removeAll(fileName);
        QSettings().setValue(RECENT_FILES, files);
        updateRecentFilesMenu();
        return;
    }
    loadFile(fileName);
}

bool MainWindow::loadMostRecentFile()
{
    const QStringList files = QSettings().value(RECENT_FILES).toStringList();
    if (files.isEmpty() || !QFileInfo::exists(files.first())) {
        return false;
    }
    return loadFile(files.first());
}

void MainWindow::addRecentFile(const QString& fileName)
{
    QSettings settings;
    QStringList files = settings.value(RECENT_FILES).toStringList();
    files.removeAll(fileName);
    files.prepend(fileName);
    while (files.size() > MAX_RECENT_FILES) {
        files.removeLast();
    }
    settings.setValue(RECENT_FILES, files);
    updateRecentFilesMenu();
}

void MainWindow::updateRecentFilesMenu()
{
    m_recentFilesMenu->clear();
    const QStringList files = QSettings().value(RECENT_FILES).toStringList();
    const QString home = QDir::homePath();
    for (const QString& file : files) {
        const QFileInfo info(file);
        // Show the name, then where it is, abbreviating the home directory
        QString dir = QDir::toNativeSeparators(info.absolutePath());
        if (dir.startsWith(home)) {
            dir = "~" + dir.mid(home.size());
        }
        QString text = QString("%1 \u2014 %2").arg(info.fileName(), dir);
        text.replace("&", "&&"); // else taken as a shortcut marker
        QAction* action = m_recentFilesMenu->addAction(text);
        action->setMenuRole(QAction::NoRole); // see createMenus()
        connect(action, &QAction::triggered, this, [this, file] {
            openRecentFile(file);
            updateUi();
        });
    }
    if (files.isEmpty()) {
        m_recentFilesMenu->addAction("No Recent Files")->setEnabled(false);
    }
    m_recentFilesMenu->addSeparator();
    QAction* clear = m_recentFilesMenu->addAction("Clear Menu");
    clear->setMenuRole(QAction::NoRole);
    clear->setEnabled(!files.isEmpty());
    connect(clear, &QAction::triggered, this, [this] {
        QSettings().remove(RECENT_FILES);
        updateRecentFilesMenu();
    });
}

bool MainWindow::save()
{
    if (m_level.fileName().empty()) {
        return saveAs();
    }
    return saveTo(QString::fromStdString(m_level.fileName()));
}

bool MainWindow::saveAs()
{
    QString dir = QSettings().value(LAST_DIRECTORY, QDir::homePath()).toString();
    if (!m_level.fileName().empty()) {
        dir = QString::fromStdString(m_level.fileName());
    }
    QString fileName = QFileDialog::getSaveFileName(this, "Save Level", dir, "Level files (*.lvl)");
    if (fileName.isEmpty()) {
        return false;
    }
    if (QFileInfo(fileName).suffix().isEmpty()) {
        fileName += ".lvl";
    }
    return saveTo(fileName);
}

bool MainWindow::saveTo(const QString& fileName)
{
    try {
        m_level.save(fileName.toStdString());
    } catch (const std::exception& e) {
        Log::error("Failed to save {}: {}", fileName.toStdString(), e.what());
        QMessageBox::warning(
            this, "Save Level", QString("Could not save %1:\n%2").arg(fileName, e.what()));
        return false;
    }
    Log::info("Saved {}", fileName.toStdString());
    addRecentFile(QFileInfo(fileName).absoluteFilePath());
    QSettings().setValue(LAST_DIRECTORY, QFileInfo(fileName).absolutePath());
    statusBar()->showMessage("Saved " + fileName, 3000);
    updateUi();
    return true;
}

void MainWindow::revert()
{
    const auto answer = QMessageBox::question(
        this,
        "Revert to Saved",
        "Discard all changes since the level was last saved?",
        QMessageBox::Discard | QMessageBox::Cancel,
        QMessageBox::Cancel);
    if (answer == QMessageBox::Discard) {
        loadFile(QString::fromStdString(m_level.fileName()));
    }
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    if (!maybeSave()) {
        event->ignore();
        return;
    }
    QSettings().setValue(WINDOW_GEOMETRY, saveGeometry());
    event->accept();
}

// ---------------------------------------------------------------------------
// Editing
// ---------------------------------------------------------------------------

void MainWindow::setMode(Mode mode)
{
    m_level.changeMode(mode);
}

void MainWindow::choosePolygon()
{
    bool ok = false;
    const int sides = QInputDialog::getInt(
        this, "Insert Polygon", "Number of sides:", m_level.polygonSides(), 3, 64, 1, &ok);
    if (ok) {
        m_level.setPolygonSides(sides);
        m_level.changeMode(Mode::POLYGON_CENTRE);
    }
}

void MainWindow::editTitle()
{
    bool ok = false;
    QString title = QInputDialog::getText(
        this,
        "Level Title",
        "Title:",
        QLineEdit::Normal,
        QString::fromStdString(m_level.description()),
        &ok);
    if (ok) {
        // '~' separates fields in the level file
        title.replace('~', '-');
        m_level.setDescription(title.toStdString());
    }
}

void MainWindow::editIntroduction()
{
    bool ok = false;
    const QString introduction = QInputDialog::getMultiLineText(
        this,
        "Level Introduction",
        "Shown before the level starts, instead of \"Get Ready\".\n"
        "Plain text, or HTML if it starts with a tag, e.g. <p>.",
        QString::fromStdString(m_level.introduction()),
        &ok);
    if (ok) {
        m_level.setIntroduction(introduction.trimmed().toStdString());
    }
}

void MainWindow::editShipAngle()
{
    const std::optional<unsigned> rotation = m_level.shipRotation();
    if (!rotation.has_value()) {
        return;
    }
    bool ok = false;
    const int degrees = QInputDialog::getInt(
        this,
        "Ship Start Angle",
        "Degrees anticlockwise (0 is pointing up):",
        static_cast<int>(*rotation),
        -359,
        359,
        1,
        &ok);
    if (ok) {
        m_level.setShipRotation(degrees);
    }
}

void MainWindow::editSpecialObject(SpecialField focusField)
{
    // Several objects can be edited at once: fields whose values differ
    // between them show that, and are left alone on each object unless changed
    const std::vector<SpecialObject> objects = m_level.selectedSpecialObjects();
    if (objects.empty()) {
        return;
    }
    std::vector<SpecialProperties> properties;
    std::ranges::transform(objects, std::back_inserter(properties), specialProperties);

    QDialog dialog(this);
    dialog.setWindowTitle(
        objects.size() == 1
            ? QString("Special Object Properties")
            : QString("Special Object Properties (%1 objects)").arg(objects.size()));
    auto* form = new QFormLayout(&dialog);

    std::vector<std::pair<double SpecialProperties::*, PropertySpinBox*>> spinBoxes;
    auto spinBox = [&](double SpecialProperties::*field, double min, double max, int decimals = 2) {
        auto* box = new PropertySpinBox(&dialog, min, max, decimals);
        std::vector<double> values;
        for (const auto& p : properties) {
            values.push_back(p.*field);
        }
        box->setValues(values);
        spinBoxes.emplace_back(field, box);
        return box;
    };
    std::vector<std::pair<bool SpecialProperties::*, QCheckBox*>> checkBoxes;
    auto checkBox = [&](bool SpecialProperties::*field, const QString& text) {
        auto* box = new QCheckBox(text, &dialog);
        const bool first = properties.front().*field;
        if (std::ranges::all_of(properties, [&](const auto& p) { return p.*field == first; })) {
            box->setChecked(first);
        } else {
            // Clicking it cycles through on and off, and back to leaving it alone
            box->setTristate(true);
            box->setCheckState(Qt::PartiallyChecked);
        }
        checkBoxes.emplace_back(field, box);
        return box;
    };

    auto* motion = new QComboBox(&dialog);
    motion->addItems(
        { "None", "Along a path", "Bouncing within a box", "Ricocheting off walls (e.g. a rock)" });
    const int firstMotion = properties.front().motion;
    const bool motionDiffers
        = std::ranges::any_of(properties, [&](const auto& p) { return p.motion != firstMotion; });
    if (motionDiffers) {
        motion->addItem("Differs (leave each as it is)");
    }
    form->addRow("Motion:", motion);

    // Path
    auto* speed = spinBox(&SpecialProperties::pathSpeed, 0, 1000);
    auto* endX = spinBox(&SpecialProperties::endX, -2000, 2000, 0);
    auto* endY = spinBox(&SpecialProperties::endY, -2000, 2000, 0);
    auto* loop
        = checkBox(&SpecialProperties::pathLoops, "Go round and round (rather than back and forth)");
    const auto pathRows = { static_cast<QWidget*>(speed),
                            static_cast<QWidget*>(endX),
                            static_cast<QWidget*>(endY),
                            static_cast<QWidget*>(loop) };
    form->addRow("Speed (per tick):", speed);
    form->addRow("Path end, across (grid square = 50):", endX);
    form->addRow("Path end, down:", endY);
    form->addRow("", loop);

    // Box
    auto* xSpeed = spinBox(&SpecialProperties::xSpeed, -1000, 1000);
    auto* xRange = spinBox(&SpecialProperties::xRange, 0, 2000);
    auto* ySpeed = spinBox(&SpecialProperties::ySpeed, -1000, 1000);
    auto* yRange = spinBox(&SpecialProperties::yRange, 0, 2000);
    const auto boxRows = { static_cast<QWidget*>(xSpeed),
                           static_cast<QWidget*>(xRange),
                           static_cast<QWidget*>(ySpeed),
                           static_cast<QWidget*>(yRange) };
    form->addRow("X speed (per tick):", xSpeed);
    form->addRow("X range, +/- (grid square = 50):", xRange);
    form->addRow("Y speed (per tick):", ySpeed);
    form->addRow("Y range, +/-:", yRange);

    // Ricochet
    auto* angle = spinBox(&SpecialProperties::ricochetAngle, -360, 360);
    auto* ricochetSpeed = spinBox(&SpecialProperties::ricochetSpeed, 0, 1000);
    auto* timeToLive = spinBox(&SpecialProperties::timeToLive, 0, 3600);
    timeToLive->setZeroText("For ever");
    // A reminder that the game only counts a ricochet's time to live down
    // while it's moving
    auto timeToLiveNote = [&] {
        auto* note = new QLabel("Only counts down while the ricochet is moving.", &dialog);
        note->setEnabled(false); // greyed out, to read as a note
        return note;
    };
    auto* timeToLiveNoteLabel = timeToLiveNote();
    const auto ricochetRows = { static_cast<QWidget*>(angle),
                                static_cast<QWidget*>(ricochetSpeed),
                                static_cast<QWidget*>(timeToLive),
                                static_cast<QWidget*>(timeToLiveNoteLabel) };
    form->addRow("Direction (degrees anticlockwise, 0 = up):", angle);
    form->addRow("Speed (per tick):", ricochetSpeed);
    form->addRow("Time to live (seconds):", timeToLive);
    form->addRow("", timeToLiveNoteLabel);

    // Ejecting ricochets (machinery), whatever its motion (except ricocheting)
    auto* ejects = checkBox(&SpecialProperties::ejects, "Ejects ricochets (machinery)");
    auto* ejectAngle = spinBox(&SpecialProperties::ejectAngle, -360, 360);
    auto* ejectSpeed = spinBox(&SpecialProperties::ejectSpeed, 0, 1000);
    auto* ejectPeriod = spinBox(&SpecialProperties::ejectPeriod, 0.01, 3600);
    auto* ejectTimeToLive = spinBox(&SpecialProperties::ejectTimeToLive, 0, 3600);
    ejectTimeToLive->setZeroText("For ever");
    auto* ejectTimeToLiveNote = timeToLiveNote();
    // A reminder that the game only lets a ricochet break breakables if it's
    // going at least as fast as the ship fires (amaze's
    // RICOCHET_BREAK_MIN_SPEED, just under its FIRE_SPEED of 2)
    auto* ejectSpeedNote = new QLabel(
        "Ricochets slower than 2 per tick don't break breakable walls.", &dialog);
    ejectSpeedNote->setEnabled(false); // greyed out, to read as a note
    const auto ejectRows = { static_cast<QWidget*>(ejectAngle),
                             static_cast<QWidget*>(ejectSpeed),
                             static_cast<QWidget*>(ejectSpeedNote),
                             static_cast<QWidget*>(ejectPeriod),
                             static_cast<QWidget*>(ejectTimeToLive),
                             static_cast<QWidget*>(ejectTimeToLiveNote) };
    form->addRow("", ejects);
    form->addRow("Ejects towards (degrees anticlockwise, 0 = up):", ejectAngle);
    form->addRow("Ejection speed (per tick):", ejectSpeed);
    form->addRow("", ejectSpeedNote);
    form->addRow("Seconds between ejections:", ejectPeriod);
    form->addRow("Ejected ricochets' time to live (seconds):", ejectTimeToLive);
    form->addRow("", ejectTimeToLiveNote);

    auto* spin = spinBox(&SpecialProperties::spin, -360, 360);
    auto* gravity = spinBox(&SpecialProperties::gravity, -1000, 1000);
    form->addRow("Spin (degrees per tick):", spin);
    form->addRow("Gravity (10 to 100 is good):", gravity);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    // While the motion differs, the motion's own fields are hidden (and so
    // left alone)
    auto showRows = [&](int index) {
        for (QWidget* w : pathRows) {
            form->setRowVisible(w, index == PATH);
        }
        for (QWidget* w : boxRows) {
            form->setRowVisible(w, index == BOX);
        }
        for (QWidget* w : ricochetRows) {
            form->setRowVisible(w, index == RICOCHET);
        }
        // A ricochet can't also eject ricochets
        form->setRowVisible(ejects, index != RICOCHET);
        for (QWidget* w : ejectRows) {
            form->setRowVisible(w, index != RICOCHET && ejects->checkState() != Qt::Unchecked);
        }
        dialog.adjustSize();
    };
    connect(motion, &QComboBox::currentIndexChanged, &dialog, showRows);
    connect(ejects, &QCheckBox::clicked, &dialog, [&] { showRows(motion->currentIndex()); });
    motion->setCurrentIndex(motionDiffers ? DIFFERING : firstMotion);
    showRows(motion->currentIndex());

    QWidget* focus = motion;
    switch (focusField) {
        case SpecialField::Motion:
            break;
        case SpecialField::YSpeed:
            if (motion->currentIndex() == RICOCHET) {
                focus = ricochetSpeed;
            } else if (motion->currentIndex() == PATH) {
                focus = speed;
            } else if (motion->currentIndex() != DIFFERING) {
                motion->setCurrentIndex(BOX);
                focus = ySpeed;
            }
            break;
        case SpecialField::Spin:
            focus = spin;
            break;
        case SpecialField::Gravity:
            focus = gravity;
            break;
    }
    focus->setFocus();
    if (auto* box = qobject_cast<QDoubleSpinBox*>(focus)) {
        box->selectAll();
    }

    if (dialog.exec() == QDialog::Accepted) {
        std::vector<SpecialObject> results;
        for (std::size_t i = 0; i < objects.size(); ++i) {
            SpecialProperties p = properties[i];
            if (motion->currentIndex() != DIFFERING) {
                p.motion = motion->currentIndex();
            }
            for (const auto& [field, box] : spinBoxes) {
                if (!box->isDiffering()) {
                    p.*field = box->propertyValue();
                }
            }
            for (const auto& [field, box] : checkBoxes) {
                if (box->checkState() != Qt::PartiallyChecked) {
                    p.*field = box->checkState() == Qt::Checked;
                }
            }
            results.push_back(withSpecialProperties(objects[i], p));
        }
        m_level.setSelectedSpecialObjectsMotion(results);
        m_canvas->viewport()->update();
    }
}

void MainWindow::setShowRicochetPaths(bool show)
{
    QSettings settings;
    if (show) {
        const QString amaze = settings.value(AMAZE_PATH).toString();
        if (amaze.isEmpty() || !RicochetTracer::isAmazeExecutable(amaze)) {
            if (!locateAmaze()) {
                m_showRicochetPathsAction->setChecked(false);
                return;
            }
        } else {
            m_tracer->setAmazePath(amaze);
        }
        m_traceLabel->show();
        m_tracedJson.clear();
        traceIfChanged();
    } else {
        m_traceTimer->stop();
        m_tracer->stop();
        m_tracedJson.clear();
        m_ricochetTrace.reset();
        m_canvas->setRicochetTrace(nullptr);
        m_traceLabel->hide();
    }
    settings.setValue(SHOW_RICOCHET_PATHS, show);
}

bool MainWindow::locateAmaze(const QString& why)
{
    if (!why.isEmpty()) {
        QMessageBox::warning(this, "Locate amaze", why + "\n\nPlease choose amaze, or amaze.app.");
    }
    QSettings settings;
    QString path = settings.value(AMAZE_PATH).toString();
    // Until they choose a program, or cancel
    while (true) {
        path = QFileDialog::getOpenFileName(
            this,
            "Locate amaze, to Trace Ricochets' Paths",
            path.isEmpty() ? QDir::homePath() : QFileInfo(path).absolutePath());
        if (path.isEmpty()) {
            return false;
        }
        if (RicochetTracer::isAmazeExecutable(path)) {
            break;
        }
        QMessageBox::warning(
            this, "Locate amaze", path + " isn't a program (choose amaze, or amaze.app)");
    }
    settings.setValue(AMAZE_PATH, path);
    m_tracer->setAmazePath(path);
    if (m_showRicochetPathsAction->isChecked()) {
        m_tracedJson.clear();
        traceIfChanged();
    }
    return true;
}

void MainWindow::traceIfChanged()
{
    if (!m_showRicochetPathsAction->isChecked()) {
        return;
    }
    std::string json = m_level.toJson();
    if (json == m_tracedJson) {
        return;
    }
    m_tracedJson = std::move(json);
    m_traceLabel->setText("Ricochet paths: tracing...");
    m_traceLabel->setToolTip({});
    m_tracer->trace(m_tracedJson, TRACE_SECONDS);
}

void MainWindow::traced(const RicochetTrace& trace)
{
    m_ricochetTrace = trace;
    m_canvas->setRicochetTrace(&*m_ricochetTrace);
    m_traceLabel->setText(QString("Ricochet paths: %1s").arg(TRACE_SECONDS));
    m_traceLabel->setToolTip(
        QString("Where the ricochets go in the first %1 seconds, as traced by amaze (without the "
                "ship). Dots are a second apart; crosses are where they implode, after how long.")
            .arg(TRACE_SECONDS));
}

void MainWindow::traceFailed(const QString& message, bool couldNotRun)
{
    // Rather than show paths which are out of date
    m_ricochetTrace.reset();
    m_canvas->setRicochetTrace(nullptr);
    m_traceLabel->setText("Ricochet paths: failed (see tooltip)");
    m_traceLabel->setToolTip(message);
    statusBar()->showMessage(message, 10000);
    if (!couldNotRun || m_relocatingAmaze) {
        return;
    }
    // amaze's path is probably wrong, so ask for it again. (Not from here, as
    // this may be called while the tracer is starting amaze, and locating it
    // traces again.)
    m_relocatingAmaze = true;
    QTimer::singleShot(0, this, [this, message] {
        if (m_showRicochetPathsAction->isChecked() && !locateAmaze(message)) {
            m_showRicochetPathsAction->setChecked(false);
            setShowRicochetPaths(false);
        }
        m_relocatingAmaze = false;
    });
}

void MainWindow::showHelp()
{
    QMessageBox::information(
        this,
        "Mouse and Keyboard",
        QString(
            "<p>Choose what to insert from the <b>Insert</b> menu, or <b>Edit &gt; "
            "Select</b> to select existing items. The status bar shows how to use the "
            "current mode.</p>"
            "<ul>"
            "<li><b>Mouse wheel / trackpad</b>: scroll (<b>Shift + wheel</b> scrolls "
            "sideways)</li>"
            "<li><b>%1 + wheel</b> or <b>pinch</b>: zoom</li>"
            "<li><b>Shift + move mouse</b>: scroll the view</li>"
            "<li><b>Right-click</b>: stop drawing the current line</li>"
            "<li><b>Esc</b>: return to <b>Select</b> (finishing anything being drawn)</li>"
            "<li><b>Right-click</b> (when not drawing): menu of things to do with the line or "
            "vertex clicked, and the selection</li>"
            "</ul>"
            "<p>When selecting (<b>Edit &gt; Select</b>):</p>"
            "<ul>"
            "<li><b>Click</b>: select an item; clicking a line selects all the lines "
            "connected to it</li>"
            "<li><b>%2-click</b>: select a single line</li>"
            "<li><b>%1-click</b>: add an item to (or remove it from) the selection</li>"
            "<li><b>Drag from empty space</b>: select everything inside the box "
            "(<b>%1</b> to add to the selection)</li>"
            "<li><b>Drag the selection</b>, or use the <b>arrow keys</b>: move it</li>"
            "<li><b>Drag the round handle</b> above the selection: rotate it (hold "
            "<b>Shift</b> for 15&deg; steps)</li>"
            "<li><b>Drag a square handle</b> at the end of a selected line: move that "
            "vertex, and the ends of all the lines meeting there (snapping as when "
            "drawing)</li>"
            "<li>To reshape a closed shape, right-click a line and choose <b>Split Line "
            "Here</b> to add a vertex, then drag it; <b>Join Lines Here</b> on a vertex "
            "removes it</li>"
            "<li>To make a special object follow a path, select it, right-click where it "
            "should go and choose <b>Move Here and Back</b>. Drag the diamond handle to "
            "change where the path ends; right-click elsewhere to add points to it, or on a "
            "diamond to remove it. <b>Special Object Properties</b> sets its speed, and can "
            "make it go round a loop.</li>"
            "<li><b>Double-click</b> a special object: edit its properties. To edit "
            "several at once, select them and choose <b>Special Object Properties</b>; "
            "fields which differ between them show <b>Differs</b>, and are only changed "
            "if you change them</li>"
            "<li><b>Esc</b>: clear the selection</li>"
            "</ul>"
            "<p><b>View &gt; Show Ricochet Paths</b> (<b>P</b>) shows where ricochets go in the "
            "first minute of play, as amaze traces them (without the ship): dots are a second "
            "apart, and a cross is where one implodes, labelled with how long it took (orange "
            "where it breaks a breakable or destroys an ejector). Select a ricochet or ejector "
            "to make its paths stand out.</p>"
            "<p>Other keyboard shortcuts are shown in the menus.</p>")
            .arg(CMD, ALT));
}

} // namespace mgo
