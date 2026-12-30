#pragma once
#include <QFont>
#include <QObject>
#include <functional>

// The size of the text, and of everything that has to grow with it. Starts from the size set in Windows.
class TextSize final : public QObject {
    Q_OBJECT
public:
    static constexpr int WindowWidth = 960, WindowHeight = 600;     // that the window needs, at 100 %
    TextSize(int percent, QObject *parent);
    int percent() const { return percent_; }
    bool canChange(int by) const;                           // by: 1 or -1. Larger only while the window fits on the screen
    void change(int by);
    void reset() { set(100); }
    int px(double at100) const;
    QFont font(double by = 1, bool bold = false) const;
    // Runs the rule now and whenever the size changes. What it touches must live as long as this.
    void apply(std::function<void()> rule) { rule(); rules_.append(std::move(rule)); }
signals:
    void changed();
private:
    bool fits(int percent) const;
    double factor(int percent) const;
    void set(int percent);
    QFont base_;
    int percent_ = 0;
    QList<std::function<void()>> rules_;
};
