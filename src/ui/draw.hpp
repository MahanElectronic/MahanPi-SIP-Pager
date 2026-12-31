#pragma once
// The drawing kit of the pager's 480 x 272 screen: the two themes of the
// network audio panel's LCD (IoTCPlusPlus lcd_menu_view.hpp, the same colours,
// line icons and ornaments), a canvas that mirrors every rectangle for
// Persian, and the pieces every view uses (background, header, cards, key
// caps). Header-only, QtGui only: the board's static Qt 5.15.16 and the PC's
// Qt draw the same pixels.
//
// Classic (the default): lapis blue with gold and turquoise, square-cut
// panels, gold rules, an eight-point star badge and a double gold frame.
// Modern: dark navy with a cyan-indigo accent and rounded cards.
#include <QColor>
#include <QFont>
#include <QFontMetricsF>
#include <QImage>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QRadialGradient>
#include <QString>
#include <QVector>
#include <QtMath>
#include <algorithm>
#include <cmath>
#include <string>

namespace ui {
constexpr qreal kWidth = 480, kHeight = 272;
constexpr qreal kHeaderHeight = 40;

enum class Style { Classic, Modern };
inline Style& styleSlot() { static Style value = Style::Classic; return value; }
inline void setStyle(Style value) { styleSlot() = value; }
inline bool classic() { return styleSlot() == Style::Classic; }

struct Fonts { QFont regular, bold; };

namespace color {
inline QColor rgb(unsigned value, int alpha = 255) {
    return QColor((value >> 16) & 0xff, (value >> 8) & 0xff, value & 0xff, alpha);
}
inline QColor pick(unsigned modern, unsigned classicValue, int alpha = 255) {
    return rgb(classic() ? classicValue : modern, alpha);
}
inline QColor backgroundTop() { return pick(0x0a1324, 0x10233f); }
inline QColor backgroundBottom() { return pick(0x0f1d33, 0x0a1629); }
inline QColor header() { return pick(0x112038, 0x0c1a31); }
inline QColor card() { return pick(0x13223b, 0x132a4b); }
inline QColor cardBorder() { return classic() ? rgb(0xc9a24a, 85) : rgb(0x1d3150); }
inline QColor text() { return pick(0xe3eaf4, 0xf4ead2); }
inline QColor dim() { return pick(0x8fa3bd, 0xbcae8c); }
inline QColor faint() { return pick(0x5b6f8c, 0x86795c); }
inline QColor accent() { return pick(0x38bdf8, 0xd9b45a); }
inline QColor accentDeep() { return pick(0x6366f1, 0xa8792b); }
inline QColor iconIdle() { return pick(0x7dd3fc, 0xe3c47c); }
inline QColor chip() { return pick(0x1d2e4c, 0x1b335a); }
inline QColor key() { return pick(0x22334f, 0x172d50); }
inline QColor keyBorder() { return pick(0x3a5072, 0x7a6431); }
inline QColor success() { return pick(0x34d399, 0x56cfa6); }
inline QColor warning() { return pick(0xfbbf24, 0xf2a65a); }
inline QColor error() { return pick(0xf87171, 0xe2725b); }
inline QColor title() { return pick(0xffffff, 0xeccb7a); }
inline QColor onAccent() { return pick(0xffffff, 0x1d1405); }
inline QColor gold(int alpha = 255) { return rgb(0xd4ae55, alpha); }
inline QColor turquoise() { return rgb(0x5fd6c8); }
inline QColor selectedStart() { return pick(0x0ea5e9, 0xf0d58c); }
inline QColor selectedEnd() { return pick(0x4f46e5, 0xbe913c); }
inline QColor dialogCard() { return pick(0x15243e, 0x112645); }
inline QColor dialogBorder() { return classic() ? gold(200) : rgb(0x2c4467); }
inline QColor body() { return pick(0xc9d5e4, 0xe8dcc0); }
}

inline qreal radius(qreal modern) { return classic() ? std::min<qreal>(modern, 3.5) : modern; }
inline QString qs(const std::string& value) { return QString::fromUtf8(value.c_str(), static_cast<int>(value.size())); }
inline QFont sized(const QFont& base, qreal pixels) { QFont font(base); font.setPixelSize(qRound(pixels)); return font; }

// Every rectangle is laid out left to right and mirrored for Persian.
struct Canvas {
    QPainter& p;
    const Fonts& fonts;
    bool rtl;
    QRectF at(qreal x, qreal y, qreal w, qreal h) const {
        return rtl ? QRectF(kWidth - x - w, y, w, h) : QRectF(x, y, w, h);
    }
    QRectF at(const QRectF& r) const { return at(r.x(), r.y(), r.width(), r.height()); }
    QPointF at(const QPointF& point) const { return rtl ? QPointF(kWidth - point.x(), point.y()) : point; }
    // Text from the language's start edge (Start), its end edge (End) or centred.
    enum class Align { Start, End, Center };
    void text(const QRectF& r, const QString& value, const QFont& font, const QColor& colour,
              Align align = Align::Start, Qt::TextElideMode elide = Qt::ElideRight, bool ltrText = false) const {
        const QFontMetricsF metrics(font);
        const QString shown = metrics.elidedText(value, elide, r.width());
        int flags = Qt::AlignVCenter | Qt::AlignAbsolute | Qt::TextSingleLine;
        const bool right = (align == Align::Start) == rtl;
        flags |= align == Align::Center ? Qt::AlignHCenter : right ? Qt::AlignRight : Qt::AlignLeft;
        p.save();
        p.setFont(font);
        p.setPen(colour);
        p.setLayoutDirection(ltrText || !rtl ? Qt::LeftToRight : Qt::RightToLeft);
        p.drawText(r, flags, QChar(ltrText || !rtl ? 0x200E : 0x200F) + shown);
        p.restore();
    }
    // Wrapped text at the start edge, centred up and down, shrunk one pixel at
    // a time until it fits; at `smallest`, cut with "…" (never silently).
    // Returns true when the text had to be cut.
    bool fit(const QRectF& r, const QString& value, const QFont& font, const QColor& colour, qreal smallest = 10) const {
        QFont used(font);
        const int flags = Qt::AlignVCenter | Qt::AlignAbsolute | Qt::TextWordWrap | (rtl ? Qt::AlignRight : Qt::AlignLeft);
        const auto fits = [&](const QString& text) {
            const QRectF needed = QFontMetricsF(used).boundingRect(QRectF(r.x(), r.y(), r.width(), 10000), flags, text);
            return needed.height() <= r.height() + 0.5 && needed.width() <= r.width() + 0.5;
        };
        QString shown = QChar(rtl ? 0x200F : 0x200E) + value;
        bool ok = false;
        for (qreal size = font.pixelSize(); size >= smallest && !ok; size -= 1) {
            used.setPixelSize(qRound(size));
            ok = fits(shown);
        }
        if (!ok) {
            used.setPixelSize(qRound(smallest));
            QString cut = value;
            while (!cut.isEmpty() && !fits(QChar(rtl ? 0x200F : 0x200E) + cut + QChar(0x2026))) cut.chop(1);
            shown = QChar(rtl ? 0x200F : 0x200E) + cut.trimmed() + QChar(0x2026);
        }
        p.save();
        p.setFont(used);
        p.setPen(colour);
        p.setLayoutDirection(rtl ? Qt::RightToLeft : Qt::LeftToRight);
        p.setClipRect(r);
        p.drawText(r, flags, shown);
        p.restore();
        return !ok;
    }
    // True when fit() would show all of the text (at `smallest` or larger).
    static bool fits(const QRectF& r, const QString& value, QFont font, qreal smallest = 10) {
        const int flags = Qt::AlignVCenter | Qt::AlignAbsolute | Qt::TextWordWrap | Qt::AlignLeft;
        for (qreal size = font.pixelSize(); size >= smallest; size -= 1) {
            font.setPixelSize(qRound(size));
            const QRectF needed = QFontMetricsF(font).boundingRect(QRectF(r.x(), r.y(), r.width(), 10000), flags, value);
            if (needed.height() <= r.height() + 0.5 && needed.width() <= r.width() + 0.5) return true;
        }
        return false;
    }
    // True when the text fits on one line of r's width.
    static bool oneLine(const QRectF& r, const QString& value, const QFont& font) {
        return QFontMetricsF(font).horizontalAdvance(value) <= r.width();
    }
    // Wrapped text, centred, shrunk one pixel at a time until it fits.
    void paragraph(const QRectF& r, const QString& value, const QFont& font, const QColor& colour, qreal smallest = 11) const {
        QFont used(font);
        const QString marked = QChar(rtl ? 0x200F : 0x200E) + QString(value).replace("\n", QString("\n") + QChar(rtl ? 0x200F : 0x200E));
        const int flags = Qt::AlignCenter | Qt::AlignAbsolute | Qt::TextWordWrap;
        for (qreal size = font.pixelSize(); size >= smallest; size -= 1) {
            used.setPixelSize(qRound(size));
            const QRectF needed = QFontMetricsF(used).boundingRect(r, flags, marked);
            if (needed.height() <= r.height() && needed.width() <= r.width() + 0.5) break;
        }
        p.save();
        p.setFont(used);
        p.setPen(colour);
        p.setLayoutDirection(rtl ? Qt::RightToLeft : Qt::LeftToRight);
        p.setClipRect(r);
        p.drawText(r, flags, marked);
        p.restore();
    }
};

// ---------------------------------------------------------------------------
// Line icons on a 24 x 24 grid (2 px strokes, round ends), drawn into `box`.
// Arrows that point back are mirrored for right-to-left languages.
inline void icon(QPainter& p, const QString& name, const QRectF& box, const QColor& colour, bool rtl) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(box.topLeft());
    p.scale(box.width() / 24.0, box.height() / 24.0);
    if (rtl && (name == "back" || name == "chevron" || name == "undo" || name == "exit")) { p.translate(24, 0); p.scale(-1, 1); }
    const QPen pen(colour, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    const auto fill = [&](const QPainterPath& path) { p.save(); p.setPen(Qt::NoPen); p.setBrush(colour); p.drawPath(path); p.restore(); };
    const auto dot = [&](qreal x, qreal y, qreal r) { QPainterPath path; path.addEllipse(QPointF(x, y), r, r); fill(path); };
    const auto poly = [&](std::initializer_list<QPointF> points) { p.drawPolyline(QPolygonF(QVector<QPointF>(points))); };
    const auto shape = [&](std::initializer_list<QPointF> points) {
        QPainterPath path; const QVector<QPointF> v(points); path.addPolygon(QPolygonF(v)); path.closeSubpath(); fill(path);
    };
    // An arrowhead at angle `degrees` of the circle (centre, radius), pointing
    // the way an arc drawn counter-clockwise goes.
    const auto arrowOnArc = [&](QPointF centre, qreal radius, qreal degrees) {
        const qreal a = qDegreesToRadians(degrees);
        const QPointF at(centre.x() + radius * std::cos(a), centre.y() - radius * std::sin(a));
        const QPointF along(-std::sin(a), -std::cos(a)), across(std::cos(a), -std::sin(a));
        shape({at + along * 3.6, at - along * 0.8 + across * 3.0, at - along * 0.8 - across * 3.0});
    };
    if (name == "globe") {
        p.drawEllipse(QPointF(12, 12), 9, 9);
        p.drawLine(QPointF(3, 12), QPointF(21, 12));
        p.drawEllipse(QPointF(12, 12), 4, 9);
    } else if (name == "moon") {
        QPainterPath outer, inner;
        outer.addEllipse(QPointF(11, 12.5), 8.5, 8.5);
        inner.addEllipse(QPointF(15.8, 8.8), 7.2, 7.2);
        fill(outer.subtracted(inner));
        dot(18.6, 15.2, 1.5);
    } else if (name == "network") {
        p.drawRoundedRect(QRectF(9, 2.5, 6, 5.5), 1.2, 1.2);
        p.drawRoundedRect(QRectF(2.5, 16, 6, 5.5), 1.2, 1.2);
        p.drawRoundedRect(QRectF(15.5, 16, 6, 5.5), 1.2, 1.2);
        p.drawLine(QPointF(12, 8), QPointF(12, 12));
        poly({{5.5, 16}, {5.5, 12}, {18.5, 12}, {18.5, 16}});
    } else if (name == "speaker") {
        shape({{3.5, 9.3}, {7.5, 9.3}, {12, 5.3}, {12, 18.7}, {7.5, 14.7}, {3.5, 14.7}});
        p.drawArc(QRectF(10.5, 8.5, 7, 7), -55 * 16, 110 * 16);
        p.drawArc(QRectF(8.5, 5, 13, 14), -55 * 16, 110 * 16);
    } else if (name == "usb") {
        p.drawLine(QPointF(12, 5.5), QPointF(12, 18.5));
        shape({{12, 1.8}, {9.2, 6.2}, {14.8, 6.2}});
        dot(12, 20, 2.3);
        poly({{12, 14.5}, {7, 11.5}, {7, 9}});
        dot(7, 8, 1.9);
        poly({{12, 16.5}, {17, 13.5}, {17, 11}});
        QPainterPath square; square.addRect(QRectF(15.2, 7.6, 3.6, 3.6)); fill(square);
    } else if (name == "power") {
        p.drawArc(QRectF(4, 5, 16, 16), 125 * 16, 290 * 16);
        p.drawLine(QPointF(12, 3), QPointF(12, 11.5));
    } else if (name == "folder") {
        QPainterPath path;
        path.moveTo(3, 6.5); path.lineTo(9.2, 6.5); path.lineTo(11.2, 8.8); path.lineTo(21, 8.8);
        path.lineTo(21, 18.8); path.lineTo(3, 18.8); path.closeSubpath();
        p.drawPath(path);
    } else if (name == "music") {
        p.drawLine(QPointF(9, 17), QPointF(9, 6.5));
        p.drawLine(QPointF(19, 15), QPointF(19, 4.5));
        p.save(); p.setPen(QPen(colour, 3.2, Qt::SolidLine, Qt::RoundCap)); p.drawLine(QPointF(9, 6), QPointF(19, 4)); p.restore();
        QPainterPath heads;
        heads.addEllipse(QPointF(6.6, 17.2), 2.7, 2.2);
        heads.addEllipse(QPointF(16.6, 15.2), 2.7, 2.2);
        fill(heads);
    } else if (name == "back") {
        p.drawLine(QPointF(20, 12), QPointF(5, 12));
        poly({{11, 6}, {5, 12}, {11, 18}});
    } else if (name == "chevron") {
        poly({{9, 5.5}, {15.5, 12}, {9, 18.5}});
    } else if (name == "check") {
        poly({{4.5, 12.5}, {9.5, 17.5}, {19.5, 6.5}});
    } else if (name == "play") {
        shape({{7.5, 4.5}, {19.5, 12}, {7.5, 19.5}});
    } else if (name == "stop") {
        QPainterPath path; path.addRoundedRect(QRectF(6, 6, 12, 12), 2.5, 2.5); fill(path);
    } else if (name == "toggle_on" || name == "toggle_off") {
        p.drawRoundedRect(QRectF(2, 6.5, 20, 11), 5.5, 5.5);
        if (name == "toggle_on") dot(16.5, 12, 3.3);
        else p.drawEllipse(QPointF(7.5, 12), 3, 3);
    } else if (name == "info") {
        p.drawEllipse(QPointF(12, 12), 9, 9);
        p.drawLine(QPointF(12, 11), QPointF(12, 16.5));
        dot(12, 7.6, 1.35);
    } else if (name == "pin") {
        QPainterPath path;
        path.moveTo(12, 21.5);
        path.cubicTo(12, 21.5, 5, 14.6, 5, 9.8);
        path.arcTo(QRectF(5, 2.8, 14, 14), 180, -180);
        path.cubicTo(19, 14.6, 12, 21.5, 12, 21.5);
        p.drawPath(path);
        p.drawEllipse(QPointF(12, 9.8), 2.5, 2.5);
    } else if (name == "sliders") {
        for (qreal y : {6.5, 12.0, 17.5}) p.drawLine(QPointF(3.5, y), QPointF(20.5, y));
        dot(9, 6.5, 2.7); dot(15.5, 12, 2.7); dot(7.5, 17.5, 2.7);
    } else if (name == "bell") {
        QPainterPath path;
        path.moveTo(6.6, 17.2); path.cubicTo(6.6, 8.6, 8, 5.3, 12, 5.3); path.cubicTo(16, 5.3, 17.4, 8.6, 17.4, 17.2);
        p.drawPath(path);
        p.drawLine(QPointF(4.5, 17.2), QPointF(19.5, 17.2));
        p.drawLine(QPointF(12, 3), QPointF(12, 5.3));
        p.drawArc(QRectF(9.8, 17.8, 4.4, 3.6), 180 * 16, 180 * 16);
    } else if (name == "clock") {
        p.drawEllipse(QPointF(12, 12), 9, 9);
        poly({{12, 6.8}, {12, 12}, {15.6, 14.2}});
    } else if (name == "list") {
        for (qreal y : {6.5, 12.0, 17.5}) { dot(4.8, y, 1.5); p.drawLine(QPointF(9, y), QPointF(20.5, y)); }
    } else if (name == "edit") {
        QPainterPath path;
        path.moveTo(4, 20); path.lineTo(4.8, 15.6); path.lineTo(15.2, 5.2); path.lineTo(18.8, 8.8);
        path.lineTo(8.4, 19.2); path.closeSubpath();
        p.drawPath(path);
        p.drawLine(QPointF(13, 7.4), QPointF(16.6, 11));
    } else if (name == "refresh") {
        p.drawArc(QRectF(4.5, 4.5, 15, 15), 70 * 16, 280 * 16);
        arrowOnArc(QPointF(12, 12), 7.5, 350);
    } else if (name == "eject") {
        shape({{12, 4}, {20.5, 13}, {3.5, 13}});
        QPainterPath bar; bar.addRoundedRect(QRectF(3.5, 16, 17, 3.4), 1.2, 1.2); fill(bar);
    } else if (name == "download") {
        p.drawLine(QPointF(12, 3.5), QPointF(12, 14.5));
        poly({{7, 9.5}, {12, 14.5}, {17, 9.5}});
        poly({{4, 15}, {4, 20}, {20, 20}, {20, 15}});
    } else if (name == "progress") {
        p.drawRoundedRect(QRectF(2.5, 8, 19, 8), 4, 4);
        QPainterPath part; part.addRoundedRect(QRectF(4.5, 10, 9.5, 4), 2, 2); fill(part);
    } else if (name == "cancel") {
        p.drawEllipse(QPointF(12, 12), 9, 9);
        p.drawLine(QPointF(9, 9), QPointF(15, 15));
        p.drawLine(QPointF(15, 9), QPointF(9, 15));
    } else if (name == "warning") {
        QPainterPath path;
        path.moveTo(12, 3.5); path.lineTo(21.5, 20); path.lineTo(2.5, 20); path.closeSubpath();
        p.drawPath(path);
        p.drawLine(QPointF(12, 9.5), QPointF(12, 14));
        dot(12, 17, 1.3);
    } else if (name == "undo") {
        poly({{9, 5}, {4, 10}, {9, 15}});
        QPainterPath path;
        path.moveTo(4, 10); path.lineTo(14.5, 10);
        path.cubicTo(18, 10, 20.5, 12.5, 20.5, 15.2); path.cubicTo(20.5, 18, 18, 20, 15, 20); path.lineTo(11, 20);
        p.drawPath(path);
    } else if (name == "question") {
        p.drawEllipse(QPointF(12, 12), 9, 9);
        QPainterPath path;
        path.moveTo(9.4, 9.6); path.cubicTo(9.4, 6.6, 14.6, 6.6, 14.6, 9.6); path.cubicTo(14.6, 11.7, 12, 11.9, 12, 14.2);
        p.drawPath(path);
        dot(12, 17.2, 1.3);
    } else if (name == "gear") {
        for (int i = 0; i < 8; ++i) {
            p.save();
            p.translate(12, 12); p.rotate(45 * i);
            QPainterPath tooth; tooth.addRoundedRect(QRectF(-1.9, -10.2, 3.8, 4.4), 1, 1); fill(tooth);
            p.restore();
        }
        p.drawEllipse(QPointF(12, 12), 6.4, 6.4);
        p.drawEllipse(QPointF(12, 12), 2.4, 2.4);
    } else if (name == "pause") {
        QPainterPath bars;
        bars.addRoundedRect(QRectF(6.5, 5, 4, 14), 1.2, 1.2);
        bars.addRoundedRect(QRectF(13.5, 5, 4, 14), 1.2, 1.2);
        fill(bars);
    } else if (name == "mosque") {
        // A dome with a crescent finial on a base, and a minaret at each side.
        QPainterPath dome;
        dome.moveTo(6.5, 15); dome.cubicTo(6.5, 10.2, 9.5, 8.4, 12, 6.8); dome.cubicTo(14.5, 8.4, 17.5, 10.2, 17.5, 15);
        dome.closeSubpath();
        fill(dome);
        p.drawLine(QPointF(12, 6.8), QPointF(12, 4.6));
        QPainterPath crescent, bite;
        crescent.addEllipse(QPointF(12, 2.9), 1.9, 1.9);
        bite.addEllipse(QPointF(12.9, 2.4), 1.6, 1.6);
        fill(crescent.subtracted(bite));
        QPainterPath base; base.addRect(QRectF(5.5, 15, 13, 5.5)); fill(base);
        for (qreal x : {2.6, 21.4}) {
            p.drawLine(QPointF(x, 20.5), QPointF(x, 8.5));
            QPainterPath cap; cap.moveTo(x - 1.4, 8.8); cap.lineTo(x, 5.6); cap.lineTo(x + 1.4, 8.8); cap.closeSubpath(); fill(cap);
        }
    } else if (name == "ethernet") {
        // A network socket: the jack's outline and its pins.
        QPainterPath jack;
        jack.moveTo(3, 7); jack.lineTo(21, 7); jack.lineTo(21, 17); jack.lineTo(16, 17); jack.lineTo(16, 20);
        jack.lineTo(8, 20); jack.lineTo(8, 17); jack.lineTo(3, 17); jack.closeSubpath();
        p.drawPath(jack);
        for (qreal x : {7.5, 10.5, 13.5, 16.5}) p.drawLine(QPointF(x, 10.5), QPointF(x, 13.2));
    } else if (name == "wifi") {
        p.drawArc(QRectF(2.5, 4.5, 19, 19), 45 * 16, 90 * 16);
        p.drawArc(QRectF(6.2, 8.2, 11.6, 11.6), 45 * 16, 90 * 16);
        dot(12, 18.6, 2.1);
    } else if (name == "satellite") {
        p.save();
        p.translate(12, 12); p.rotate(-45);
        p.drawRect(QRectF(-2.6, -3.2, 5.2, 6.4));
        QPainterPath panels;
        panels.addRect(QRectF(-10.5, -2.6, 6.2, 5.2));
        panels.addRect(QRectF(4.3, -2.6, 6.2, 5.2));
        fill(panels);
        p.drawLine(QPointF(-4.3, 0), QPointF(-2.6, 0));
        p.drawLine(QPointF(2.6, 0), QPointF(4.3, 0));
        p.restore();
        p.drawArc(QRectF(13.5, 13.5, 8, 8), 270 * 16, 90 * 16);
    } else if (name == "phone") {
        QPainterPath handset;
        handset.moveTo(6.2, 3.5); handset.lineTo(9.3, 3.5); handset.lineTo(10.6, 8.2); handset.lineTo(8.6, 10);
        handset.cubicTo(9.8, 12.6, 11.4, 14.2, 14, 15.4); handset.lineTo(15.8, 13.4); handset.lineTo(20.5, 14.7);
        handset.lineTo(20.5, 17.8); handset.cubicTo(20.5, 19.5, 19.2, 20.5, 17.6, 20.5);
        handset.cubicTo(10.4, 20.5, 3.5, 13.6, 3.5, 6.4); handset.cubicTo(3.5, 4.8, 4.5, 3.5, 6.2, 3.5);
        fill(handset);
    } else if (name == "sunrise" || name == "sunset") {
        // Half a sun on the horizon, with its rays and an arrow up or down.
        p.drawArc(QRectF(6, 11, 12, 12), 0, 180 * 16);
        p.drawLine(QPointF(2.5, 17.5), QPointF(21.5, 17.5));
        p.drawLine(QPointF(3.6, 12.5), QPointF(5.4, 13.6));
        p.drawLine(QPointF(20.4, 12.5), QPointF(18.6, 13.6));
        p.drawLine(QPointF(12, 20), QPointF(12, 21.5));
        if (name == "sunrise") { p.drawLine(QPointF(12, 9.5), QPointF(12, 2.5)); poly({{9, 5.5}, {12, 2.5}, {15, 5.5}}); }
        else { p.drawLine(QPointF(12, 2.5), QPointF(12, 9.5)); poly({{9, 6.5}, {12, 9.5}, {15, 6.5}}); }
    } else if (name == "sun") {
        p.drawEllipse(QPointF(12, 12), 4.3, 4.3);
        for (int i = 0; i < 8; ++i) {
            const qreal a = qDegreesToRadians(45.0 * i);
            p.drawLine(QPointF(12 + 7 * std::cos(a), 12 + 7 * std::sin(a)), QPointF(12 + 9.6 * std::cos(a), 12 + 9.6 * std::sin(a)));
        }
    } else if (name == "palette") {
        QPainterPath board;
        board.moveTo(12, 3); board.cubicTo(17.5, 3, 21, 6.6, 21, 11);
        board.cubicTo(21, 14.5, 18.4, 15.6, 16.2, 15.2); board.cubicTo(14.4, 14.9, 13.4, 16.4, 14.2, 18);
        board.cubicTo(15, 19.8, 13.8, 21, 12, 21); board.cubicTo(7, 21, 3, 17, 3, 12); board.cubicTo(3, 7, 7, 3, 12, 3);
        p.drawPath(board);
        dot(7.6, 11.4, 1.55); dot(10, 7.4, 1.55); dot(14.6, 7.3, 1.55); dot(17.4, 10.6, 1.55);
    } else if (name == "person") {
        p.drawEllipse(QPointF(12, 8), 3.8, 3.8);
        QPainterPath body;
        body.moveTo(4.5, 20.5);
        body.cubicTo(5.5, 14, 18.5, 14, 19.5, 20.5);
        p.drawPath(body);
    } else if (name == "bed") {
        p.drawLine(QPointF(3, 6), QPointF(3, 19));
        p.drawLine(QPointF(3, 15.5), QPointF(21, 15.5));
        p.drawLine(QPointF(21, 11.5), QPointF(21, 19));
        p.drawRoundedRect(QRectF(5.5, 9.5, 4.8, 3.4), 1.4, 1.4);
        p.drawRoundedRect(QRectF(11.5, 10.5, 9.5, 5), 1.5, 1.5);
    } else if (name == "door") {
        p.drawRoundedRect(QRectF(6.5, 3, 11, 18), 1.5, 1.5);
        dot(14.6, 12.5, 1.3);
        p.drawLine(QPointF(3.5, 21), QPointF(20.5, 21));
    } else if (name == "doctor") {
        // A stethoscope.
        QPainterPath s;
        s.moveTo(6, 3.5); s.lineTo(6, 8.5); s.cubicTo(6, 13.5, 13.5, 13.5, 13.5, 8.5); s.lineTo(13.5, 3.5);
        s.moveTo(9.75, 12.3); s.lineTo(9.75, 15.5); s.cubicTo(9.75, 21, 18, 21, 18, 15.5); s.lineTo(18, 14.2);
        p.drawPath(s);
        p.drawEllipse(QPointF(18, 12), 2.2, 2.2);
    } else if (name == "pillow") {
        // A pillow with its seam and a button in the middle.
        QPainterPath pillow;
        pillow.moveTo(4, 8); pillow.cubicTo(8, 6, 16, 6, 20, 8);
        pillow.cubicTo(21.6, 11, 21.6, 14, 20, 17); pillow.cubicTo(16, 19, 8, 19, 4, 17);
        pillow.cubicTo(2.4, 14, 2.4, 11, 4, 8);
        p.drawPath(pillow);
        dot(12, 12.5, 1.6);
        p.drawLine(QPointF(7.5, 12.5), QPointF(9.2, 12.5));
        p.drawLine(QPointF(14.8, 12.5), QPointF(16.5, 12.5));
    } else if (name == "drop") {
        QPainterPath drop;
        drop.moveTo(12, 2.8); drop.cubicTo(15.5, 7.6, 18.6, 11, 18.6, 14.6);
        drop.cubicTo(18.6, 18.4, 15.6, 21.2, 12, 21.2); drop.cubicTo(8.4, 21.2, 5.4, 18.4, 5.4, 14.6);
        drop.cubicTo(5.4, 11, 8.5, 7.6, 12, 2.8);
        p.drawPath(drop);
        p.drawArc(QRectF(8.4, 12.2, 6.4, 6.4), 180 * 16, 80 * 16);
    } else if (name == "heart") {
        // A heart with the trace of a heartbeat across it.
        QPainterPath heart;
        heart.moveTo(12, 20.5); heart.cubicTo(5, 15.6, 2.6, 12.2, 2.6, 8.6);
        heart.cubicTo(2.6, 5.6, 4.9, 3.5, 7.6, 3.5); heart.cubicTo(9.6, 3.5, 11.1, 4.6, 12, 6.2);
        heart.cubicTo(12.9, 4.6, 14.4, 3.5, 16.4, 3.5); heart.cubicTo(19.1, 3.5, 21.4, 5.6, 21.4, 8.6);
        heart.cubicTo(21.4, 12.2, 19, 15.6, 12, 20.5);
        p.drawPath(heart);
        poly({{5.5, 11.5}, {9, 11.5}, {10.6, 8.6}, {12.8, 14.4}, {14.4, 11.5}, {18.5, 11.5}});
    } else if (name == "nurse") {
        // The medical cross.
        QPainterPath cross;
        cross.addRoundedRect(QRectF(9, 3.5, 6, 17), 1.4, 1.4);
        cross.addRoundedRect(QRectF(3.5, 9, 17, 6), 1.4, 1.4);
        fill(cross.simplified());
    } else if (name == "mic") {
        p.drawRoundedRect(QRectF(9, 2.8, 6, 11), 3, 3);
        p.drawArc(QRectF(5.5, 6.5, 13, 11), 180 * 16, 180 * 16);
        p.drawLine(QPointF(12, 17.5), QPointF(12, 21));
        p.drawLine(QPointF(8.5, 21), QPointF(15.5, 21));
    } else if (name == "log") {
        p.drawRoundedRect(QRectF(4.5, 3, 15, 18), 2, 2);
        p.drawLine(QPointF(8, 8), QPointF(16, 8));
        p.drawLine(QPointF(8, 12), QPointF(16, 12));
        p.drawLine(QPointF(8, 16), QPointF(13, 16));
    } else if (name == "exit") {
        poly({{10, 4}, {4.5, 4}, {4.5, 20}, {10, 20}});
        p.drawLine(QPointF(9.5, 12), QPointF(20, 12));
        poly({{16, 8}, {20, 12}, {16, 16}});
    } else {
        dot(12, 12, 3);
    }
    p.restore();
}

// ---------------------------------------------------------------------------
// Classic ornaments: the eight-point star (two squares, one turned 45°), a
// lozenge, the gold rule with a lozenge in its middle, the double frame.
inline QPainterPath star8(const QPointF& centre, qreal r0) {
    QPainterPath path;
    for (int corner = 0; corner < 16; ++corner) {
        const qreal a = qDegreesToRadians(22.5 * corner - 90);
        const qreal r = corner % 2 == 0 ? r0 : r0 * 0.7654;   // cos(45°) / cos(22.5°)
        const QPointF point(centre.x() + r * std::cos(a), centre.y() + r * std::sin(a));
        if (corner == 0) path.moveTo(point); else path.lineTo(point);
    }
    path.closeSubpath();
    return path;
}
inline void lozenge(QPainter& p, const QPointF& centre, qreal half, const QColor& colour) {
    QPainterPath path;
    path.moveTo(centre.x(), centre.y() - half); path.lineTo(centre.x() + half, centre.y());
    path.lineTo(centre.x(), centre.y() + half); path.lineTo(centre.x() - half, centre.y()); path.closeSubpath();
    p.save(); p.setPen(Qt::NoPen); p.setBrush(colour); p.drawPath(path); p.restore();
}
inline void goldRule(QPainter& p, qreal left, qreal right, qreal y, bool centreMark = true) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const qreal middle = (left + right) / 2;
    QLinearGradient fade(left, 0, right, 0);
    fade.setColorAt(0, color::gold(20)); fade.setColorAt(0.5, color::gold(220)); fade.setColorAt(1, color::gold(20));
    if (centreMark) {
        p.fillRect(QRectF(left, y, middle - 7 - left, 1), fade);
        p.fillRect(QRectF(middle + 7, y, right - middle - 7, 1), fade);
        lozenge(p, QPointF(middle, y + 0.5), 3.6, color::gold());
    } else {
        p.fillRect(QRectF(left, y, right - left, 1), fade);
    }
    p.restore();
}
inline void classicFrame(QPainter& p) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(color::gold(190), 1));
    p.drawRect(QRectF(1.5, 1.5, kWidth - 3, kHeight - 3));
    p.setPen(QPen(color::gold(80), 1));
    p.drawRect(QRectF(4.5, 4.5, kWidth - 9, kHeight - 9));
    for (const QPointF& at : {QPointF(3, 3), QPointF(kWidth - 3, 3), QPointF(3, kHeight - 3), QPointF(kWidth - 3, kHeight - 3)}) {
        p.setPen(Qt::NoPen);
        p.setBrush(color::rgb(0x0a1629));
        p.drawPath(star8(at, 5.2));
        p.setPen(QPen(color::gold(), 1));
        p.setBrush(Qt::NoBrush);
        p.drawPath(star8(at, 4.2));
    }
    p.restore();
}

