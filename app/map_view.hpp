#pragma once
#include "quiz_model.hpp"
#include <QWidget>

// Shows the picture of the map with its names, and passes the mouse on to the model.
class MapView final : public QWidget {
    Q_OBJECT
public:
    MapView(AtlasModel &model, QuizModel &quiz, QWidget *parent = nullptr);
    bool labels() const { return labels_; }
    void setLabels(bool on) { labels_ = on; update(); }
signals:
    void pointed(const QString &where);
protected:
    bool eventFilter(QObject *, QEvent *) override;
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void leaveEvent(QEvent *) override;
    void focusInEvent(QFocusEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
private:
    void names(QPainter &painter);
    void mark(QPainter &painter, cg_point at, const QString &name, QList<QRectF> &taken);
    void towns(QPainter &painter, const QString &marked, QList<QRectF> &taken);
    void streets(QPainter &painter, QList<QRectF> &taken);
    int townAt(QPointF p) const;
    void click(QPointF p);
    qreal textScale() const { return fontMetrics().height() / 16.0; }
    QPointF pixels(QPointF p) const { return p * devicePixelRatioF(); }
    AtlasModel &model_;
    QuizModel &quiz_;
    struct TownLabel { QRectF box; int town; };
    QList<TownLabel> towns_;                // to be clicked
    bool labels_ = true, pressed_ = false, moved_ = false, frame_ = false;    // frame: used with the keyboard
    QPointF from_;
    cg_point center_{};
};
