#include "map_view.hpp"
#include "theme.hpp"
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>
#include <QWheelEvent>
#include <cmath>

MapView::MapView(AtlasModel &model, QuizModel &quiz, QWidget *parent) : QWidget(parent), model_(model), quiz_(quiz) {
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setMinimumSize(320, 240);
    setAccessibleName(tr("Map"));
    setAccessibleDescription(tr("Arrow keys move the map, plus and minus zoom, Enter picks the place in the middle, Home shows everything."));
    qApp->installEventFilter(this);
    connect(&quiz_, &QuizModel::changed, this, [this] { if (!quiz_.active()) frame_ = false; });
    connect(&model_, &AtlasModel::mapChanged, this, qOverload<>(&QWidget::update));
}

// Whoever plays a round with the keyboard should see what Enter picks as soon as the map is asked for.
bool MapView::eventFilter(QObject *o, QEvent *e) {
    const bool key = e->type() == QEvent::KeyPress && quiz_.active();
    if ((key || e->type() == QEvent::MouseButtonPress) && frame_ != key) { frame_ = key; update(); }
    return QWidget::eventFilter(o, e);
}

void MapView::resizeEvent(QResizeEvent *) {
    const qreal d = devicePixelRatioF();
    model_.resize(qRound(width() * d), qRound(height() * d), float(d));
}

void MapView::paintEvent(QPaintEvent *) {
    // Moving to another screen changes the size in pixels, but not that of the widget.
    const qreal d = devicePixelRatioF();
    model_.resize(qRound(width() * d), qRound(height() * d), float(d));
    QPainter painter(this);
    const uint32_t *p = model_.picture();
    if (!p) {
        painter.fillRect(rect(), QColor("#102d43"));
        painter.setPen(QColor("#a8c6ca"));
        painter.drawText(rect(), Qt::AlignCenter, model_.ready() ? tr("The map could not be drawn.") : tr("Opening the atlas…"));
        return;
    }
    QImage picture(reinterpret_cast<const uchar *>(p), model_.width(), model_.height(), qsizetype(model_.width()) * 4, QImage::Format_RGB32);
    picture.setDevicePixelRatio(d);
    painter.drawImage(0, 0, picture);
    painter.setRenderHint(QPainter::Antialiasing);
    names(painter);
    if (hasFocus() && frame_) {
        painter.setPen(QPen(QColor("#ffc36e"), 2));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(QRectF(rect()).adjusted(1, 1, -1, -1));
        if (!quiz_.active() || quiz_.onMap()) {         // what Enter picks
            const QPointF c = QRectF(rect()).center();
            for (const auto &[color, width] : {std::pair(QColor("#0c2331"), 5), std::pair(QColor("#ffc36e"), 2)}) {
                painter.setPen(QPen(color, width));
                painter.drawLine(c - QPointF(12, 0), c + QPointF(12, 0));
                painter.drawLine(c - QPointF(0, 12), c + QPointF(0, 12));
            }
        }
    }
}

static bool isFree(const QRectF &r, const QRectF &in, const QList<QRectF> &taken) {
    return in.contains(r) && std::none_of(taken.begin(), taken.end(), [&](const QRectF &t) { return t.intersects(r); });
}

void MapView::mark(QPainter &painter, cg_point at, const QString &name, QList<QRectF> &taken) {
    const QPointF p = model_.toScreen(at) / devicePixelRatioF();
    if (!rect().contains(p.toPoint())) return;
    QFont bold = font();
    bold.setBold(true);
    painter.setFont(bold);
    const qreal s = textScale();
    QRectF box(p.x() + 11, p.y() - 14 * s, painter.fontMetrics().horizontalAdvance(name) + 20 * s, 28 * s);
    if (box.right() > width()) box.moveRight(p.x() - 11);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor("#0c2331"));
    painter.drawEllipse(p, 8, 8);
    painter.drawRoundedRect(box, 4, 4);
    painter.setBrush(QColor("#ffc36e"));
    painter.drawEllipse(p, 4.5, 4.5);
    painter.setPen(QColor("#ffc36e"));
    painter.drawText(box, Qt::AlignCenter, name);
    taken.append(box.adjusted(-20, 0, 0, 0));
}

