#include "atlas_model.hpp"
#include <QFile>
#include <QLocale>
#include <algorithm>

static QString text(const char *s) { return QString::fromUtf8(s); }
static const cg_path &focusOf(const cg_place &p) { return p.rings[p.focus]; }

AtlasModel::AtlasModel(quint32 seed) : chart_(cg_chart_create()), dice_(seed) {
    Q_CHECK_PTR(chart_.get());
    worker_.setMaxThreadCount(1);
}
AtlasModel::~AtlasModel() { worker_.waitForDone(); }

void AtlasModel::open(const QString &folder, const QString &not_this) {
    folder_ = folder;
    worker_.start([this, not_this, path = folder.toUtf8()] {
        char message[200] = "";
        cg_atlas *a = nullptr;
        cg_atlas_open(path.constData(), &a, message, sizeof message);
        // If the model goes first, so does the atlas.
        auto owned = std::shared_ptr<cg_atlas>(a, CloseAtlas{});
        QMetaObject::invokeMethod(this, [this, not_this, a, owned, trouble = text(message)]() mutable {
            if (!a) { emit opened(false, trouble); return; }
            keep_ = std::move(owned);
            atlas_ = a;
            random(not_this);
            emit opened(true, {});
        }, Qt::QueuedConnection);
    });
}

// ---- The map ----

void AtlasModel::touch() {
    dirty_ = true;
    emit mapChanged();
}

void AtlasModel::resize(int width, int height, float ui) {
    if (width == width_ && height == height_ && ui == ui_) return;
    const bool first = width_ == 0;
    picture_ = nullptr;
    if (cg_chart_resize(chart_.get(), width, height) != CG_OK) return;
    width_ = width;
    height_ = height;
    ui_ = ui;
    // Before the first layout there was nothing to fit a place into.
    if (first && place()) cg_chart_fit(chart_.get(), &focusOf(*place()), 1.5f);
    touch();
}

const uint32_t *AtlasModel::picture() {
    if (dirty_ && atlas_ && width_ > 0) {
        const cg_scene scene{layer_, highlighted(), practice_ ? wrong_ : -1, water_, ui_};
        picture_ = cg_chart_draw(chart_.get(), atlas_, &scene);
        dirty_ = false;
    }
    return picture_;
}

QPointF AtlasModel::toScreen(cg_point geo) const {
    const cg_point p = cg_chart_screen(chart_.get(), geo);
    return {p.x, p.y};
}
cg_point AtlasModel::toGeo(QPointF s) const { return cg_chart_geo(chart_.get(), {float(s.x()), float(s.y())}); }

void AtlasModel::pan(cg_point center, QPointF by) {
    if (width_ < 1) return;
    const cg_point a = toGeo({0, 0}), b = toGeo(by);
    cg_chart_view(chart_.get(), {center.x - (b.x - a.x), center.y - (b.y - a.y)}, zoom());
    touch();
}
void AtlasModel::magnify(float factor, QPointF around) {
    cg_chart_magnify(chart_.get(), factor, float(around.x()), float(around.y()));
    touch();
}
void AtlasModel::fit() {
    if (!atlas_) return;
    if (layer_ == 0) cg_chart_view(chart_.get(), {0, 0}, 1);
    else {
        const cg_layer &world = *cg_layer_at(atlas_, 0);
        const QByteArray country = cg_layer_at(atlas_, layer_)->country;
        for (int i = 0; i < world.count; ++i) {
            const cg_place &p = *cg_place_at(atlas_, i);
            if (country == p.name) { cg_chart_fit(chart_.get(), &focusOf(p), 1.23f); break; }
        }
    }
    touch();
}
void AtlasModel::setWater(bool on) { if (on != water_) { water_ = on; touch(); } }
int AtlasModel::placeAt(QPointF screen) const { return atlas_ && width_ > 0 ? cg_pick(atlas_, layer_, toGeo(screen)) : -1; }
QList<int> AtlasModel::citiesInView() const {
    auto ask = [this](int *out, int limit) { return cg_chart_cities(chart_.get(), atlas_, layer_, highlighted(), ui_, out, limit); };
    QList<int> cities(ask(nullptr, 0));
    ask(cities.data(), int(cities.size()));
    return cities;
}
int AtlasModel::capitalOf(int country) const {
    int count = 0;
    const int first = atlas_ ? cg_cities_of(atlas_, country, &count) : 0;
    for (int i = first; i < first + count; ++i) if (cg_city_at(atlas_, i)->capital) return i;
    return -1;
}
QString AtlasModel::placeName(int i) const {
    const cg_place *p = atlas_ ? cg_place_at(atlas_, i) : nullptr;
    return p ? text(p->name) : QString();
}
QString AtlasModel::coordinates(cg_point p, int decimals) {
    return QStringLiteral("%1° %2, %3° %4").arg(std::abs(p.y), 0, 'f', decimals).arg(p.y < 0 ? 'S' : 'N')
        .arg(std::abs(p.x), 0, 'f', decimals).arg(p.x < 0 ? 'W' : 'E');
}

