#include "quiz_model.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

static constexpr int Length = 10;
static const char *const Areas[] = {"World", "Africa", "Asia", "Europe", "North America", "Oceania", "South America"};

QuizModel::QuizModel(AtlasModel &atlas, quint32 seed) : atlas_(atlas), dice_(seed) {}

QString QuizModel::label(int i) const {
    const cg_place *p = cg_place_at(atlas_.atlas(), i);
    return p ? QString::fromUtf8(game_ == Game::Capitals ? p->capital : p->name) : QString();
}

// ---- The round ----

void QuizModel::start(Game game) {
    if (!atlas_.ready()) return;
    game_ = game;
    if (game == Game::Flags && inside()) atlas_.backToCountry();       // divisions have no flags here
    pool_.clear();
    const cg_layer &l = *cg_layer_at(atlas_.atlas(), atlas_.layer());
    for (int i = l.first; i < l.first + l.count; ++i) {
        const cg_place &p = *cg_place_at(atlas_.atlas(), i);
        if (p.eligible && (inside() || area_ == 0 || qstrcmp(p.continent, Areas[area_]) == 0) &&
            (game != Game::Capitals || *p.capital) && (game != Game::Flags || !atlas_.flagFile(i).isEmpty())) pool_.append(i);
    }
    begin(pool_);
}
void QuizModel::review() { if (over() && !misses_.isEmpty()) begin(misses_); }

void QuizModel::begin(QList<int> from) {
    std::shuffle(from.begin(), from.end(), dice_);
    questions_ = from.first(std::min<qsizetype>(Length, from.size()));
    misses_.clear();
    index_ = score_ = 0;
    active_ = true;
    atlas_.setPractice(true);
    ask();
}

void QuizModel::stop() {
    if (!active_) return;
    // Back to the place that was asked last, if its answer has been seen.
    const int last = answered_ ? target() : index_ > 0 ? questions_.at(index_ - 1) : -1;
    active_ = answered_ = false;
    atlas_.setPractice(false);
    if (last >= 0) atlas_.select(last, true); else atlas_.locate();
    emit changed();
}

QStringList QuizModel::areas() const {
    QStringList all;
    if (inside()) all.append(QString::fromUtf8(cg_layer_at(atlas_.atlas(), atlas_.layer())->country));
    for (const char *a : Areas) all.append(tr(a));
    return all;
}
void QuizModel::setArea(int i) {
    if (i == area() || i < 0 || i >= areas().size()) return;
    if (inside()) { atlas_.backToCountry(); --i; }
    area_ = i;
    if (active_) again();
}

// ---- A question ----

// Roughly how far apart, squared, in degrees of latitude
static double distance(const cg_place &a, const cg_place &b) {
    const cg_path &p = a.rings[a.focus], &q = b.rings[b.focus];
    const double ax = (p.left + p.right) / 2, ay = (p.bottom + p.top) / 2, bx = (q.left + q.right) / 2, by = (q.bottom + q.top) / 2;
    const double across = std::abs(ax - bx), dx = std::min(across, 360 - across) * std::cos((ay + by) * std::numbers::pi / 360);
    return dx * dx + (ay - by) * (ay - by);
}

void QuizModel::ask() {
    answered_ = false;
    picked_ = -1;
    options_.clear();
    const int asked = target();
    atlas_.point(game_ == Game::Capitals ? asked : -1);
    if (asked >= 0 && game_ == Game::Capitals) atlas_.fitPlace(asked, 2.1f); else atlas_.fit();
    if (asked >= 0 && game_ != Game::FindOnMap) {
        // Three wrong answers out of the eight nearest places, or from anywhere if there are too few
        QStringList used{label(asked)};
        auto add = [&](const QList<int> &from, qsizetype limit) {
            QList<int> found;
            for (int i : from) {
                if (found.size() == limit) break;
                if (label(i).isEmpty() || used.contains(label(i))) continue;
                used.append(label(i));
                found.append(i);
            }
            return found;
        };
        const cg_atlas *a = atlas_.atlas();
        QList<int> near = pool_;
        std::stable_sort(near.begin(), near.end(), [&](int x, int y) {
            return distance(*cg_place_at(a, asked), *cg_place_at(a, x)) < distance(*cg_place_at(a, asked), *cg_place_at(a, y));
        });
        options_ = add(near, 8);
        std::shuffle(options_.begin(), options_.end(), dice_);
        options_ = options_.first(std::min<qsizetype>(3, options_.size()));
        if (options_.size() < 3) {
            used = {label(asked)};
            for (int i : options_) used.append(label(i));
            QList<int> any;
            for (int i = 0; i < cg_layer_at(a, 0)->count; ++i) if (cg_place_at(a, i)->eligible) any.append(i);
            std::shuffle(any.begin(), any.end(), dice_);
            options_ += add(any, 3 - options_.size());
        }
        options_.append(asked);
        std::shuffle(options_.begin(), options_.end(), dice_);
    }
    emit changed();
}

void QuizModel::settle(int place) {
    picked_ = place;
    answered_ = true;
    if (right()) ++score_; else misses_.append(target());
    atlas_.point(target(), game_ == Game::FindOnMap && !right() ? place : -1);
    atlas_.fitPlace(target(), 2.2f);
    emit changed();
}
void QuizModel::answer(int place) { if (onMap() && place >= 0) settle(place); }
void QuizModel::choose(int i) { if (active_ && !answered_ && i >= 0 && i < options_.size()) settle(options_.at(i)); }
void QuizModel::showAnswer() { if (active_ && !answered_ && !over()) settle(-1); }
void QuizModel::next() {
    if (!active_ || !answered_) return;
    ++index_;
    ask();
}
void QuizModel::zoomToVicinity() { if (onMap()) atlas_.fitPlace(target(), 5); }

// ---- In words ----

QString QuizModel::prompt() const {
    if (game_ == Game::Flags) return tr("Whose flag is this?");
    if (game_ == Game::FindOnMap) return tr("Click this place on the map:");
    return inside() ? tr("Which city is the centre of") : tr("What is the capital of");
}
QString QuizModel::subject() const {
    if (target() < 0 || game_ == Game::Flags) return {};
    return atlas_.placeName(target()) + (game_ == Game::Capitals ? "?" : "");
}
QString QuizModel::flag() const { return game_ == Game::Flags ? atlas_.flagFile(target()) : QString(); }

QList<QuizModel::Option> QuizModel::options() const {
    QList<Option> all;
    for (int i : options_) all.append({label(i), !answered_ ? Mark::None : i == target() ? Mark::Right : i == picked_ ? Mark::Wrong : Mark::None});
    return all;
}
QString QuizModel::feedback() const {
    if (!answered_) return {};
    if (right()) return tr("Correct!");
    if (game_ == Game::FindOnMap) return picked_ < 0 ? tr("Here it is.") : tr("You clicked %1. %2 is shown on the map.").arg(label(picked_), label(target()));
    return (picked_ < 0 ? tr("The answer is %1.") : tr("Not quite. The answer is %1.")).arg(label(target()));
}
QStringList QuizModel::missed() const {
    QStringList all;
    for (int i : misses_) all.append(atlas_.placeName(i));
    return all;
}
