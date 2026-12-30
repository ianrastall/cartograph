// What the window relies on, without a window. Usage: atlas_test <atlas folder>
#include "atlas_model.hpp"
#include <QCoreApplication>
#include <QTimer>
#include <cstdio>

static int failed;
#define CHECK(x) do { if (!(x)) { ++failed; std::printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

static QString row(const AtlasModel::Card &c, const QString &title) {
    for (const auto &r : c.rows) if (r.title == title) return r.body;
    return {};
}
static void find(AtlasModel &m, const QString &words) { CHECK(!m.search(words).isEmpty()); m.choose(0); }

static void run(AtlasModel &m) {
    int maps = 0, cards = 0;
    QObject::connect(&m, &AtlasModel::mapChanged, [&] { ++maps; });
    QObject::connect(&m, &AtlasModel::cardChanged, [&] { ++cards; });
    // A random country is open before there is a window, and is fitted into it once there is one.
    const int first = m.selected();
    CHECK(first >= 0 && cg_place_at(m.atlas(), first)->eligible && m.layer() == 0 && !m.picture());
    m.resize(1016, 712, 1);
    CHECK(maps == 1 && m.zoom() > 1 && m.picture() && m.picture()[0] >> 24 == 0xff);
    const cg_place &p = *cg_place_at(m.atlas(), first);
    const cg_path &r = p.rings[p.focus];
    const QPointF middle = m.toScreen({(r.left + r.right) / 2, (r.bottom + r.top) / 2});
    CHECK(std::abs(middle.x() - 508) < 1 && std::abs(middle.y() - 356) < 1);
    m.random();
    CHECK(m.selected() != first && cards == 1);

    find(m, "Brazil");
    auto c = m.card();
    CHECK(c.title == "Brazil" && c.context == "South America" && c.subtitle.contains("Bras") && c.divisions == 27 && !c.flag.isEmpty());
    CHECK(!row(c, "Population").isEmpty() && row(c, "Capital").isEmpty());
    CHECK(m.placeAt(m.toScreen({-47.88f, -15.79f})) == m.selected());
    m.setPage(AtlasModel::Page::Geography);
    CHECK(row(m.card(), "Shared borders").contains("Argentina") && row(m.card(), "Capital coordinates").contains("S"));
    m.setPage(AtlasModel::Page::Full);
    CHECK(m.card().rows.size() > 12);
    m.setPage(AtlasModel::Page::Essentials);

    m.openDivisions();
    c = m.card();
    CHECK(m.layer() > 0 && c.inside && c.context == "Brazil" && c.divisions == 0);
    m.random();
    CHECK(m.layer() > 0);
    m.backToCountry();
    CHECK(m.layer() == 0 && m.card().title == "Brazil");

    find(m, "Illinois");
    CHECK(m.card().subtitle.contains("Springfield") && m.layer() > 0);
    find(m, "Chicago");
    c = m.card();
    CHECK(c.city && c.title == "Chicago" && c.kicker == "CITY" && c.context.startsWith("United States") && m.layer() == 0);
    CHECK(row(c, "Region") == "Illinois" && row(c, "Coordinates").endsWith("W") && row(c, "Other large cities").contains("Los Angeles"));
    m.backToCountry();
    CHECK(!m.card().city);
    // A click on a name leaves the map where it is.
    const float zoom = m.zoom();
    const cg_point center = m.center();
    m.magnify(1.5f, {300, 300});
    const float closer = m.zoom();
    m.selectCity(m.capitalOf(m.selected()), false);
    CHECK(m.zoom() == closer && closer > zoom && m.card().kicker == "CAPITAL" && m.card().title.startsWith("Washington"));
    m.pan(center, {});

    // A drag moves what was under the pointer along with it.
    m.fit();
    CHECK(m.zoom() == 1);
    m.magnify(4, {300, 300});
    const cg_point under = m.toGeo({400, 300});
    m.pan(m.center(), {50, -20});
    const cg_point now = m.toGeo({450, 280});
    CHECK(std::abs(under.x - now.x) < .01 && std::abs(under.y - now.y) < .01);
    const int before = m.selected();
    m.fit();
    m.selectAt({1, 1});                              // the sea, or beyond the map
    CHECK(m.selected() == before);
    maps = 0;
    m.setWater(true);
    CHECK(maps == 0);
    m.setWater(false);
    CHECK(maps == 1);
    CHECK(m.search("  ").isEmpty() && m.search("xyzzyx").isEmpty());
    m.choose(3);
    CHECK(m.selected() == before);
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (argc != 2) return 2;
    AtlasModel model(3), missing;
    QObject::connect(&missing, &AtlasModel::opened, &app, [&](bool ok, const QString &trouble) {
        CHECK(!ok && !missing.ready() && trouble.contains("atlas.bin") && missing.card().title.isEmpty());
        missing.random();
        missing.fit();
        missing.resize(100, 100, 1);
        CHECK(!missing.picture() && missing.search("Rome").isEmpty());
        model.open(QString::fromLocal8Bit(argv[1]));
    });
    QObject::connect(&model, &AtlasModel::opened, &app, [&](bool ok, const QString &) {
        CHECK(ok);
        if (ok) run(model);
        app.exit(failed ? 1 : 0);
    });
    missing.open("no such folder");
    // Closed while it is still reading
    { AtlasModel gone; gone.open(QString::fromLocal8Bit(argv[1])); }
    QTimer::singleShot(40000, &app, [&] { app.exit(2); });
    return app.exec();
}