// ---- The place ----

void AtlasModel::select(int i, bool focus) {
    const cg_place *p = atlas_ ? cg_place_at(atlas_, i) : nullptr;
    if (!p) return;
    layer_ = p->layer;
    selected_ = i;
    city_ = -1;
    if (focus) cg_chart_fit(chart_.get(), &focusOf(*p), 1.5f);
    touch();
    emit cardChanged();
}
void AtlasModel::selectAt(QPointF screen) { select(placeAt(screen), false); }

void AtlasModel::selectCity(int i, bool focus) {
    const cg_city *c = atlas_ ? cg_city_at(atlas_, i) : nullptr;
    if (!c) return;
    select(c->home, focus);
    city_ = i;
    touch();
    emit cardChanged();
}
void AtlasModel::locate() {
    if (!place()) return;
    cg_chart_fit(chart_.get(), &focusOf(*place()), 1.5f);
    touch();
}
void AtlasModel::fitPlace(int i, float padding) {
    if (const cg_place *p = atlas_ ? cg_place_at(atlas_, i) : nullptr) {
        cg_chart_fit(chart_.get(), &focusOf(*p), padding);
        touch();
    }
}
void AtlasModel::setPractice(bool on) {
    practice_ = on;
    pointed_ = wrong_ = -1;
    if (on && city_ >= 0) { city_ = -1; emit cardChanged(); }
    touch();
}
void AtlasModel::point(int place, int wrong) {
    pointed_ = place;
    wrong_ = wrong;
    touch();
}
QString AtlasModel::flagFile(int i) const {
    const cg_place *p = atlas_ ? cg_place_at(atlas_, i) : nullptr;
    if (!p || !*p->flag) return {};
    const QString file = folder_ + "/flags/" + text(p->flag) + ".png";
    return QFile::exists(file) ? file : QString();
}
void AtlasModel::openDivisions() {
    if (!place() || layer_ != 0) return;
    const int in = cg_layer_of(atlas_, place()->name);
    if (in < 0) return;
    const cg_layer &l = *cg_layer_at(atlas_, in);
    int largest = l.first;
    auto size = [&](int i) { const cg_path &r = focusOf(*cg_place_at(atlas_, i)); return (r.right - r.left) * (r.top - r.bottom); };
    for (int i = l.first; i < l.first + l.count; ++i) if (size(i) > size(largest)) largest = i;
    select(largest, false);
    fit();
}
void AtlasModel::backToCountry() {
    if (layer_ == 0) { if (city_ >= 0) select(selected_, true); return; }
    const QByteArray country = cg_layer_at(atlas_, layer_)->country;
    for (int i = 0; i < cg_layer_at(atlas_, 0)->count; ++i) {
        if (country == cg_place_at(atlas_, i)->name) { select(i, true); return; }
    }
}
void AtlasModel::random(const QString &not_this) {
    if (!atlas_) return;
    const cg_layer &l = *cg_layer_at(atlas_, layer_);
    QList<int> choices;
    for (int i = l.first; i < l.first + l.count; ++i) if (i != selected_ && cg_place_at(atlas_, i)->eligible && placeName(i) != not_this) choices.append(i);
    if (!choices.isEmpty()) select(choices.at(dice_.bounded(int(choices.size()))), true);
}
void AtlasModel::setPage(Page page) { if (page != page_) { page_ = page; emit cardChanged(); } }

