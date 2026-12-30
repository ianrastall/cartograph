#pragma once
#include "cartograph.h"
#include <QObject>
#include <QRectF>
#include <QThreadPool>
#include <QTimer>
#include <atomic>
#include <memory>

// Reads the streets of the view in the background, once the map has come to rest. What was read stays until there is better.
class StreetLoader final : public QObject {
    Q_OBJECT
public:
    StreetLoader();
    ~StreetLoader() override;
    void open(const QString &atlas, const QString &folder);
    void show(const QRectF &view);                          // west, -north, width, height in degrees; empty: none wanted
    const cg_streets *streets() const;                      // that suit the view, or null
    bool busy() const { return maps_ && !view_.isEmpty() && view_ != done_; }
signals:
    void changed();                                         // by itself, not by show()
private:
    struct CloseMaps { void operator()(cg_maps *m) const { cg_maps_close(m); } };
    struct CloseStreets { void operator()(cg_streets *s) const { cg_streets_close(s); } };
    using Stop = std::shared_ptr<std::atomic<bool>>;
    void cancel() { if (stop_) *stop_ = true; stop_.reset(); patience_.stop(); first_.reset(); }
    void read();
    void take(const std::shared_ptr<cg_streets> &found, const QRectF &view);
    std::shared_ptr<cg_maps> maps_;                         // used by the worker alone, once it is open
    std::shared_ptr<cg_streets> streets_;
    QRectF view_, done_, held_;                             // wanted, last read, and what streets_ covers
    std::shared_ptr<cg_streets> first_;                     // without exact borders yet
    QRectF first_view_;
    QTimer rest_, patience_;
    Stop stop_;
    QThreadPool worker_;
};
