#include "views.hpp"

namespace ui {
namespace {
constexpr qreal kFooterTop = 238;

// The four keys sit right under the screen; their centres on the pager
// (test bench photo, 2026-12-31, within a few pixels): 46, 176, 305, 434.
// The bar is laid out by the keys' places, never mirrored for Persian.
void softKeyBar(Canvas& c, const Model& m) {
    footerRule(c, kFooterTop);
    static const qreal fourKeys[] = {46, 176, 305, 434};
    const size_t n = m.softKeys.size();
    const qreal width = n == 4 ? 114 : std::min<qreal>(114, kWidth / n - 8);
    const qreal top = kFooterTop + 4, height = kHeight - kFooterTop - 9;
    for (size_t i = 0; i < n; ++i) {
        const Model::SoftKey& k = m.softKeys[i];
        const qreal centre = n == 4 ? fourKeys[i] : kWidth * (i + 0.5) / n;
        const QRectF cell(std::clamp(centre - width / 2, 3.0, kWidth - 3 - width), top, width, height);
        const QColor tint = k.alert >= 0 ? alertColour(k.alert) : color::accent();
        c.p.save();
        c.p.setRenderHint(QPainter::Antialiasing);
        c.p.setPen(QPen(k.strong ? tint : color::keyBorder(), 1));
        c.p.setBrush(k.strong ? tint : color::key());
        if (k.label.empty()) c.p.setOpacity(0.45);
        c.p.drawRoundedRect(cell.adjusted(0.5, 0.5, -0.5, -0.5), radius(6), radius(6));
        // A small notch pointing at the key below.
        QPolygonF notch;
        notch << QPointF(centre - 5, cell.bottom()) << QPointF(centre + 5, cell.bottom()) << QPointF(centre, cell.bottom() + 4);
        c.p.setPen(Qt::NoPen);
        c.p.setBrush(k.strong ? tint : color::keyBorder());
        c.p.drawPolygon(notch);
        c.p.restore();
        if (k.label.empty()) continue;
        const QColor ink = k.strong ? (k.alert >= 0 ? QColor(Qt::white) : color::onAccent())
                                    : k.alert >= 0 ? tint.lighter(135) : color::text();
        const QRectF inside = cell.adjusted(4, 0, -4, 0);
        if (k.sub.empty()) {
            c.text(inside, qs(k.label), sized(c.fonts.bold, 12), ink, Canvas::Align::Center);
        } else {
            c.text(QRectF(inside.x(), inside.y() + 1, inside.width(), inside.height() * 0.56), qs(k.label),
                   sized(c.fonts.bold, 11), ink, Canvas::Align::Center);
            c.text(QRectF(inside.x(), inside.y() + inside.height() * 0.52, inside.width(), inside.height() * 0.46), qs(k.sub),
                   sized(c.fonts.regular, 9), k.strong ? ink : color::dim(), Canvas::Align::Center);
        }
    }
}

void footer(Canvas& c, const Model& m) {
    if (!m.softKeys.empty()) { softKeyBar(c, m); return; }
    footerRule(c, kFooterTop);
    qreal x = 16;
    if (!m.notice.empty()) {
        c.text(c.at(16, kFooterTop + 6, kWidth - 32, 22), qs(m.notice), sized(c.fonts.regular, 12), color::warning());
        return;
    }
    for (const auto& [key, does] : m.keys) x += keyHint(c, x, kFooterTop + 7, qs(key), qs(does));
    if (m.keys.empty() && !m.hint.empty())
        c.text(c.at(16, kFooterTop + 6, kWidth - 32, 22), qs(m.hint), sized(c.fonts.regular, 12), color::dim());
}

void base(Canvas& c, const Model& m, const QString& iconName, QColor tone = QColor()) {
    c.p.drawImage(QPointF(0, 0), backgroundImage());
    header(c, iconName, qs(m.title), qs(m.status), toneColour(m.statusTone), tone);
}

void finish(Canvas& c, const Model& m) {
    footer(c, m);
    if (classic()) classicFrame(c.p);
}

// ---------------------------------------------------------------- Home
void paintHome(Canvas& c, const Model& m) {
    base(c, m, "phone");
    const auto value = [&](const std::string& text) { return text.empty() ? QStringLiteral("—") : qs(text); };

    // The patient, at the start edge: name, room and bed, doctor. An allergy
    // (red) or a blood sugar risk (amber) is a filled badge under the name.
    const bool allergy = !m.allergyBadge.empty(), sugar = !m.sugarBadge.empty();
    const QRectF patient = c.at(12, 50, 240, 84);
    if (!allergy && !sugar) {
        card(c, patient);
        icon(c.p, QStringLiteral("person"), c.at(24, 58, 22, 22), color::iconIdle(), c.rtl);
        c.text(c.at(54, 58, 186, 22), qs(m.patientLabel), sized(c.fonts.regular, 12), color::dim());
        if (m.patientName.empty())
            c.text(c.at(24, 84, 216, 32), qs(m.patientMissing), sized(c.fonts.regular, 16), color::faint());
        else
            c.text(c.at(24, 84, 216, 36), qs(m.patientName), sized(c.fonts.bold, 21), color::title());
    } else {
        card(c, patient, allergy && !m.allergyUnread ? color::error() : color::warning());
        icon(c.p, QStringLiteral("person"), c.at(22, 57, 20, 20), color::iconIdle(), c.rtl);
        c.text(c.at(48, 52, 196, 30), m.patientName.empty() ? qs(m.patientMissing) : qs(m.patientName),
               sized(c.fonts.bold, 18), m.patientName.empty() ? color::faint() : color::title());
        const auto badge = [&](qreal x, qreal width, const char* iconName, const std::string& text, const QColor& fill,
                               const QColor& ink) {
            const QRectF r = c.at(x, 88, width, 38);
            c.p.save();
            c.p.setRenderHint(QPainter::Antialiasing);
            c.p.setPen(Qt::NoPen);
            c.p.setBrush(fill);
            c.p.drawRoundedRect(r, radius(8), radius(8));
            c.p.restore();
            icon(c.p, QString::fromLatin1(iconName), c.at(x + 7, 97, 20, 20), ink, c.rtl);
            c.fit(c.at(x + 31, 89, width - 37, 36), qs(text), sized(c.fonts.bold, 14), ink, 10);
        };
        // A deep red (white text reads well on it) and the theme's amber (dark
        // text); an allergy that could not be read is amber.
        const QColor red(206, 38, 38), amber = color::warning();
        const QColor onRed(255, 255, 255), onAmber(24, 18, 6);
        const QColor allergyFill = m.allergyUnread ? amber : red, allergyInk = m.allergyUnread ? onAmber : onRed;
        if (allergy && sugar) {
            badge(20, 108, "warning", m.allergyShort, allergyFill, allergyInk);
            badge(136, 108, "drop", m.sugarShort, amber, onAmber);
        } else if (allergy) {
            badge(20, 224, "warning", m.allergyBadge, allergyFill, allergyInk);
        } else {
            badge(20, 224, "drop", m.sugarBadge, amber, onAmber);
        }
    }
    const auto small = [&](qreal x, qreal width, const char* iconName, const std::string& label, const std::string& text) {
        card(c, c.at(x, 140, width, 44));
        icon(c.p, QString::fromLatin1(iconName), c.at(x + 10, 151, 22, 22), color::iconIdle(), c.rtl);
        c.text(c.at(x + 38, 142, width - 44, 18), qs(label), sized(c.fonts.regular, 11), color::dim());
        c.text(c.at(x + 38, 158, width - 44, 24), value(text), sized(c.fonts.bold, 17), color::text());
    };
    small(12, 117, "door", m.roomLabel, m.room);
    small(135, 117, "bed", m.bedLabel, m.bed);
    card(c, c.at(12, 190, 240, 38));
    icon(c.p, QStringLiteral("doctor"), c.at(22, 198, 22, 22), color::iconIdle(), c.rtl);
    c.text(c.at(50, 192, 52, 34), qs(m.doctorLabel), sized(c.fonts.regular, 12), color::dim());
    c.text(c.at(100, 192, 144, 34), value(m.doctor), sized(c.fonts.bold, 15), color::text());

    // The clock, at the end edge; a red line when SIP or the network is down,
    // else an amber one when the patient may be out of date.
    const bool problem = !m.warning.empty() || !m.staleNote.empty();
    const QColor problemTone = !m.warning.empty() ? color::error() : color::warning();
    const QRectF clockCard = c.at(260, 50, 208, 178);
    card(c, clockCard, problem ? problemTone : QColor());
    const qreal ruleY = clockCard.top() + 112;
    if (classic()) goldRule(c.p, clockCard.left() + 16, clockCard.right() - 16, ruleY);
    else c.p.fillRect(QRectF(clockCard.left() + 16, ruleY, clockCard.width() - 32, 1), color::cardBorder());
    c.text(c.at(260, 56, 208, 70), qs(m.clock), sized(c.fonts.bold, 54), color::title(), Canvas::Align::Center, Qt::ElideNone, true);
    c.text(c.at(266, 128, 196, 28), qs(m.jalali), sized(c.fonts.bold, 15), color::text(), Canvas::Align::Center);
    if (problem) {
        QColor wash = problemTone;
        wash.setAlpha(40);
        const QRectF strip = c.at(268, 172, 192, 48);
        c.p.save();
        c.p.setRenderHint(QPainter::Antialiasing);
        c.p.setPen(Qt::NoPen);
        c.p.setBrush(wash);
        c.p.drawRoundedRect(strip, radius(8), radius(8));
        c.p.restore();
        icon(c.p, QStringLiteral("warning"), c.at(276, 184, 22, 22), problemTone, c.rtl);
        c.fit(c.at(302, 174, 154, 44), qs(!m.warning.empty() ? m.warning : m.staleNote), sized(c.fonts.bold, 13), problemTone, 10);
    } else {
        c.text(c.at(266, 174, 196, 26), qs(m.gregorian), sized(c.fonts.regular, 13), color::dim(), Canvas::Align::Center);
    }
    finish(c, m);
}

// ---------------------------------------------------------------- Patient
void paintPatient(Canvas& c, const Model& m) {
    // A refused or partly read patient: the warning is the page's title, in red.
    if (m.patientWarning.empty()) base(c, m, "person");
    else base(c, m, "warning", color::error());
    const auto value = [&](const std::string& text) { return text.empty() ? QStringLiteral("—") : qs(text); };
    // The name, room and bed, doctor and the day of admission.
    card(c, c.at(12, 47, 456, 42));
    icon(c.p, QStringLiteral("person"), c.at(22, 49, 22, 22), color::iconIdle(), c.rtl);
    c.text(c.at(52, 47, 236, 23), m.patientName.empty() ? qs(m.patientMissing) : qs(m.patientName), sized(c.fonts.bold, 17),
           m.patientName.empty() ? color::faint() : color::title());
    c.text(c.at(52, 68, 236, 20), value(m.doctor), sized(c.fonts.regular, 13), color::text());
    const std::string place = m.roomLabel + " " + (m.room.empty() ? "—" : m.room) + "   " + m.bedLabel + " " + (m.bed.empty() ? "—" : m.bed);
    c.text(c.at(292, 47, 168, 23), qs(place), sized(c.fonts.bold, 14), color::text(), Canvas::Align::End);
    c.text(c.at(292, 68, 168, 20), qs(m.admittedLabel + " " + (m.admitted.empty() ? "—" : m.admitted)), sized(c.fonts.regular, 13),
           color::dim(), Canvas::Align::End);

    // Allergies, in full. Short: one line beside the label. Long: the label
    // over them and the whole width, up to four small lines (the row grows,
    // the note gives way). When they still do not fit, or the server sent
    // more than the pager keeps, "Continued: see the patient's record" in red
    // on the label's line, and the text ends with "…".
    const QColor allergyTone = m.allergiesTone == 1 ? color::error() : m.allergiesTone == 2 ? color::warning() : color::dim();
    const QString allergyText = qs(m.allergies);
    constexpr qreal allergyY = 93;
    const QFont oneLineFont = sized(c.fonts.bold, 14), wrapFont = sized(c.fonts.bold, 12);
    const bool oneLine = !m.allergiesCut && Canvas::oneLine(c.at(140, allergyY, 320, 34), allergyText, oneLineFont);
    qreal allergyHeight = 36;
    bool more = false;
    if (oneLine) {
        card(c, c.at(12, allergyY, 456, allergyHeight), m.allergiesTone ? allergyTone : QColor());
        icon(c.p, QStringLiteral("warning"), c.at(22, allergyY + 8, 20, 20), m.allergiesTone ? allergyTone : color::iconIdle(), c.rtl);
        c.text(c.at(48, allergyY, 88, allergyHeight), qs(m.allergiesLabel), sized(c.fonts.regular, 12), color::dim());
        c.fit(c.at(140, allergyY + 2, 320, allergyHeight - 4), allergyText, oneLineFont, allergyTone, 10);
    } else {
        constexpr qreal width = 412, most = 72, top = 15;
        const qreal wrapped = QFontMetricsF(wrapFont).boundingRect(QRectF(0, 0, width, 1000), Qt::TextWordWrap, allergyText).height();
        more = m.allergiesCut || !Canvas::fits(QRectF(0, 0, width, most - top - 4), allergyText, wrapFont, 10);
        allergyHeight = more ? most : std::clamp(top + wrapped + 6, 44.0, most);
        card(c, c.at(12, allergyY, 456, allergyHeight), m.allergiesTone ? allergyTone : QColor());
        icon(c.p, QStringLiteral("warning"), c.at(22, allergyY + (allergyHeight - 20) / 2, 20, 20), m.allergiesTone ? allergyTone : color::iconIdle(), c.rtl);
        c.text(c.at(48, allergyY + 2, 120, 13), qs(m.allergiesLabel), sized(c.fonts.regular, 10), color::dim());
        if (more) c.text(c.at(170, allergyY + 1, 290, 14), qs(m.allergiesMore), sized(c.fonts.bold, 11), color::error(), Canvas::Align::End);
        c.fit(c.at(48, allergyY + top, width, allergyHeight - top - 3), allergyText, wrapFont, allergyTone, 10);
    }

    // Blood sugar, fall risk and diet: three cells, the label over the value.
    const qreal midY = allergyY + allergyHeight + 3;
    const auto cell = [&](qreal x, const char* iconName, const std::string& label, const QString& text, const QColor& tone,
                          bool marked) {
        card(c, c.at(x, midY, 148, 34), marked ? tone : QColor());
        icon(c.p, QString::fromLatin1(iconName), c.at(x + 8, midY + 7, 20, 20), marked ? tone : color::iconIdle(), c.rtl);
        c.text(c.at(x + 34, midY + 1, 108, 13), qs(label), sized(c.fonts.regular, 10), color::dim());
        c.fit(c.at(x + 34, midY + 13, 110, 20), text, sized(c.fonts.bold, 13), tone, 10);
    };
    cell(12, "drop", m.sugarLabel, qs(m.sugar), m.sugarTone ? color::warning() : color::dim(), m.sugarTone != 0);
    const QColor fallTone = m.fallLevel == 3 ? color::error() : m.fallLevel == 2 ? color::warning() : m.fallLevel == 1 ? color::success() : color::dim();
    cell(166, "person", m.fallLabel, value(m.fall), fallTone, m.fallLevel >= 2);
    cell(320, "list", m.dietLabel, value(m.diet), m.diet.empty() ? color::dim() : color::text(), false);

    // The note, wrapped into what is left, across the whole row (the icon
    // says what it is; the label only when there is no note).
    const qreal noteY = midY + 37, noteHeight = 228 - noteY;
    card(c, c.at(12, noteY, 456, noteHeight));
    icon(c.p, QStringLiteral("info"), c.at(22, noteY + (noteHeight - 20) / 2, 20, 20), color::iconIdle(), c.rtl);
    if (m.note.empty()) c.text(c.at(48, noteY, 400, noteHeight), qs(m.noteLabel + ": —"), sized(c.fonts.regular, 12), color::dim());
    else c.fit(c.at(48, noteY + 1, 412, noteHeight - 2), qs(m.note), sized(c.fonts.bold, 13), color::text());
    finish(c, m);
}

// ---------------------------------------------------------------- Alert
void paintAlert(Canvas& c, const Model& m) {
    const QColor tone = alertColour(m.alert);
    c.p.drawImage(QPointF(0, 0), backgroundImage());
    // The screen takes the call's colour; CPR flashes.
    QColor wash = tone.darker(m.flash ? 230 : 330);
    wash.setAlpha(225);
    c.p.fillRect(QRectF(0, 0, kWidth, kHeight), wash);
    QRadialGradient glow(c.at(QPointF(116, 140)), 240);
    QColor bright = tone;
    bright.setAlpha(m.flash ? 120 : 60);
    glow.setColorAt(0, bright);
    glow.setColorAt(1, QColor(0, 0, 0, 0));
    c.p.fillRect(QRectF(0, 0, kWidth, kHeight), glow);
    header(c, alertIcon(m.alert), qs(m.title), qs(m.status), toneColour(m.statusTone), tone);

    // The call's sign: a large disc with its icon, and rings around it.
    const QPointF centre = c.at(QPointF(112, 136));
    c.p.save();
    c.p.setRenderHint(QPainter::Antialiasing);
    for (int ring = 0; ring < 2; ++ring) {
        QColor line = tone.lighter(130);
        line.setAlpha(m.flash ? 150 - ring * 60 : 70 - ring * 30);
        c.p.setPen(QPen(line, 2));
        c.p.setBrush(Qt::NoBrush);
        c.p.drawEllipse(centre, 66.0 + ring * 12, 66.0 + ring * 12);
    }
    QRadialGradient disc(centre - QPointF(18, 18), 90);
    disc.setColorAt(0, tone.lighter(135));
    disc.setColorAt(1, tone.darker(150));
    c.p.setPen(classic() ? QPen(color::gold(200), 1.5) : QPen(Qt::NoPen));
    c.p.setBrush(disc);
    c.p.drawEllipse(centre, 56, 56);
    c.p.restore();
    icon(c.p, alertIcon(m.alert), QRectF(centre.x() - 32, centre.y() - 32, 64, 64), Qt::white, c.rtl);

    // Its name, what the phone is doing, and how long it has been on.
    c.text(c.at(206, 52, 262, 50), qs(m.alertTitle), sized(c.fonts.bold, 34), Qt::white);
    c.text(c.at(206, 102, 262, 28), qs(m.phase), sized(c.fonts.bold, 17), tone.lighter(160));
    c.text(c.at(206, 130, 262, 24), qs(m.detail), sized(c.fonts.regular, 14), QColor(255, 255, 255, 190));
    const QRectF timer = c.at(206, 160, 150, 44);
    card(c, timer, tone.lighter(120), QColor(0, 0, 0, 90));
    c.text(timer, qs(m.elapsed), sized(c.fonts.bold, 26), Qt::white, Canvas::Align::Center, Qt::ElideNone, true);

    // The other calls that are on.
    qreal x = 206;
    for (size_t i = 0; i < m.others.size() && i < m.otherNames.size(); ++i) {
        const QFont font = sized(c.fonts.bold, 12);
        const qreal width = QFontMetricsF(font).horizontalAdvance(qs(m.otherNames[i])) + 34;
        if (x + width > kWidth - 10) break;
        const QRectF chipRect = c.at(x, 210, width, 22);
        const QColor other = alertColour(m.others[i]);
        card(c, chipRect, other, other.darker(260));
        icon(c.p, alertIcon(m.others[i]), c.at(x + 6, 213, 16, 16), Qt::white, c.rtl);
        c.text(c.at(x + 26, 210, width - 30, 22), qs(m.otherNames[i]), font, Qt::white, Canvas::Align::Start, Qt::ElideNone);
        x += width + 6;
    }
    finish(c, m);
}

// ---------------------------------------------------------------- Page
void paintPage(Canvas& c, const Model& m) {
    base(c, m, "speaker", color::turquoise());
    const QPointF centre = c.at(QPointF(112, 136));
    c.p.save();
    c.p.setRenderHint(QPainter::Antialiasing);
    for (int wave = 0; wave < 3; ++wave) {
        QColor line = color::turquoise();
        line.setAlpha(150 - wave * 45);
        c.p.setPen(QPen(line, 2, Qt::SolidLine, Qt::RoundCap));
        c.p.setBrush(Qt::NoBrush);
        const qreal r = 64 + wave * 11;
        const int start = -40 * 16;   // the side the speaker's own waves face
        c.p.drawArc(QRectF(centre.x() - r, centre.y() - r, 2 * r, 2 * r), start, 80 * 16);
    }
    QRadialGradient disc(centre - QPointF(18, 18), 90);
    disc.setColorAt(0, color::turquoise().lighter(125));
    disc.setColorAt(1, color::turquoise().darker(190));
    c.p.setPen(classic() ? QPen(color::gold(200), 1.5) : QPen(Qt::NoPen));
    c.p.setBrush(disc);
    c.p.drawEllipse(centre, 56, 56);
    c.p.restore();
    icon(c.p, "speaker", QRectF(centre.x() - 32, centre.y() - 32, 64, 64), Qt::white, c.rtl);
    c.text(c.at(206, 56, 262, 46), qs(m.pageTitle), sized(c.fonts.bold, 32), color::title());
    c.text(c.at(206, 104, 262, 30), qs(m.pageFrom), sized(c.fonts.bold, 18), color::text());
    const QRectF timer = c.at(206, 144, 150, 44);
    card(c, timer);
    c.text(timer, qs(m.pageTime), sized(c.fonts.bold, 26), color::text(), Canvas::Align::Center, Qt::ElideNone, true);
    c.text(c.at(206, 196, 262, 24), qs(m.pageNote), sized(c.fonts.regular, 13), color::success());
    finish(c, m);
}

// ---------------------------------------------------------------- Menu
void paintMenu(Canvas& c, const Model& m) {
    base(c, m, "gear");
    constexpr size_t visible = 5;
    constexpr qreal rowHeight = 36, top = 48;
    const size_t first = m.selected < visible ? 0 : m.selected - visible + 1;
    for (size_t i = first; i < m.rows.size() && i < first + visible; ++i) {
        const qreal y = top + (i - first) * (rowHeight + 1.5);
        const QRectF r = c.at(12, y, kWidth - 24, rowHeight);
        const bool selected = i == m.selected;
        if (selected) {
            QLinearGradient fill(c.at(QPointF(12, 0)), c.at(QPointF(kWidth - 12, 0)));
            fill.setColorAt(0, color::selectedStart());
            fill.setColorAt(1, color::selectedEnd());
            c.p.save();
            c.p.setRenderHint(QPainter::Antialiasing);
            c.p.setPen(Qt::NoPen);
            c.p.setBrush(fill);
            c.p.drawRoundedRect(r, radius(9), radius(9));
            c.p.restore();
        } else {
            card(c, r);
        }
        const QColor ink = selected ? color::onAccent() : color::text();
        icon(c.p, qs(m.rows[i].icon), c.at(24, y + 7, 22, 22), selected ? ink : color::iconIdle(), c.rtl);
        c.text(c.at(56, y, 250, rowHeight), qs(m.rows[i].label), sized(c.fonts.bold, 15), ink);
        if (!m.rows[i].value.empty())
            c.text(c.at(300, y, kWidth - 24 - 300 - 4, rowHeight), qs(m.rows[i].value), sized(c.fonts.regular, 14),
                   selected ? ink : color::dim(), Canvas::Align::End);
    }
    if (m.rows.size() > visible) {
        // A thin bar at the end edge: where the shown rows are in the list.
        const qreal track = visible * (rowHeight + 1.5) - 1.5;
        c.p.fillRect(c.at(kWidth - 8, top, 3, track), color::chip());
        c.p.fillRect(c.at(kWidth - 8, top + track * first / m.rows.size(), 3, track * visible / m.rows.size()), color::accent());
    }
    finish(c, m);
}

void paintEdit(Canvas& c, const Model& m) {
    base(c, m, qs(m.editIcon));
    const QRectF panel = c.at(40, 58, kWidth - 80, 166);
    card(c, panel);
    c.text(c.at(56, 66, kWidth - 112, 30), qs(m.editLabel), sized(c.fonts.bold, 17), color::text(), Canvas::Align::Center);
    c.text(c.at(56, 98, kWidth - 112, 60), qs(m.editText), sized(c.fonts.bold, 46), color::title(), Canvas::Align::Center,
           Qt::ElideNone, true);
    // The bar: ten steps, filled up to the value, from the start edge.
    const qreal left = 70, width = kWidth - 140, y = 176;
    for (int step = 0; step < 10; ++step) {
        const qreal w = (width - 9 * 4) / 10;
        const QRectF cell = c.at(left + step * (w + 4), y, w, 14);
        const bool lit = m.editValue >= (step + 1) * 10;
        c.p.save();
        c.p.setRenderHint(QPainter::Antialiasing);
        c.p.setPen(Qt::NoPen);
        if (lit) {
            QLinearGradient fill(cell.topLeft(), cell.bottomRight());
            fill.setColorAt(0, color::selectedStart());
            fill.setColorAt(1, color::selectedEnd());
            c.p.setBrush(fill);
        } else {
            c.p.setBrush(color::chip());
        }
        c.p.drawRoundedRect(cell, radius(3), radius(3));
        c.p.restore();
    }
    finish(c, m);
}

void paintInfo(Canvas& c, const Model& m) {
    base(c, m, "info");
    constexpr size_t visible = 5;
    constexpr qreal rowHeight = 36, top = 48;
    if (m.info.empty()) {
        c.paragraph(c.at(30, 90, kWidth - 60, 80), qs(m.empty), sized(c.fonts.regular, 16), color::dim());
    }
    for (size_t i = m.scroll; i < m.info.size() && i < m.scroll + visible; ++i) {
        const qreal y = top + (i - m.scroll) * (rowHeight + 1.5);
        card(c, c.at(12, y, kWidth - 24, rowHeight));
        qreal labelStart = 24;
        if (!m.info[i].icon.empty()) {
            icon(c.p, qs(m.info[i].icon), c.at(22, y + 8, 20, 20), color::iconIdle(), c.rtl);
            labelStart = 52;
        }
        c.text(c.at(labelStart, y, 170 - (labelStart - 24), rowHeight), qs(m.info[i].label), sized(c.fonts.regular, 13), color::dim());
        c.text(c.at(196, y, kWidth - 24 - 196 - 8, rowHeight), qs(m.info[i].value), sized(c.fonts.bold, 14), color::text(),
               Canvas::Align::End, Qt::ElideMiddle, m.info[i].ltrValue);
    }
    if (m.info.size() > visible) {
        // A thin bar at the end edge: where the shown rows are in the list.
        const qreal track = visible * (rowHeight + 1.5) - 1.5;
        const qreal thumb = track * visible / m.info.size();
        const qreal at = track * m.scroll / m.info.size();
        c.p.fillRect(c.at(kWidth - 8, top, 3, track), color::chip());
        c.p.fillRect(c.at(kWidth - 8, top + at, 3, thumb), color::accent());
    }
    finish(c, m);
}

void paintDialog(Canvas& c, const Model& m, const QString& iconName) {
    base(c, m, iconName);
    const QColor tone = toneColour(m.dialogTone);
    const QRectF panel = c.at(50, 58, kWidth - 100, 166);
    card(c, panel, color::dialogBorder(), color::dialogCard());
    badge(c, c.at(kWidth / 2 - 22, 70, 44, 44), qs(m.dialogIcon), tone);
    c.text(c.at(60, 120, kWidth - 120, 32), qs(m.dialogTitle), sized(c.fonts.bold, 18), color::title(), Canvas::Align::Center);
    c.paragraph(c.at(64, 154, kWidth - 128, 62), qs(m.dialogBody), sized(c.fonts.regular, 14), color::body());
    finish(c, m);
}
}

QColor toneColour(Tone tone) {
    switch (tone) {
    case Tone::Success: return color::success();
    case Tone::Warning: return color::warning();
    case Tone::Error: return color::error();
    case Tone::Dim: return color::dim();
    default: return color::accent();
    }
}

QColor alertColour(int alert) {
    switch (alert) {
    case 1: return color::rgb(0x8b5cf6);   // pillow
    case 2: return color::rgb(0xf59e0b);   // WC
    case 3: return color::rgb(0xef4444);   // CPR
    default: return color::rgb(0x3b82f6);  // call
    }
}

const char* alertIcon(int alert) {
    switch (alert) {
    case 1: return "pillow";
    case 2: return "drop";
    case 3: return "heart";
    default: return "bell";
    }
}

void paint(QPainter& painter, const Model& m, const Fonts& fonts) {
    painter.save();
    painter.setRenderHint(QPainter::TextAntialiasing);
    Canvas c{painter, fonts, m.rtl};
    switch (m.screen) {
    case Model::Screen::Home: paintHome(c, m); break;
    case Model::Screen::Patient: paintPatient(c, m); break;
    case Model::Screen::Alert: paintAlert(c, m); break;
    case Model::Screen::Page: paintPage(c, m); break;
    case Model::Screen::Menu: paintMenu(c, m); break;
    case Model::Screen::Edit: paintEdit(c, m); break;
    case Model::Screen::Info: paintInfo(c, m); break;
    case Model::Screen::Confirm: paintDialog(c, m, "question"); break;
    case Model::Screen::Message: paintDialog(c, m, "info"); break;
    }
    painter.restore();
}
}
