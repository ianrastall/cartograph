#pragma once
#include "atlas_model.hpp"

// A round of up to ten questions about places. Shows on the map what a question allows.
class QuizModel final : public QObject {
    Q_OBJECT
public:
    enum class Game { FindOnMap, Capitals, Flags };
    enum class Mark { None, Right, Wrong };
    struct Option { QString text; Mark mark; };

    explicit QuizModel(AtlasModel &atlas, quint32 seed = QRandomGenerator::global()->generate());

    void start(Game game);                                  // in the country whose divisions are open, or in area()
    void again() { start(game_); }
    void review();                                          // the places missed in the round that has ended
    void stop();
    bool active() const { return active_; }
    Game game() const { return game_; }

    QStringList areas() const;                              // the open country, if any, then the world and its parts
    int area() const { return inside() ? 0 : area_; }
    int part() const { return area_; }                      // of the world, also while a country is open
    void setArea(int index);

    // The question
    int number() const { return index_ + 1; }
    int count() const { return int(questions_.size()); }
    int score() const { return score_; }
    int target() const { return index_ < questions_.size() ? questions_.at(index_) : -1; }
    bool over() const { return active_ && target() < 0; }
    bool answered() const { return answered_; }
    bool right() const { return answered_ && picked_ == target(); }
    bool onMap() const { return active_ && !over() && !answered_ && game_ == Game::FindOnMap; }   // waits for a click
    QString prompt() const;
    QString subject() const;                                // the place asked about; empty for a flag
    QString flag() const;
    QList<Option> options() const;
    QString feedback() const;
    QStringList missed() const;

    void answer(int place);                                 // on the map; -1: beyond any place, not an answer
    void choose(int option);
    void showAnswer();
    void next();
    void zoomToVicinity();

signals:
    void changed();
private:
    bool inside() const { return atlas_.layer() != 0; }
    QString label(int place) const;
    void begin(QList<int> from);
    void ask();
    void settle(int place);

    AtlasModel &atlas_;
    QRandomGenerator dice_;
    Game game_ = Game::FindOnMap;
    QList<int> pool_, questions_, options_, misses_;
    int area_ = 0, index_ = 0, score_ = 0, picked_ = -1;
    bool active_ = false, answered_ = false;
};