// The capital and the biggest cities, as far as there is room. They keep their distance from what is taken.
void MapView::cities(QPainter &painter, const QString &marked, QList<QRectF> &taken) {
    const cg_atlas *a = model_.atlas();
    const qreal s = textScale();
    QFont bold = font();
    bold.setBold(true);
    const QFontMetricsF metrics(font()), wide(bold);
    const QList<int> all = model_.citiesInView();
    QList<QPointF> dots;
    for (int i : all) dots.append(model_.toScreen(cg_city_at(a, i)->at) / devicePixelRatioF());
    for (qsizetype k = 0; k < all.size(); ++k) {
        const int i = all[k];
        const cg_city &t = *cg_city_at(a, i);
        const QString name = QString::fromUtf8(t.name);
        if (t.home == model_.highlighted() && name == marked) continue;
        const QPointF p = dots[k];
        const qreal w = (t.capital ? wide : metrics).horizontalAdvance(name) + 12 * s, h = 20 * s;
        // To the right of the dot, or on another side. Best is where no other city disappears below it.
        const QRectF sides[] = {{p.x() + 6, p.y() - h / 2, w, h}, {p.x() - 6 - w, p.y() - h / 2, w, h}, {p.x() - w / 2, p.y() - 6 - h, w, h}, {p.x() - w / 2, p.y() + 6, w, h}};
        QRectF box;
        for (const bool careful : {true, false}) for (const QRectF &side : sides) {
            if (!box.isNull() || !isFree(side, rect(), taken)) continue;
            bool covers = false;
            for (qsizetype o = 0; careful && o < dots.size() && !covers; ++o) covers = o != k && side.adjusted(-5, -5, 5, 5).contains(dots[o]);
            if (!covers) box = side;
        }
        if (box.isNull()) continue;
        painter.setFont(t.capital ? bold : font());
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor("#275059"));
        painter.drawRoundedRect(box, 3, 3);
        painter.setBrush(QColor("#0c2331"));
        painter.drawEllipse(p, t.capital ? 5 : 4, t.capital ? 5 : 4);
        painter.setBrush(t.capital ? QColor("#ffc36e") : QColor("#f8f6ee"));
        painter.drawEllipse(p, t.capital ? 3 : 2, t.capital ? 3 : 2);
        painter.setPen(Qt::white);
        painter.drawText(box, Qt::AlignCenter, name);
        const QRectF whole = box.united(QRectF(p.x() - 5, p.y() - 5, 10, 10));
        cities_.append({whole, i});
        taken.append(whole.adjusted(-2, -2, 2, 2));
    }
}

void MapView::names(QPainter &painter) {
    const cg_atlas *a = model_.atlas();
    const qreal d = devicePixelRatioF();
    cities_.clear();
    QList<QRectF> taken;
    for (const QObject *o : children()) {
        if (auto *w = qobject_cast<const QWidget *>(o); w && w->isVisible()) taken.append(w->geometry());
    }
    const cg_place *chosen = cg_place_at(a, model_.highlighted());
    QString marked;
    if (model_.city() >= 0) {
        const cg_city *t = cg_city_at(a, model_.city());
        marked = QString::fromUtf8(t->name);
        mark(painter, t->at, marked, taken);
    } else if (chosen) {
        // In a round, the capital only shows as the answer to a question about capitals.
        const cg_path &r = chosen->rings[chosen->focus];
        const cg_city *capital = cg_city_at(a, model_.capitalOf(model_.highlighted()));
        const bool pinned = (chosen->pinned || capital) && (!quiz_.active() || (quiz_.game() == QuizModel::Game::Capitals && quiz_.answered()));
        marked = QString::fromUtf8(pinned ? chosen->capital : chosen->name);
        mark(painter, !pinned ? cg_point{(r.left + r.right) / 2, (r.bottom + r.top) / 2} : chosen->pinned ? chosen->pin : capital->at, marked, taken);
    }
    if (!labels_ || (quiz_.active() && !quiz_.answered())) return;
    if (model_.zoom() < 2.2f) {
        painter.setPen(QColor("#92b5bf"));
        const std::pair<cg_point, QString> oceans[] = {{{-140, 2}, tr("PACIFIC")}, {{-36, 0}, tr("ATLANTIC")}, {{80, -27}, tr("INDIAN")}};
        QFont wide = font();
        wide.setPointSizeF(wide.pointSizeF() * .85);
        wide.setLetterSpacing(QFont::AbsoluteSpacing, 5);
        painter.setFont(wide);
        for (const auto &[at, name] : oceans) {
            const QRectF box = QRectF(QPointF(), QSizeF(140, 24) * textScale()).translated(model_.toScreen(at) / d - QPointF(70, 12) * textScale());
            if (isFree(box, rect(), taken)) painter.drawText(box, Qt::AlignCenter, name);
        }
    }
    cities(painter, marked, taken);
    QFont bold = font();
    bold.setBold(true);
    painter.setFont(bold);
    const QFontMetricsF metrics(bold);
    const cg_layer &l = *cg_layer_at(a, model_.layer());
    for (int i = l.first; i < l.first + l.count; ++i) {
        const cg_place &p = *cg_place_at(a, i);
        const cg_path &r = p.rings[p.focus];
        const qreal across = (r.right - r.left) * model_.scale() / d;
        if (&p == chosen || across < 65 * textScale()) continue;
        const QString name = qstrcmp(p.name, "United States of America") == 0 ? QStringLiteral("United States") : QString::fromUtf8(p.name);
        const QPointF at = model_.toScreen({(r.left + r.right) / 2, (r.bottom + r.top) / 2}) / d;
        const qreal w = metrics.horizontalAdvance(name) + 6;
        const QRectF box(at.x() - w / 2, at.y() - metrics.height() / 2, w, metrics.height());
        if (w > across * 1.09 || !isFree(box, rect(), taken)) continue;
        // A pale rim keeps a name readable across a coast.
        painter.setPen(QColor("#bdd6c3"));
        for (const QPointF &o : {QPointF(-1, 0), QPointF(1, 0), QPointF(0, -1), QPointF(0, 1)}) painter.drawText(box.translated(o), Qt::AlignCenter, name);
        painter.setPen(QColor("#122d37"));
        painter.drawText(box, Qt::AlignCenter, name);
        taken.append(box);
    }
}