void AtlasModel::placeRows(Card &card, const cg_place &p) const {
    // "Title\nText", apart by empty lines
    QList<Row> all;
    for (const QString &field : text(p.details).remove('\r').split("\n\n", Qt::SkipEmptyParts)) {
        const qsizetype at = field.indexOf('\n');
        const Row row{at < 0 ? QString() : field.left(at), at < 0 ? field : field.mid(at + 1)};
        if (row.title != "Capital" && row.title != "Country" && row.title != "Administrative centre") all.append(row);
    }
    if (*p.summary) all.insert(std::min<qsizetype>(all.size(), 5), {"Background", text(p.summary)});
    if (page_ == Page::Full) { card.rows = all; return; }

    static const QStringList essentials{"Population", "Area", "Location", "Languages", "Currency", "Government type", "Type", "Local name",
        "Official name", "Time zone", "ISO 3166-2 code", "Approximate centre", "Background"};
    static const QStringList geography{"Location", "Terrain", "Climate", "Highest point", "Lowest point", "Coastline", "Land boundaries",
        "Natural resources", "Natural hazards", "Approximate centre", "Time zone", "Area"};
    if (page_ == Page::Geography) {
        QStringList near;
        for (int i = 0; i < p.neighbour_count; ++i) near.append(placeName(p.neighbours[i]));
        near.sort(Qt::CaseInsensitive);
        if (!near.isEmpty()) card.rows.append({card.inside ? tr("Adjacent divisions") : tr("Shared borders"), near.join(", ")});
        if (p.pinned) card.rows.append({card.inside ? tr("Centre coordinates") : tr("Capital coordinates"), coordinates(p.pin, 3)});
    }
    for (const QString &title : page_ == Page::Essentials ? essentials : geography) {
        for (const Row &row : all) if (row.title == title) card.rows.append(row);
    }
    if (card.rows.isEmpty()) card.rows = all;
    if (card.rows.isEmpty()) card.rows.append({tr("Location"), card.context});
}

AtlasModel::Card AtlasModel::card() const {
    Card c;
    if (!atlas_ || !place()) return c;
    const cg_place &p = *place();
    c.inside = layer_ != 0;
    c.city = city_ >= 0;
    c.flag = flagFile(selected_);
    if (c.city) {
        const cg_city &t = *cg_city_at(atlas_, city_);
        c.kicker = t.capital ? tr("CAPITAL") : tr("CITY");
        c.context = text(p.name);
        c.title = text(t.name);
        QStringList others;
        int count = 0;
        const int first = cg_cities_of(atlas_, t.home, &count);
        for (int i = first; i < first + count; ++i) if (i != city_) others.append(text(cg_city_at(atlas_, i)->name));
        if (*t.region && qstrcmp(t.region, t.name) != 0) c.rows.append({tr("Region"), text(t.region)});
        if (!others.isEmpty()) c.rows.append({tr("Other large cities"), others.join(", ")});
        c.rows.append({tr("Coordinates"), coordinates(t.at, 2)});
        if (*t.zone) c.rows.append({tr("Time zone"), text(t.zone)});
        return c;
    }
    c.kicker = c.inside ? tr("DIVISIONS") : tr("WORLD ATLAS");
    c.context = c.inside ? text(p.country) : text(p.continent);
    c.title = text(p.name);
    if (*p.capital) c.subtitle = (c.inside ? tr("Centre: ") : tr("Capital: ")) + text(p.capital);
    if (const int in = c.inside ? -1 : cg_layer_of(atlas_, p.name); in > 0) c.divisions = cg_layer_at(atlas_, in)->count;
    placeRows(c, p);
    return c;
}

// ---- Search ----

QList<AtlasModel::Hit> AtlasModel::search(const QString &words) {
    hits_.clear();
    QList<Hit> out;
    if (!atlas_ || words.trimmed().isEmpty()) return out;
    cg_match found[8];
    const int n = cg_search(atlas_, words.toUtf8().constData(), found, 8);
    for (int i = 0; i < n; ++i) {
        hits_.append(found[i]);
        if (found[i].city) {
            const cg_city &t = *cg_city_at(atlas_, found[i].index);
            out.append({text(t.name), (t.capital ? tr("Capital of ") : tr("City in ")) + placeName(t.home)});
        } else {
            const cg_place &p = *cg_place_at(atlas_, found[i].index);
            out.append({text(p.name), text(p.layer ? p.country : p.continent) + (*p.capital ? " · " + text(p.capital) : QString())});
        }
    }
    return out;
}
void AtlasModel::choose(int i) {
    if (i < 0 || i >= hits_.size()) return;
    const cg_match m = hits_.at(i);
    if (m.city) selectCity(m.index, true); else select(m.index, true);
}
