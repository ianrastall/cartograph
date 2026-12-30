#pragma once
#include "cartograph.h"
#include <QList>
#include <QObject>
#include <QPointF>
#include <QRandomGenerator>
#include <QString>
#include <QThreadPool>
#include <memory>

// What the window shows and does: the chosen place, its card, the search and the view of the map.
// Knows no widgets. Positions on the map are in pixels of the picture.
class AtlasModel final : public QObject {
    Q_OBJECT
public:
    enum class Page { Essentials, Geography, Full };
    struct Row { QString title, body; };
    struct Card {
        QString kicker, context, title, subtitle, flag;     // flag: a file, or empty
        QList<Row> rows;
        int divisions = 0;                                  // that can be opened
        bool inside = false, city = false;  // inside: a country's divisions are open
    };
    struct Hit { QString name, note; };

    explicit AtlasModel(quint32 seed = QRandomGenerator::global()->generate());
    ~AtlasModel() override;

    void open(const QString &folder, const QString &not_this = {});   // begins at a random country, but not this one
    bool ready() const { return atlas_ != nullptr; }
    const cg_atlas *atlas() const { return atlas_; }

    // The map
    void resize(int width, int height, float ui);
    const uint32_t *picture();                              // width × height, or null
    int width() const { return width_; }
    int height() const { return height_; }
    int layer() const { return layer_; }
    int selected() const { return selected_; }
    int city() const { return city_; }
    float scale() const { return cg_chart_scale(chart_.get()); }
    float zoom() const { return cg_chart_zoom(chart_.get()); }
    QPointF toScreen(cg_point geo) const;
    cg_point toGeo(QPointF screen) const;
    void pan(cg_point center, QPointF by);                  // from where the drag began
    cg_point center() const { return cg_chart_center(chart_.get()); }
    void magnify(float factor, QPointF around);
    void fit();                                             // the world, or the country that is open
    bool water() const { return water_; }
    void setWater(bool on);
    int placeAt(QPointF screen) const;
    QList<int> citiesInView() const;                        // to be named, the most important first
    int capitalOf(int place) const;                         // a city, or -1
    QString placeName(int place) const;
    static QString coordinates(cg_point p, int decimals);

    // The place
    void select(int place, bool focus);
    void selectAt(QPointF screen);
    void selectCity(int city, bool focus);
    void locate();
    void fitPlace(int place, float padding);
    void openDivisions();
    void backToCountry();
    void random(const QString &not_this = {});
    QString flagFile(int place) const;                      // empty: none

    // In a round the map shows what the question allows, not the chosen place.
    void setPractice(bool on);
    bool practice() const { return practice_; }
    void point(int place, int wrong = -1);
    int highlighted() const { return practice_ ? pointed_ : selected_; }
    Page page() const { return page_; }
    void setPage(Page page);
    Card card() const;

    // Search
    QList<Hit> search(const QString &words);
    void choose(int hit);

signals:
    void opened(bool ok, const QString &trouble);
    void mapChanged();
    void cardChanged();
private:
    struct CloseAtlas { void operator()(cg_atlas *a) const { cg_atlas_close(a); } };
    struct CloseChart { void operator()(cg_chart *c) const { cg_chart_destroy(c); } };
    void touch();
    const cg_place *place() const { return atlas_ ? cg_place_at(atlas_, selected_) : nullptr; }
    void placeRows(Card &card, const cg_place &place) const;

    std::shared_ptr<cg_atlas> keep_;
    const cg_atlas *atlas_ = nullptr;                       // the same, once it is open
    std::unique_ptr<cg_chart, CloseChart> chart_;
    QThreadPool worker_;
    QRandomGenerator dice_;
    QString folder_;
    const uint32_t *picture_ = nullptr;
    int width_ = 0, height_ = 0, layer_ = 0, selected_ = -1, city_ = -1;
    float ui_ = 1;
    int pointed_ = -1, wrong_ = -1;
    bool dirty_ = true, water_ = true, practice_ = false;
    Page page_ = Page::Essentials;
    QList<cg_match> hits_;
};
