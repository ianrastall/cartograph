#include "smoke.hpp"
#include "map_view.hpp"
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QScreen>
#include <QWheelEvent>
#include <cstdio>
#include <optional>

void checkWindow(QApplication &app, MainWindow &window, AtlasModel &model, QuizModel &quiz, Settings &settings, bool opened, const QString &pictures) {
    auto save = [&](const QString &name) {
        app.processEvents();
        const QImage shot = window.grab().toImage();
        if (!pictures.isEmpty()) shot.save(QDir(pictures).filePath(name + ".png"));
        return !shot.isNull();
    };
    bool ok = opened && window.isVisible() && window.palette().window().color().lightness() < 128 && model.picture() && save("opening");
    auto *search = window.findChild<QLineEdit *>();
    auto *hits = window.findChild<QListWidget *>();
    auto *map = window.findChild<MapView *>();
    auto expect = [&](bool good, const char *what) { if (!good) { ok = false; fprintf(stderr, "Not as expected: %s\n", what); } };
    auto type = [&](const QString &words, int key) {
        search->setFocus();
        for (const QChar c : words) { QKeyEvent e(QEvent::KeyPress, 0, Qt::NoModifier, QString(c)); app.sendEvent(search, &e); }
        app.processEvents();
        if (key) { QKeyEvent e(QEvent::KeyPress, key, Qt::NoModifier); app.sendEvent(search, &e); }
        app.processEvents();
    };
    auto mouse = [&](QEvent::Type t, QPointF at, Qt::MouseButton button, Qt::MouseButtons held) {
        QMouseEvent e(t, at, map->mapToGlobal(at), button, held, Qt::NoModifier);
        app.sendEvent(map, &e);
    };
    auto click = [&](const QString &name) {
        for (auto *b : window.findChildren<QPushButton *>()) if (b->isVisible() && b->text().remove('&').startsWith(name)) { b->click(); return; }
        expect(false, qPrintable("a button " + name));
    };
    const qreal d = map->devicePixelRatioF();

    type("braz", Qt::Key_Return);
    expect(model.card().title == "Brazil" && !hits->isVisible() && search->text().isEmpty(), "Enter opens the first result");
    ok = save("country") && ok;
    type("Springfield Illinois", 0);
    expect(hits->isVisible() && hits->count() == 1, "results while typing");
    ok = save("search") && ok;
    type({}, Qt::Key_Return);
    expect(model.town() >= 0, "a town opens");
    ok = save("city") && ok;
    click("Country View");
    expect(model.town() < 0 && model.card().title.startsWith("United States"), "back to its country");
    model.fit();
    const QPointF brasilia = model.toScreen({-47.88f, -15.79f}) / d;
    mouse(QEvent::MouseButtonPress, brasilia, Qt::LeftButton, Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, brasilia, Qt::LeftButton, Qt::NoButton);
    expect(model.card().title == "Brazil", "a click opens a country");
    QWheelEvent wheel(brasilia, map->mapToGlobal(brasilia), {}, {0, 960}, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    app.sendEvent(map, &wheel);
    const QPointF still = model.toScreen({-47.88f, -15.79f}) / d;
    expect(model.zoom() > 2 && (still - brasilia).manhattanLength() < 1, "the wheel zooms around the pointer");
    mouse(QEvent::MouseButtonPress, brasilia, Qt::LeftButton, Qt::LeftButton);
    mouse(QEvent::MouseMove, brasilia + QPointF(70, 30), Qt::NoButton, Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, brasilia + QPointF(70, 30), Qt::LeftButton, Qt::NoButton);
    const QPointF moved = model.toScreen({-47.88f, -15.79f}) / d - brasilia;
    expect((moved - QPointF(70, 30)).manhattanLength() < 1 && model.card().title == "Brazil", "a drag moves the map");
    click("Water");
    expect(!model.water(), "water off");
    click("Water");
    type("japan", Qt::Key_Return);
    click("Geography");
    expect(model.page() == AtlasModel::Page::Geography, "the geography page");
    click("Essentials");
    click("Divisions");
    expect(model.layer() > 0, "divisions open");
    ok = save("divisions") && ok;
    click("Back to Country");
    click("Random Place");
    expect(model.layer() == 0 && !model.card().title.isEmpty() && model.card().title != "Japan", "another place");

    // ---- Rounds with the mouse alone ----
    auto press = [&](const QString &name) {
        app.processEvents();
        for (auto *b : window.findChildren<QPushButton *>()) {
            if (!b->isVisible() || !b->text().remove('&').startsWith(name)) continue;
            const QPointF at = QRectF(b->rect()).center();
            // What a person would hit there
            if (window.childAt(b->mapTo(&window, at.toPoint())) != b) { expect(false, qPrintable("covered: " + name)); return; }
            QMouseEvent down(QEvent::MouseButtonPress, at, b->mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            app.sendEvent(b, &down);
            QMouseEvent up(QEvent::MouseButtonRelease, at, b->mapToGlobal(at), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            app.sendEvent(b, &up);
            return;
        }
        expect(false, qPrintable("no button " + name));
    };
    // Steps from the middle of the map to somewhere inside the place that is asked for, the nearest first
    auto steps = [&]() -> std::optional<QPoint> {
        std::optional<QPoint> best;
        for (int y = -5; y <= 5; ++y) for (int x = -6; x <= 6; ++x) {
            const QPointF at = QRectF(map->rect()).center() + QPointF(x, y) * 60;
            if (map->childAt(at.toPoint()) || model.placeAt(at * d) != quiz.target()) continue;
            if (!best || QPoint(x, y).manhattanLength() < best->manhattanLength()) best = QPoint(x, y);
        }
        return best;
    };
    press("Find on Map");
    expect(quiz.active() && quiz.count() == 10 && !search->isVisible(), "a round begins");
    ok = save("find") && ok;
    for (int i = 0; i < 10 && ok; ++i) {
        press("Zoom to Vicinity");
        for (int z = 0; !steps() && z < 6; ++z) press("+");
        const auto at = steps();
        if (!at) { expect(false, "a place to click"); break; }
        QPointF p = QRectF(map->rect()).center() + QPointF(*at) * 60;
        if (i == 3) {                       // a wrong one: beside the place
            for (int x = 0; x < 900; x += 20) {
                const int there = model.placeAt(QPointF(x, 300) * d);
                if (there >= 0 && there != quiz.target() && !map->childAt(x, 300)) p = QPointF(x, 300);
            }
        }
        const bool right = model.placeAt(p * d) == quiz.target();
        mouse(QEvent::MouseButtonPress, p, Qt::LeftButton, Qt::LeftButton);
        mouse(QEvent::MouseButtonRelease, p, Qt::LeftButton, Qt::NoButton);
        expect(quiz.answered() && quiz.right() == right, "a click answers");
        if (i == 3) ok = save("find-answer") && ok;
        press(i < 9 ? "Next Question" : "See Results");
    }
    expect(quiz.over() && quiz.score() >= 9, "the round ends");
    ok = save("result") && ok;
    press("Play Another Round");
    press("Show Answer");
    press("End Practice");
    expect(!quiz.active() && search->isVisible(), "back in the atlas");

    // ---- Rounds with the keyboard alone ----
    auto key = [&](int k, const QString &text = {}) {
        app.processEvents();
        QWidget *to = app.focusWidget() ? app.focusWidget() : &window;
        QKeyEvent down(QEvent::KeyPress, k, Qt::NoModifier, text), up(QEvent::KeyRelease, k, Qt::NoModifier, text);
        app.sendEvent(to, &down);
        app.sendEvent(to, &up);
    };
    auto tabTo = [&](const QString &name) {
        for (int i = 0; i < 40; ++i) {
            auto *b = qobject_cast<QPushButton *>(app.focusWidget());
            if (b && b->text().remove('&').startsWith(name)) return;
            key(Qt::Key_Tab);
        }
        expect(false, qPrintable("Tab reaches " + name));
    };
    tabTo("Capitals");
    key(Qt::Key_Space);
    expect(quiz.active() && quiz.game() == QuizModel::Game::Capitals, "a round of capitals");
    ok = save("capitals") && ok;
    for (int i = 0; i < 10 && ok; ++i) {
        const auto options = quiz.options();
        expect(options.size() == 4 && !quiz.answered(), "four answers");
        key(Qt::Key_1 + i % 4, QString::number(1 + i % 4));
        expect(quiz.answered(), "a number answers");
        if (i == 0) ok = save("capitals-answer") && ok;
        key(i % 2 ? Qt::Key_Return : Qt::Key_Space, i % 2 ? "\r" : " ");
    }
    expect(quiz.over(), "the round of capitals ends");
    if (!quiz.missed().isEmpty()) {
        const auto n = quiz.missed().size();
        key(Qt::Key_Return, "\r");           // the button for the missed ones has the focus
        expect(!quiz.over() && quiz.count() == n, "the missed ones again");
    }
    tabTo("Flags");
    key(Qt::Key_Space);
    ok = save("flags") && ok;
    expect(quiz.game() == QuizModel::Game::Flags && !quiz.flag().isEmpty(), "a flag");
    key(Qt::Key_Escape);
    expect(!quiz.active(), "Escape leaves the round");
    tabTo("Find on Map");
    key(Qt::Key_Space);
    for (int i = 0; i < 10 && ok; ++i) {
        tabTo("Zoom to Vicinity");
        key(Qt::Key_Return, "\r");
        expect(app.focusWidget() == map, "the map has the keys");
        for (int z = 0; !steps() && z < 6; ++z) key(Qt::Key_Plus, "+");
        const auto by = steps();
        if (!by) { expect(false, "a place to reach"); break; }
        for (int x = 0; x < std::abs(by->x()); ++x) key(by->x() < 0 ? Qt::Key_Left : Qt::Key_Right);
        for (int y = 0; y < std::abs(by->y()); ++y) key(by->y() < 0 ? Qt::Key_Up : Qt::Key_Down);
        if (i == 0) ok = save("find-keys") && ok;
        key(Qt::Key_Return, "\r");
        expect(quiz.right(), "Enter picks what is in the middle");
        key(Qt::Key_Return, "\r");
    }
    expect(quiz.over() && quiz.score() == 10, "the round on the map ends");
    key(Qt::Key_Escape);

    // ---- Names of towns ----
    type("belgium", Qt::Key_Return);
    ok = save("towns") && ok;
    double slowest = 0;
    for (float zoom = 8; zoom < 1000; zoom *= 1.5f) {
        model.magnify(zoom / model.zoom(), QRectF(map->rect()).center() * d);
        map->grab();                        // draws the map; the second time only the names are new
        QElapsedTimer clock;
        clock.start();
        map->grab();
        slowest = std::max(slowest, double(clock.nsecsElapsed()) / 1e6);
    }
    printf("names on the map: %.1f ms at most\n", slowest);
    model.locate();
    app.processEvents();
    bool town = false;
    for (int y = 100; y < map->height() - 20 && !town; y += 6) for (int x = 100; x < map->width() - 20 && !town; x += 10) {
        const QPointF p(x, y);
        if (map->childAt(x, y)) continue;
        mouse(QEvent::MouseMove, p, Qt::NoButton, Qt::NoButton);
        if (map->cursor().shape() != Qt::PointingHandCursor) continue;
        mouse(QEvent::MouseButtonPress, p, Qt::LeftButton, Qt::LeftButton);
        mouse(QEvent::MouseButtonRelease, p, Qt::LeftButton, Qt::NoButton);
        town = model.town() >= 0;
    }
    expect(town, "the name of a town opens its card");
    ok = save("town") && ok;
    // ---- Streets ----
    auto wait = [&](auto until) {
        QElapsedTimer t;
        for (t.start(); !until() && t.elapsed() < 5000;) app.processEvents(QEventLoop::AllEvents, 20);
        app.processEvents();
        return until();
    };
    auto *makers = [&] { for (auto *l : map->findChildren<QLabel *>()) if (l->openExternalLinks()) return l; return static_cast<QLabel *>(nullptr); }();
    auto afar = [&] { model.magnify(.0001f, {}); app.processEvents(); return !model.details() && !makers->isVisible(); };
    expect(makers && afar(), "no streets from afar");
    type("Andorra la Vella", 0);
    for (int i = 0; i < hits->count(); ++i) if (hits->item(i)->text().contains("La Vella", Qt::CaseInsensitive)) { model.choose(i); break; }
    search->clear();
    model.locate();
    expect(wait([&] { return model.streets() && makers->isVisible() && makers->text().contains("OpenStreetMap"); }), "streets, and who made them");
    ok = save("streets") && ok;
    expect(!model.streetNamesInView().isEmpty(), "names of streets");
    model.magnify(3, QPointF(model.width() / 2.0, model.height() / 2.0));
    expect(model.streets(), "streets stay until there are better ones");
    expect(wait([&] { return !model.detailsLoading(); }), "closer streets");
    wait([t = QElapsedTimer(), started = false]() mutable { if (!started) { t.start(); started = true; } return t.elapsed() > 400; });
    ok = save("streets-near") && ok;
    press("Roads");
    expect(!model.streets() && model.details() && makers->isVisible(), "only shores and water without roads");
    press("Roads");
    expect(model.streets(), "streets come back");
    expect(afar(), "streets go when they are too small");
    // The harbour of Monaco is missing in the outlines of the atlas.
    model.search("Monaco");
    model.choose(0);
    const cg_point harbour{7.4265f, 43.7350f}, rock{7.4245f, 43.7312f};
    auto closer = [&](float zoom) {
        model.magnify(zoom / model.zoom(), QPointF(model.width() / 2.0, model.height() / 2.0));
        model.pan(rock, {});
    };
    closer(20000);
    expect(wait([&] { return model.details() && !model.detailsLoading(); }), "shores");
    ok = save("shores") && ok;
    const int monaco = model.placeAt(model.toScreen(rock));
    expect(model.placeName(monaco) == "Monaco" && model.placeAt(model.toScreen(harbour)) == -1, "the harbour is water");
    const cg_point beausoleil{7.4140f, 43.7371f};
    expect(wait([&] { model.picture(); return model.placeName(model.placeAt(model.toScreen(beausoleil))) == "France"; }), "the town behind Monaco is in France");
    ok = save("borders") && ok;
    expect(afar(), "back to the outlines");
    model.fit();

    // ---- Size of the text ----
    auto *title = [&] {
        QLabel *largest = nullptr;
        for (auto *l : window.findChildren<QLabel *>()) if (l->isVisible() && (!largest || l->font().pointSizeF() > largest->font().pointSizeF())) largest = l;
        return largest;
    }();
    const double before = title->font().pointSizeF(), plain = app.font().pointSizeF();
    // 125 % needs a window of 1200 x 750. On a smaller screen the button stops before.
    const bool roomy = window.screen()->availableSize().height() >= 800;
    press("A+");
    if (roomy) press("A+");
    app.processEvents();
    const double by = roomy ? 1.25 : 1.1;
    expect(qFuzzyCompare(title->font().pointSizeF(), before * by) && qFuzzyCompare(app.font().pointSizeF(), plain * by), "larger text");
    model.search("Bolivia");
    model.choose(0);
    ok = save("larger") && ok;
    press("Capitals");
    ok = save("larger-round") && ok;
    press("End Practice");
    for (int i = 0; i < 6; ++i) for (auto *b : window.findChildren<QPushButton *>()) if (b->text() == "A+" && b->isEnabled()) b->click();
    app.processEvents();
    const QSize room = window.screen()->availableSize();
    expect(window.minimumWidth() <= room.width() && window.minimumHeight() <= room.height(), "never larger than the screen");
    ok = save("largest") && ok;
    press(QString::number(settings.number("text", 0, 80, 200)));
    expect(qFuzzyCompare(app.font().pointSizeF(), plain), "back to 100 %");
    press("A−");

    press("About and Sources");
    app.processEvents();
    auto *about = window.findChild<QMessageBox *>();
    expect(about && about->isVisible(), "the sources are shown");
    if (about) {
        if (!pictures.isEmpty()) about->grab().save(QDir(pictures).filePath("about.png"));
        about->close();
        app.processEvents();
    }

    // ---- What is remembered ----
    press("Water");
    press("Geography");
    quiz.setArea(3);
    press("Flags");
    press("End Practice");
    const QString opening = settings.text("opening");
    expect(!opening.isEmpty(), "the first country is remembered");
    window.resize(1100, 700);
    window.close();
    expect(QFile::exists(settings.file()), "settings are written");
    app.setFont([&] { QFont f = app.font(); f.setPointSizeF(plain); return f; }());
    Settings again(settings.file());
    AtlasModel model2(5);
    QuizModel quiz2(model2, 5);
    MainWindow window2(model2, quiz2, again);
    expect(!model2.water() && model2.roads() && model2.page() == AtlasModel::Page::Geography && quiz2.area() == 3, "switches come back");
    expect(window2.size() == QSize(1100, 700), "the size of the window comes back");
    expect(qFuzzyCompare(app.font().pointSizeF(), plain * .9), "the size of the text comes back");
    app.exit(ok ? 0 : 1);
}