// The background of a theme, drawn once into an image of the panel's own
// format (XRGB8888 on the 6.12 kernel's fbdev), so a repaint only copies it.
inline const QImage& backgroundImage() {
    static QImage images[2];
    QImage& image = images[classic() ? 1 : 0];
    if (image.isNull()) {
        QImage drawn(static_cast<int>(kWidth), static_cast<int>(kHeight), QImage::Format_ARGB32_Premultiplied);
        QPainter p(&drawn);
        p.setRenderHint(QPainter::Antialiasing);
        QLinearGradient gradient(0, 0, 0, kHeight);
        gradient.setColorAt(0, color::backgroundTop());
        gradient.setColorAt(1, color::backgroundBottom());
        p.fillRect(drawn.rect(), gradient);
        if (classic()) {
            // Stars on a 40 px grid, every other row shifted half a step: the
            // khatam lattice of tile work.
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(color::gold(15), 1));
            for (int row = 0; row * 40 <= kHeight + 40; ++row)
                for (qreal x = row % 2 ? 0 : 20; x <= kWidth + 20; x += 40) {
                    const QPointF centre(x, row * 40.0 - 10);
                    p.drawPath(star8(centre, 9));
                    p.drawLine(centre + QPointF(9, 0), centre + QPointF(11, 0));
                }
            p.setPen(QPen(color::gold(9), 1));
            for (int row = 0; row * 40 <= kHeight + 40; ++row)
                for (qreal x = row % 2 ? 20 : 0; x <= kWidth + 20; x += 40)
                    p.drawPath(star8(QPointF(x, row * 40.0 - 10), 4));
        } else {
            QRadialGradient glow(QPointF(kWidth / 2, -40), 320);
            glow.setColorAt(0, color::rgb(0x38bdf8, 34));
            glow.setColorAt(1, color::rgb(0x38bdf8, 0));
            p.fillRect(drawn.rect(), glow);
        }
        p.end();
        image = drawn.convertToFormat(QImage::Format_RGB32);
    }
    return image;
}

