#include "ricochettrace.h"

#include <QColor>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPolygonF>
#include <QTransform>

#include <stdexcept>
#include <string>

namespace mgo {

namespace {

// Paths are drawn in the ricochets' colour (as Level draws them); where a
// ricochet broke or destroyed something, and what it broke, stands out
const QColor PATH_COLOUR { 200, 170, 120 };
const QColor STRUCK_COLOUR { 255, 110, 60 };
// Opacity of paths which stand out (all of them, if nothing's selected) and
// of the others; ejected ricochets' paths, being many, are fainter
constexpr int EMPHASISED_ALPHA = 220;
constexpr int OTHER_ALPHA = 60;
constexpr double EJECTED_ALPHA_FACTOR = 0.5;
// Sizes, in pixels
constexpr double PATH_WIDTH = 1.5;
constexpr double EJECTED_PATH_WIDTH = 1.0;
constexpr double SECOND_DOT_RADIUS = 2.0;
constexpr double END_CROSS_SIZE = 5.0;
constexpr double EJECTED_END_CROSS_SIZE = 3.0;
constexpr double STRUCK_BREAKABLE_WIDTH = 4.0;

std::optional<std::size_t> optionalIndex(const QJsonObject& object, const char* key)
{
    if (!object.contains(key)) {
        return std::nullopt;
    }
    const int value = object[key].toInt(-1);
    if (value < 0) {
        throw std::runtime_error(std::string("Bad ") + key + " in ricochet trace");
    }
    return static_cast<std::size_t>(value);
}

TracedRicochet::End parseEnd(const QString& end)
{
    if (end == "running") {
        return TracedRicochet::End::Running;
    }
    if (end == "timeToLive") {
        return TracedRicochet::End::TimeToLive;
    }
    if (end == "breakable") {
        return TracedRicochet::End::Breakable;
    }
    if (end == "ejector") {
        return TracedRicochet::End::Ejector;
    }
    return TracedRicochet::End::Other;
}

void drawCross(QPainter& painter, QPointF centre, double size)
{
    painter.drawLine(centre + QPointF(-size, -size), centre + QPointF(size, size));
    painter.drawLine(centre + QPointF(-size, size), centre + QPointF(size, -size));
}

} // namespace

double TracedRicochet::seconds(int ticksPerSecond) const
{
    if (points.empty() || ticksPerSecond <= 0) {
        return 0.0;
    }
    return static_cast<double>(points.size() - 1) / ticksPerSecond;
}

RicochetTrace parseRicochetTrace(const QByteArray& json)
{
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(json, &error);
    if (document.isNull() || !document.isObject()) {
        throw std::runtime_error(
            "The ricochet trace isn't valid JSON: " + error.errorString().toStdString());
    }
    const QJsonObject root = document.object();
    if (root["traceVersion"].toInt() != 1) {
        throw std::runtime_error("The ricochet trace is in a format this version doesn't know");
    }
    RicochetTrace trace;
    trace.ticksPerSecond = root["ticksPerSecond"].toInt(trace.ticksPerSecond);
    trace.ticks = root["ticks"].toInt();
    for (const QJsonValue& value : root["ricochets"].toArray()) {
        const QJsonObject object = value.toObject();
        TracedRicochet ricochet;
        ricochet.specialObject = optionalIndex(object, "specialObject");
        ricochet.ejector = optionalIndex(object, "ejector");
        ricochet.startTick = object["startTick"].toInt();
        for (const QJsonValue& point : object["points"].toArray()) {
            const QJsonArray xy = point.toArray();
            ricochet.points.emplace_back(xy[0].toDouble(), xy[1].toDouble());
        }
        ricochet.end = parseEnd(object["end"].toString());
        ricochet.struck = optionalIndex(object, "struck");
        trace.ricochets.push_back(std::move(ricochet));
    }
    return trace;
}

void drawRicochetTrace(
    QPainter& painter,
    const RicochetTrace& trace,
    const QTransform& toViewport,
    const std::set<std::size_t>& selectedSpecialObjects,
    const std::vector<std::vector<QLineF>>& breakables)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    auto isSelected = [&](std::optional<std::size_t> index) {
        return index.has_value() && selectedSpecialObjects.contains(*index);
    };

    // The breakables broken, underneath the paths
    std::set<std::size_t> broken;
    for (const auto& ricochet : trace.ricochets) {
        if (ricochet.end == TracedRicochet::End::Breakable && ricochet.struck) {
            broken.insert(*ricochet.struck);
        }
    }
    QColor brokenColour = STRUCK_COLOUR;
    brokenColour.setAlpha(110);
    painter.setPen(QPen(brokenColour, STRUCK_BREAKABLE_WIDTH, Qt::SolidLine, Qt::RoundCap));
    for (std::size_t index : broken) {
        if (index < breakables.size()) {
            for (const QLineF& line : breakables[index]) {
                painter.drawLine(toViewport.map(line));
            }
        }
    }

    for (const auto& ricochet : trace.ricochets) {
        if (ricochet.points.empty()) {
            continue;
        }
        const bool ejected = !ricochet.specialObject.has_value();
        const bool emphasised = selectedSpecialObjects.empty()
            || isSelected(ricochet.specialObject) || isSelected(ricochet.ejector);
        double alpha = emphasised ? EMPHASISED_ALPHA : OTHER_ALPHA;
        if (ejected) {
            alpha *= EJECTED_ALPHA_FACTOR;
        }
        QColor colour = PATH_COLOUR;
        colour.setAlpha(static_cast<int>(alpha));

        // The path, leaving out where it stays put (e.g. a stationary one)
        QPolygonF path;
        for (const QPointF& point : ricochet.points) {
            const QPointF p = toViewport.map(point);
            if (path.isEmpty() || path.back() != p) {
                path.append(p);
            }
        }
        painter.setPen(QPen(colour, ejected ? EJECTED_PATH_WIDTH : PATH_WIDTH));
        painter.setBrush(Qt::NoBrush);
        if (path.size() > 1) {
            painter.drawPolyline(path);
        }

        // A dot each second
        if (!ejected && emphasised) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(colour);
            for (std::size_t i = trace.ticksPerSecond; i < ricochet.points.size();
                 i += trace.ticksPerSecond) {
                painter.drawEllipse(
                    toViewport.map(ricochet.points[i]), SECOND_DOT_RADIUS, SECOND_DOT_RADIUS);
            }
        }

        // Where it ended, and after how long
        if (ricochet.end == TracedRicochet::End::Running) {
            continue;
        }
        const bool struck = ricochet.end == TracedRicochet::End::Breakable
            || ricochet.end == TracedRicochet::End::Ejector;
        QColor endColour = struck ? STRUCK_COLOUR : PATH_COLOUR;
        endColour.setAlpha(colour.alpha());
        const QPointF end = toViewport.map(ricochet.points.back());
        painter.setPen(QPen(endColour, ejected ? EJECTED_PATH_WIDTH : 2.0));
        drawCross(painter, end, ejected ? EJECTED_END_CROSS_SIZE : END_CROSS_SIZE);
        if (!ejected && emphasised) {
            QString text = QString::number(ricochet.seconds(trace.ticksPerSecond), 'f', 2) + "s";
            if (ricochet.end == TracedRicochet::End::Breakable) {
                text += ", breaks";
            } else if (ricochet.end == TracedRicochet::End::Ejector) {
                text += ", hits ejector";
            }
            painter.drawText(end + QPointF(END_CROSS_SIZE + 3, -END_CROSS_SIZE - 2), text);
        }
    }
    painter.restore();
}

} // namespace mgo
