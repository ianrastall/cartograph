#include "practice_panel.hpp"
#include "theme.hpp"
#include <QAccessible>
#include <QComboBox>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>

// Buttons do not break lines by themselves.
static QString broken(const QString &text, const QFontMetrics &metrics, int width) {
    QString out, line;
    for (const QString &word : text.split(' ')) {
        const QString longer = line.isEmpty() ? word : line + ' ' + word;
        if (!line.isEmpty() && metrics.horizontalAdvance(longer) > width) { out += line + '\n'; line = word; }
        else line = longer;
    }
    return (out + line).replace('&', "&&");
}

PracticePanel::PracticePanel(QuizModel &quiz, TextSize &size, QWidget *parent) : QWidget(parent), quiz_(quiz), size_(size) {
    size_.apply([this] { setFixedWidth(size_.px(390)); });
    auto words = [this](QVBoxLayout *in, double by = 1, bool bold = false) {
        auto *l = new QLabel;
        size_.apply([=, this] { l->setFont(size_.font(by, bold)); });
        l->setWordWrap(true);
        l->setTextFormat(Qt::PlainText);
        in->addWidget(l);
        return l;
    };
    auto button = [this](QVBoxLayout *in, const QString &text) {
        auto *b = new QPushButton(text);
        size_.apply([=, this] { b->setMinimumHeight(size_.px(40)); });
        b->setAutoDefault(true);            // Enter presses it too
        in->addWidget(b);
        return b;
    };
    setFocusPolicy(Qt::ClickFocus);
    auto *all = new QVBoxLayout(this);
    all->setContentsMargins(22, 14, 22, 14);
    all->setSpacing(12);
    auto *where = new QHBoxLayout;
    auto *name = new QLabel(tr("&Where"));
    area_ = new QComboBox;
    size_.apply([this] { area_->setMinimumHeight(size_.px(34)); });
    area_->setMaxVisibleItems(12);
    name->setBuddy(area_);
    where->addWidget(name);
    where->addWidget(area_, 1);
    all->addLayout(where);

    question_ = new QWidget;
    auto *q = new QVBoxLayout(question_);
    q->setContentsMargins(0, 0, 0, 0);
    q->setSpacing(8);
    count_ = words(q);
    progress_ = new QProgressBar;
    progress_->setTextVisible(false);
    progress_->setFixedHeight(6);
    q->addWidget(progress_);
    q->addSpacing(8);
    prompt_ = words(q, 1.15);
    subject_ = words(q, 1.8, true);
    flag_ = new QLabel;
    size_.apply([this] { flag_->setFixedHeight(size_.px(130)); });
    flag_->setAccessibleName(tr("A flag"));
    q->addWidget(flag_);
    q->addSpacing(6);
    hint_ = words(q);
    hint_->setText(tr("Small places are easier to hit after zooming in."));
    vicinity_ = button(q, tr("&Zoom to Vicinity"));
    for (int i = 0; i < 4; ++i) {
        options_.append(button(q, {}));
        connect(options_[i], &QPushButton::clicked, &quiz_, [this, i] { quiz_.choose(i); });
    }
    feedback_ = words(q, 1.15, true);
    q->addStretch(1);
    answer_ = button(q, tr("&Show Answer"));
    next_ = button(q, {});
    all->addWidget(question_, 1);

    result_ = new QWidget;
    auto *r = new QVBoxLayout(result_);
    r->setContentsMargins(0, 10, 0, 0);
    r->setSpacing(10);
    verdict_ = words(r, 1.8, true);
    score_ = words(r, 1.3, true);
    missed_ = words(r);
    review_ = button(r, {});
    again_ = button(r, tr("Play &Another Round"));
    auto *back = button(r, tr("&Return to Atlas"));
    r->addStretch(1);
    all->addWidget(result_, 1);

    connect(area_, &QComboBox::activated, &quiz_, [this](int i) { setFocus(); quiz_.setArea(i); });
    connect(vicinity_, &QPushButton::clicked, &quiz_, [this] { quiz_.zoomToVicinity(); emit mapWanted(); });
    connect(answer_, &QPushButton::clicked, &quiz_, &QuizModel::showAnswer);
    connect(next_, &QPushButton::clicked, &quiz_, &QuizModel::next);
    connect(review_, &QPushButton::clicked, &quiz_, &QuizModel::review);
    connect(again_, &QPushButton::clicked, &quiz_, &QuizModel::again);
    connect(back, &QPushButton::clicked, &quiz_, &QuizModel::stop);
}