// A card: a rounded (Modern) or square-cut (Classic) panel.
inline void card(Canvas& c, const QRectF& r, const QColor& border = QColor(), const QColor& fill = QColor()) {
    c.p.save();
    c.p.setRenderHint(QPainter::Antialiasing);
    c.p.setPen(QPen(border.isValid() ? border : color::cardBorder(), 1));
    c.p.setBrush(fill.isValid() ? fill : color::card());
    c.p.drawRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), radius(10), radius(10));
    c.p.restore();
}

// The badge of a page: an eight-point star (Classic) or a rounded square
// (Modern) with the icon on it.
inline void badge(Canvas& c, const QRectF& r, const QString& iconName, QColor tone = QColor()) {
    c.p.save();
    c.p.setRenderHint(QPainter::Antialiasing);
    QLinearGradient fill(r.topLeft(), r.bottomRight());
    fill.setColorAt(0, tone.isValid() ? tone.lighter(classic() ? 125 : 105) : classic() ? color::selectedStart() : color::accent());
    fill.setColorAt(1, tone.isValid() ? tone.darker(140) : color::accentDeep());
    c.p.setPen(Qt::NoPen);
    c.p.setBrush(fill);
    const qreal size = r.width();
    if (classic()) {
        c.p.drawPath(star8(r.center(), size * 0.577));
        c.p.setPen(QPen(color::rgb(0xfff3cf, 110), 1));
        c.p.setBrush(Qt::NoBrush);
        c.p.drawPath(star8(r.center(), size * 0.47));
        icon(c.p, iconName, r.adjusted(size * 0.23, size * 0.23, -size * 0.23, -size * 0.23),
             tone.isValid() ? QColor(Qt::white) : color::onAccent(), c.rtl);
    } else {
        c.p.drawRoundedRect(r, size * 0.3, size * 0.3);
        icon(c.p, iconName, r.adjusted(size * 0.18, size * 0.18, -size * 0.18, -size * 0.18), Qt::white, c.rtl);
    }
    c.p.restore();
}