void MapView::mousePressEvent(QMouseEvent *e) {
    if (e->button() != Qt::LeftButton) return;
    pressed_ = true;
    moved_ = false;
    from_ = e->position();
    center_ = model_.center();
}
void MapView::mouseMoveEvent(QMouseEvent *e) {
    if (!model_.ready()) return;
    if (pressed_) {
        const QPointF by = e->position() - from_;
        if (!moved_ && by.manhattanLength() > 4) { moved_ = true; setCursor(Qt::ClosedHandCursor); }
        if (moved_) model_.pan(center_, pixels(by));
        return;
    }
    const cg_point at = model_.toGeo(pixels(e->position()));
    emit pointed(std::abs(at.y) <= 90 && std::abs(at.x) <= 180 ? AtlasModel::coordinates(at, 2) : QString());
    const bool city = cityAt(e->position()) >= 0;
    setCursor(city || quiz_.onMap() ? Qt::PointingHandCursor : Qt::ArrowCursor);
    // In a round, a name under the pointer would be the answer.
    const QString name = city || quiz_.active() ? QString() : model_.placeName(model_.placeAt(pixels(e->position())));
    if (name != toolTip()) {
        setToolTip(name);
        if (name.isEmpty()) QToolTip::hideText();
        else QToolTip::showText(e->globalPosition().toPoint(), name, this);
    }
}
void MapView::mouseReleaseEvent(QMouseEvent *e) {
    if (e->button() != Qt::LeftButton || !pressed_) return;
    pressed_ = false;
    unsetCursor();
    if (!moved_) click(e->position());
}
int MapView::cityAt(QPointF p) const {
    if (quiz_.active()) return -1;
    for (const CityLabel &t : cities_) if (t.box.contains(p)) return t.city;
    return -1;
}
void MapView::click(QPointF p) {
    if (quiz_.active()) quiz_.answer(model_.placeAt(pixels(p)));
    else if (const int t = cityAt(p); t >= 0) model_.selectCity(t, false);
    else model_.selectAt(pixels(p));
}
void MapView::focusInEvent(QFocusEvent *e) {
    if (e->reason() == Qt::TabFocusReason || e->reason() == Qt::BacktabFocusReason) frame_ = true;
    update();
}
void MapView::leaveEvent(QEvent *) { emit pointed({}); }
void MapView::wheelEvent(QWheelEvent *e) {
    model_.magnify(std::pow(1.13f, float(e->angleDelta().y()) / 120), pixels(e->position()));
    e->accept();
}
void MapView::keyPressEvent(QKeyEvent *e) {
    const QPointF middle = pixels(QPointF(rect().center()));
    const qreal step = pixels({60, 0}).x();
    const bool enter = e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter;
    if (enter && frame_ && !e->isAutoRepeat() && (!quiz_.active() || quiz_.onMap())) { click(QRectF(rect()).center()); return; }
    switch (e->key()) {
        case Qt::Key_Left: model_.pan(model_.center(), {step, 0}); break;
        case Qt::Key_Right: model_.pan(model_.center(), {-step, 0}); break;
        case Qt::Key_Up: model_.pan(model_.center(), {0, step}); break;
        case Qt::Key_Down: model_.pan(model_.center(), {0, -step}); break;
        case Qt::Key_Plus: case Qt::Key_Equal: model_.magnify(1.6f, middle); break;
        case Qt::Key_Minus: model_.magnify(.625f, middle); break;
        case Qt::Key_Home: model_.fit(); break;
        default: QWidget::keyPressEvent(e); return;
    }
    frame_ = true;
}
