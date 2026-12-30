#include "street_loader.hpp"
#include <utility>

StreetLoader::StreetLoader() {
    worker_.setMaxThreadCount(1);
    rest_.setSingleShot(true);
    rest_.setInterval(150);
    connect(&rest_, &QTimer::timeout, this, &StreetLoader::read);
    // Exact borders usually follow at once. Only if not, the rest is shown before.
    patience_.setSingleShot(true);
    patience_.setInterval(100);
    connect(&patience_, &QTimer::timeout, this, [this] { if (first_) take(std::exchange(first_, nullptr), first_view_); });
}
StreetLoader::~StreetLoader() {
    cancel();
    worker_.waitForDone();
}

void StreetLoader::open(const QString &atlas, const QString &folder) {
    if (folder.isEmpty() || maps_) return;
    // A folder on a sleeping drive may take a while. Whether anything is in it shows when a region is wanted.
    worker_.start([this, atlas = atlas.toUtf8(), folder = folder.toUtf8()] {
        cg_maps *m = nullptr;
        cg_maps_open(atlas.constData(), folder.constData(), &m);
        auto owned = std::shared_ptr<cg_maps>(m, CloseMaps{});
        QMetaObject::invokeMethod(this, [this, owned] {
            if (!owned || maps_) return;
            maps_ = owned;
            if (!view_.isEmpty()) rest_.start();
            emit changed();
        }, Qt::QueuedConnection);
    });
}

void StreetLoader::show(const QRectF &view) {
    if (view == view_) return;
    view_ = view;
    cancel();
    if (view.isEmpty()) {
        rest_.stop();
        streets_.reset();
        done_ = held_ = {};
    } else if (maps_) rest_.start();
}

const cg_streets *StreetLoader::streets() const {
    // Those of another place, or of a small part of the view, would only hide the roads of the overview.
    const bool suits = held_.contains(view_.center()) && held_.width() * 3 > view_.width();
    return suits && cg_streets_parts(streets_.get()) > 0 ? streets_.get() : nullptr;
}

void StreetLoader::take(const std::shared_ptr<cg_streets> &found, const QRectF &view) {
    streets_ = found;
    held_ = view;
    emit changed();
}
void StreetLoader::read() {
    if (!maps_ || view_.isEmpty()) return;
    cancel();
    stop_ = std::make_shared<std::atomic<bool>>(false);
    worker_.start([this, stop = stop_, view = view_, maps = maps_.get()] {
        cg_streets *s = nullptr;
        const auto stopped = [](void *with) { return static_cast<std::atomic<bool> *>(with)->load(); };
        // Longitude and latitude are floats in the core, so the view arrives as it was.
        cg_maps_streets(maps, {float(view.left()), float(-view.top())}, {float(view.right()), float(-view.bottom())},
            stopped, stop.get(), &s);
        const auto streets = std::shared_ptr<cg_streets>(s, CloseStreets{});
        auto show = [this, stop, view](const std::shared_ptr<cg_streets> &found, bool last) {
            QMetaObject::invokeMethod(this, [this, stop, view, found, last] {
                if (*stop) return;
                if (last) {
                    patience_.stop();
                    first_.reset();
                    done_ = view;
                    take(found, view);
                } else {
                    first_ = found;
                    first_view_ = view;
                    patience_.start();
                }
            }, Qt::QueuedConnection);
        };
        // Exact borders need a look at the surroundings, which may take as long again.
        const bool more = cg_streets_parts(s) > 0;
        show(streets, !more);
        if (!more) return;
        cg_streets *better = nullptr;
        cg_maps_borders(maps, s, stopped, stop.get(), &better);
        show(better ? std::shared_ptr<cg_streets>(better, CloseStreets{}) : streets, true);
    });
}