// The header: the page's badge and title; at the other end `status`, a
// pill with a coloured dot (the SIP state).
inline void header(Canvas& c, const QString& iconName, const QString& title, const QString& status = QString(),
                   QColor statusColour = QColor(), QColor tone = QColor()) {
    c.p.fillRect(QRectF(0, 0, kWidth, kHeaderHeight), tone.isValid() ? tone.darker(320) : color::header());
    if (classic()) {
        goldRule(c.p, 8, kWidth - 8, kHeaderHeight - 2.5);
    } else {
        QLinearGradient line(c.at(QPointF(0, 0)), c.at(QPointF(kWidth, 0)));
        line.setColorAt(0, tone.isValid() ? tone : color::accent());
        line.setColorAt(1, tone.isValid() ? tone.darker(150) : color::accentDeep());
        c.p.fillRect(QRectF(0, kHeaderHeight - 2, kWidth, 2), line);
    }
    badge(c, c.at(10, 7, 26, 26), iconName, tone);
    qreal end = 10;
    if (!status.isEmpty()) {
        const QFont font = sized(c.fonts.regular, 12);
        const qreal width = QFontMetricsF(font).horizontalAdvance(status) + 30;
        const QRectF pill = c.at(kWidth - 10 - width, 10, width, 20);
        c.p.save();
        c.p.setRenderHint(QPainter::Antialiasing);
        c.p.setPen(classic() ? QPen(color::gold(90), 1) : QPen(Qt::NoPen));
        c.p.setBrush(color::chip());
        c.p.drawRoundedRect(pill, radius(10), radius(10));
        c.p.setPen(Qt::NoPen);
        c.p.setBrush(statusColour.isValid() ? statusColour : color::dim());
        c.p.drawEllipse(c.at(QPointF(kWidth - 10 - width + 12, 20)), 4, 4);
        c.p.restore();
        c.text(c.at(kWidth - 10 - width + 20, 10, width - 26, 20), status, font, color::text());
        end += width + 8;
    }
    c.text(c.at(46, 0, kWidth - 46 - end - 4, kHeaderHeight - 2), title, sized(c.fonts.bold, 16), color::title());
}

