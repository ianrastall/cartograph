#pragma once
#include "quiz_model.hpp"
#include "text_size.hpp"
#include <QWidget>

class QComboBox;
class QLabel;
class QProgressBar;
class QPushButton;

// The question beside the map, its answers, and how the round went.
class PracticePanel final : public QWidget {
    Q_OBJECT
public:
    PracticePanel(QuizModel &quiz, TextSize &size, QWidget *parent = nullptr);
    void refresh();
signals:
    void mapWanted();                       // the next answer is given there
private:
    void showQuestion();
    void showResult();
    QuizModel &quiz_;
    TextSize &size_;
    QComboBox *area_;
    QWidget *question_, *result_;
    QLabel *count_, *prompt_, *subject_, *flag_, *hint_, *feedback_;
    QLabel *verdict_, *score_, *missed_;
    QProgressBar *progress_;
    QPushButton *vicinity_, *answer_, *next_, *review_, *again_;
    QList<QPushButton *> options_;
};
