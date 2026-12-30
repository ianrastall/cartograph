#pragma once
#include "quiz_model.hpp"
#include "settings.hpp"
#include "text_size.hpp"
#include <QWidget>

class MapView;
class PracticePanel;
class QButtonGroup;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QStackedWidget;
class QTextBrowser;

class MainWindow final : public QWidget {
    Q_OBJECT
public:
    MainWindow(AtlasModel &model, QuizModel &quiz, Settings &settings);
protected:
    void closeEvent(QCloseEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    bool eventFilter(QObject *, QEvent *) override;
private:
    QWidget *makeCard();
    void showStreets();
    void makeSizeButtons(QHBoxLayout *bar);
    void about();
    void showCard();
    void showPractice();
    void showGame();
    void showHint(const QString &where = {});
    void showHits();
    void choose(int row);
    void placeOverlays();
    AtlasModel &model_;
    QuizModel &quiz_;
    Settings &settings_;
    TextSize size_;
    MapView *map_;
    QLineEdit *search_;
    QListWidget *hits_;
    QStackedWidget *side_;
    PracticePanel *practice_;
    QButtonGroup *games_;
    QPushButton *random_, *end_, *names_;
    QWidget *zoom_, *layers_;
    QLabel *kicker_, *context_, *flag_, *title_, *subtitle_, *status_, *streets_;
    QPushButton *locate_, *second_, *capital_;
    QWidget *pages_;
    QTextBrowser *facts_;
};
