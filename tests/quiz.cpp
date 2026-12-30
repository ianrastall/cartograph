// Rounds without a window. Usage: quiz_test <atlas folder>
#include "quiz_model.hpp"
#include <QCoreApplication>
#include <QSet>
#include <QTimer>
#include <cstdio>

static int failed;
#define CHECK(x) do { if (!(x)) { ++failed; std::printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
using Game = QuizModel::Game;
using Mark = QuizModel::Mark;

struct Player {
    AtlasModel &m;
    QuizModel &q;
    const cg_place &asked() const { return *cg_place_at(m.atlas(), q.target()); }
    QString right() const { return QString::fromUtf8(q.game() == Game::Capitals ? asked().capital : asked().name); }
    int option(bool good) const {
        const auto all = q.options();
        for (int i = 0; i < all.size(); ++i) if ((all[i].text == right()) == good) return i;
        return -1;
    }
    // Checks the question on the screen and answers it.
    void turn(bool good, const char *continent) {
        CHECK(!q.answered() && !q.over() && q.feedback().isEmpty() && asked().eligible && asked().layer == m.layer());
        CHECK(!continent || qstrcmp(asked().continent, continent) == 0);
        // Nothing may give the answer away.
        CHECK(m.highlighted() == (q.game() == Game::Capitals ? q.target() : -1));
        q.next();
        CHECK(!q.answered());
        const int before = q.score();
        if (q.game() == Game::FindOnMap) {
            CHECK(q.onMap() && q.options().isEmpty() && q.subject() == right());
            q.answer(-1);
            q.choose(0);
            CHECK(!q.answered());
            const cg_layer &l = *cg_layer_at(m.atlas(), m.layer());
            if (!good && l.count < 2) q.showAnswer();
            else q.answer(good ? q.target() : l.first + (q.target() == l.first));
        } else {
            const auto options = q.options();
            QSet<QString> texts;
            for (const auto &o : options) { texts.insert(o.text); CHECK(o.mark == Mark::None && !o.text.isEmpty()); }
            CHECK(options.size() == 4 && texts.size() == 4 && texts.contains(right()));
            CHECK(q.game() == Game::Flags ? q.subject().isEmpty() && !q.flag().isEmpty() : q.subject().startsWith(asked().name));
            q.answer(q.target());
            q.choose(4);
            CHECK(!q.answered());
            q.choose(option(good));
            CHECK(q.options()[option(true)].mark == Mark::Right);
        }
        CHECK(q.answered() && q.right() == good && q.score() == before + good && m.highlighted() == q.target() && !q.feedback().isEmpty());
        q.choose(option(true));
        q.showAnswer();
        CHECK(q.score() == before + good);
        q.next();
    }
    void round(int misses, const char *continent = nullptr) {
        const int n = q.count();
        QSet<int> seen;
        for (int i = 0; i < n; ++i) { CHECK(q.number() == i + 1); seen.insert(q.target()); turn(i >= misses, continent); }
        CHECK(q.over() && seen.size() == n && q.score() == n - std::min(n, misses) && q.missed().size() == std::min(n, misses));
    }
};

static void find(AtlasModel &m, const QString &words) { CHECK(!m.search(words).isEmpty()); m.choose(0); }

static void run(AtlasModel &m) {
    m.resize(1016, 712, 1);
    QuizModel q(m, 7);
    Player p{m, q};
    q.next(); q.review(); q.stop(); q.choose(0); q.answer(0); q.showAnswer();
    CHECK(!q.active() && !m.practice());

    // Every game everywhere in the world
    for (Game g : {Game::FindOnMap, Game::Capitals, Game::Flags}) {
        for (int area = 0; area < q.areas().size(); ++area) {
            q.setArea(area);
            q.start(g);
            CHECK(q.area() == area && q.count() == 10);
            p.round(area % 3, area ? qPrintable(q.areas()[area]) : nullptr);
        }
    }
    // Missed ones come again until none is left.
    q.setArea(0);
    q.start(Game::Flags);
    p.round(3);
    QStringList missed = q.missed();
    q.review();
    CHECK(q.count() == 3);
    p.round(1);
    CHECK(q.missed().size() == 1 && missed.contains(q.missed()[0]));
    q.review();
    p.round(0);
    q.review();
    CHECK(q.over());
    q.again();
    CHECK(q.count() == 10 && q.score() == 0);

    // Giving up counts as a miss, and leaving shows the last place asked.
    q.start(Game::FindOnMap);
    const int last = q.target();
    q.zoomToVicinity();
    CHECK(m.zoom() > 1);
    q.showAnswer();
    CHECK(q.answered() && !q.right() && q.missed().size() == 1);
    q.stop();
    CHECK(!m.practice() && m.selected() == last && m.highlighted() == last);

    // A round before the first answer leaves the chosen place alone, but not a city.
    find(m, "Chicago");
    q.start(Game::FindOnMap);
    CHECK(m.city() < 0);
    q.stop();
    CHECK(m.card().title.startsWith("United States"));

    // In a country
    find(m, "Illinois");
    q.start(Game::Capitals);
    CHECK(q.areas().size() == 8 && q.areas()[0].startsWith("United States") && q.area() == 0 && m.layer() > 0 && q.count() == 10);
    CHECK(q.prompt().contains("centre"));
    p.round(2);
    q.review();
    CHECK(m.layer() > 0 && q.count() == 2);
    q.setArea(3);
    CHECK(m.layer() == 0 && q.areas().size() == 7 && q.areas()[q.area()] == "Asia" && q.active());
    p.round(0, "Asia");
    q.stop();
    find(m, "Illinois");
    q.start(Game::Flags);
    CHECK(m.layer() == 0 && !q.flag().isEmpty());
    q.stop();
    int empty = 0, few = 0;
    for (int i = 1; i < cg_layer_count(m.atlas()); ++i) {
        for (Game g : {Game::FindOnMap, Game::Capitals}) {
            m.select(cg_layer_at(m.atlas(), i)->first, false);
            q.start(g);
            CHECK(m.layer() == i);
            empty += q.count() == 0;
            few += q.count() > 0 && q.count() < 4;
            p.round(1);
            q.stop();
            CHECK(m.layer() == i && !m.practice());
        }
    }
    std::printf("rounds in countries: %d without questions, %d with fewer than four\n", empty, few);

    // Names of cities: only a few
    find(m, "Belgium");
    const auto cities = m.citiesInView();
    CHECK(cities.size() > 3 && cities.size() < 20);
    find(m, "Illinois");
    CHECK(m.layer() > 0);
    m.fit();
    for (int i : m.citiesInView()) CHECK(cg_city_at(m.atlas(), i)->home == cg_city_at(m.atlas(), m.citiesInView().first())->home);
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (argc != 2) return 2;
    AtlasModel model(3);
    QuizModel early(model);
    early.start(Game::Flags);
    CHECK(!early.active());
    QObject::connect(&model, &AtlasModel::opened, &app, [&](bool ok, const QString &) {
        CHECK(ok);
        if (ok) run(model);
        app.exit(failed ? 1 : 0);
    });
    model.open(QString::fromLocal8Bit(argv[1]));
    QTimer::singleShot(40000, &app, [&] { app.exit(2); });
    return app.exec();
}