void PracticePanel::refresh() {
    area_->clear();
    area_->addItems(quiz_.areas());
    area_->setCurrentIndex(quiz_.area());
    question_->setVisible(!quiz_.over());
    result_->setVisible(quiz_.over());
    if (quiz_.over()) showResult(); else showQuestion();
}

void PracticePanel::showQuestion() {
    const bool answered = quiz_.answered();
    count_->setText(tr("Question %1 of %2   ·   %3 correct").arg(quiz_.number()).arg(quiz_.count()).arg(quiz_.score()));
    progress_->setRange(0, quiz_.count());
    progress_->setValue(quiz_.number() - 1 + answered);
    prompt_->setText(quiz_.prompt());
    subject_->setText(quiz_.subject());
    subject_->setVisible(!quiz_.subject().isEmpty());
    const QString file = quiz_.flag();
    flag_->setVisible(!file.isEmpty());
    if (!file.isEmpty()) {
        const qreal d = devicePixelRatioF();
        QPixmap flag = QPixmap(file).scaled((QSizeF(size_.px(200), size_.px(130)) * d).toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
        flag.setDevicePixelRatio(d);
        flag_->setPixmap(flag);
    }
    hint_->setVisible(quiz_.onMap());
    vicinity_->setVisible(quiz_.onMap());
    const auto options = quiz_.options();
    for (int i = 0; i < options_.size(); ++i) {
        QPushButton *b = options_[i];
        b->setVisible(i < options.size());
        if (i >= options.size()) continue;
        const auto mark = options[i].mark;
        b->setText(QString::number(i + 1) + "   " + broken(options[i].text, b->fontMetrics(), size_.px(280)) +
                   (mark == QuizModel::Mark::Right ? "   ✓" : mark == QuizModel::Mark::Wrong ? "   ✗" : ""));
        tint(b, mark == QuizModel::Mark::Right ? QColor("#125240") : mark == QuizModel::Mark::Wrong ? QColor("#7a2c25") : QColor());
        // An answered question stays to be read, but there is nothing to press.
        b->setAttribute(Qt::WA_TransparentForMouseEvents, answered);
        b->setFocusPolicy(answered ? Qt::NoFocus : Qt::StrongFocus);
    }
    feedback_->setText(quiz_.feedback());
    answer_->setVisible(!answered);
    next_->setVisible(answered);
    next_->setText(quiz_.number() == quiz_.count() ? tr("See &Results") : tr("&Next Question"));
    if (answered) next_->setFocus();
    else if (quiz_.onMap()) emit mapWanted();
    else setFocus();                        // the number keys work, and Space presses nothing by accident
    QAccessibleAnnouncementEvent said(this, answered ? quiz_.feedback() : quiz_.prompt() + " " + quiz_.subject());
    QAccessible::updateAccessibility(&said);
}

void PracticePanel::showResult() {
    const QStringList missed = quiz_.missed();
    const bool none = quiz_.count() == 0;
    verdict_->setText(none ? tr("No questions here") : missed.isEmpty() ? tr("All correct!") : tr("Round complete"));
    score_->setText(none ? tr("Choose another area above, or another game.") : tr("%1 of %2 correct").arg(quiz_.score()).arg(quiz_.count()));
    missed_->setText(tr("Missed: %1").arg(missed.join(", ")));
    missed_->setVisible(!missed.isEmpty());
    review_->setText(tr("Practise the &Missed Places (%1)").arg(missed.size()));
    review_->setVisible(!missed.isEmpty());
    again_->setVisible(!none);
    if (!missed.isEmpty()) review_->setFocus(); else if (!none) again_->setFocus(); else area_->setFocus();
}
