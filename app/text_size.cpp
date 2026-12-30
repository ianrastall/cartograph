#include "text_size.hpp"
#include <QApplication>
#include <QFontInfo>
#include <QScreen>
#include <QToolTip>
#include <algorithm>
#include <iterator>

static constexpr int Steps[] = {80, 90, 100, 110, 125, 150, 175, 200};

static int step(int percent) {
    return int(std::find(std::begin(Steps), std::end(Steps), percent) - std::begin(Steps));
}

TextSize::TextSize(int percent, QObject *parent) : QObject(parent), base_(QApplication::font()) {
    int i = step(percent);
    if (i == int(std::size(Steps))) i = step(100);
    while (Steps[i] > 100 && !fits(Steps[i])) --i;          // the screen may be a smaller one now
    set(Steps[i]);
}

// 9 points is what Windows uses unless its own text size was changed.
double TextSize::factor(int percent) const { return percent / 100.0 * QFontInfo(base_).pointSizeF() / 9; }
int TextSize::px(double at100) const { return qRound(at100 * factor(percent_)); }

QFont TextSize::font(double by, bool bold) const {
    QFont f = base_;
    f.setPointSizeF(QFontInfo(base_).pointSizeF() * percent_ / 100 * by);
    f.setBold(bold);
    return f;
}

bool TextSize::fits(int percent) const {
    const QScreen *screen = QGuiApplication::primaryScreen();
    if (!screen) return percent <= 100;
    const QSize room = screen->availableSize();
    return WindowWidth * factor(percent) <= room.width() && WindowHeight * factor(percent) <= room.height() - 32;   // the title bar
}
bool TextSize::canChange(int by) const {
    const int i = step(percent_) + by;
    return i >= 0 && i < int(std::size(Steps)) && (by < 0 || Steps[i] <= 100 || fits(Steps[i]));
}
void TextSize::change(int by) { if (canChange(by)) set(Steps[step(percent_) + by]); }

void TextSize::set(int percent) {
    if (percent == percent_) return;
    percent_ = percent;
    QApplication::setFont(font());
    QToolTip::setFont(font());
    for (const auto &rule : rules_) rule();
    emit changed();
}