// A key of the pager as a small cap with its name, and what it does.
// Returns the width used.
inline qreal keyHint(Canvas& c, qreal x, qreal y, const QString& keyName, const QString& does) {
    const QFont capFont = sized(c.fonts.bold, 11), doesFont = sized(c.fonts.regular, 12);
    const qreal capWidth = QFontMetricsF(capFont).horizontalAdvance(keyName) + 14;
    const qreal doesWidth = QFontMetricsF(doesFont).horizontalAdvance(does);
    const QRectF cap = c.at(x, y, capWidth, 20);
    c.p.save();
    c.p.setRenderHint(QPainter::Antialiasing);
    c.p.setPen(QPen(color::keyBorder(), 1));
    c.p.setBrush(color::key());
    c.p.drawRoundedRect(cap.adjusted(0.5, 0.5, -0.5, -0.5), radius(5), radius(5));
    c.p.restore();
    c.text(cap, keyName, capFont, color::text(), Canvas::Align::Center, Qt::ElideNone);
    c.text(c.at(x + capWidth + 5, y, doesWidth + 2, 20), does, doesFont, color::dim(), Canvas::Align::Start, Qt::ElideNone);
    return capWidth + 5 + doesWidth + 14;
}

inline void footerRule(Canvas& c, qreal y) {
    if (classic()) goldRule(c.p, 14, kWidth - 14, y, false);
    else c.p.fillRect(QRectF(14, y, kWidth - 28, 1), color::cardBorder());
}
}
