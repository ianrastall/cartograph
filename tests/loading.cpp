// Streets arrive in the background, suit the view and go again. Usage: loading_test <atlas> <regions>
#include "atlas_model.hpp"
#include "offline_maps.hpp"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>

static int failed;
#define CHECK(x) do { if (!(x)) { ++failed; std::printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

static bool wait(auto until, int most = 5000) {
    QElapsedTimer t;
    for (t.start(); !until() && t.elapsed() < most;) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    return until();
}
static void go(AtlasModel &m, float zoom) { m.magnify(zoom / m.zoom(), {m.width() / 2.0, m.height() / 2.0}); }

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (argc != 3) return 2;
    const QString atlas = argv[1], maps = argv[2];
    auto andorra = [](AtlasModel &m) { CHECK(!m.search("Andorra").isEmpty()); m.choose(0); };
    {
        AtlasModel m(1);
        m.resize(640, 480, 1);
        m.openStreets(atlas, maps);
        m.open(atlas);
        CHECK(wait([&] { return m.ready(); }));
        andorra(m);
        go(m, 300);
        CHECK(!m.streets() && m.detailsLoading());
        CHECK(wait([&] { return m.streets() != nullptr; }) && !m.detailsLoading());
        // A drag keeps them; a view elsewhere, or of far more, does not.
        const cg_streets *first = m.streets();
        m.pan(m.center(), {60, 40});
        CHECK(m.streets() == first);
        m.pan(m.center(), {4000, 0});
        CHECK(!m.streets());
        CHECK(wait([&] { return !m.detailsLoading(); }) && !m.streets());        // the sea has none
        andorra(m);
        go(m, 2300);
        CHECK(wait([&] { return m.streets() != nullptr; }));
        go(m, 519);
        CHECK(!m.streets());
        CHECK(wait([&] { return m.streets() != nullptr; }));
        // Shores and water stay without the roads.
        m.setRoads(false);
        CHECK(!m.streets() && m.details() && m.streetNamesInView().isEmpty());
        m.setRoads(true);
        CHECK(m.streets() != nullptr);
        go(m, 60);
        CHECK(!m.streets() && !m.detailsLoading());
        // Many views in a row: only the last one counts.
        for (int i = 0; i < 40; ++i) { go(m, 300 + float(i) * 50); wait([] { return false; }, i % 8 ? 1 : 170); }
        CHECK(wait([&] { return m.streets() && !m.detailsLoading(); }));
    }
    // Leaving at any moment
    for (int i = 0; i < 8; ++i) {
        AtlasModel m(1);
        m.resize(640, 480, 1);
        m.openStreets(atlas, maps);
        m.open(atlas);
        if (i > 3) { wait([&] { return m.ready(); }); andorra(m); go(m, 2300); wait([] { return false; }, 145 + i * 3); }
    }
    // Without any maps, or with a folder that is gone
    for (const QString &none : {QString(), QString("Q:/no such folder")}) {
        AtlasModel m(1);
        m.resize(640, 480, 1);
        m.openStreets(atlas, none);
        m.open(atlas);
        CHECK(wait([&] { return m.ready(); }));
        andorra(m);
        go(m, 300);
        CHECK(wait([&] { return !m.detailsLoading(); }) && !m.streets() && m.picture());
    }
    // Where the regions are
    QTemporaryDir folder;
    const QString file = folder.filePath("settings.json");
    auto given = [&](const QByteArray &json) {
        QFile f(file);
        CHECK(f.open(QFile::WriteOnly) && f.write(json) == json.size());
        f.close();
        return offlineMapsFolder(file);
    };
    CHECK(given(R"({"Version":1,"MapFolder":"G:\\Maps"})") == "G:/Maps");
    CHECK(given(R"({"MapFolder":""})") == folder.filePath("Maps") && given("not JSON") == folder.filePath("Maps"));
    CHECK(given(R"({"MapFolder":"\\\\server\\maps"})").isEmpty() && given(R"({"MapFolder":"maps"})").isEmpty());
    CHECK(offlineMapsFolder(folder.filePath("none.json")).isEmpty());
    std::printf("%d failed\n", failed);
    return failed ? 1 : 0;
}
