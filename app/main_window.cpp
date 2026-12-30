#include "main_window.hpp"
#include "map_view.hpp"
#include "practice_panel.hpp"
#include "theme.hpp"
#include <QButtonGroup>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QScreen>
#include <QShortcut>
#include <QStackedWidget>
#include <QTextBrowser>
#include <QTimer>
#include <QVBoxLayout>

// Fusion only darkens a button that is on; here it also takes the colour of a selection.
static void showWhenOn(QPushButton *b) {
    b->setCheckable(true);
    QObject::connect(b, &QPushButton::toggled, b, [b](bool on) { tint(b, on ? QPalette().color(QPalette::Highlight) : QColor()); });
}

MainWindow::MainWindow(AtlasModel &model, QuizModel &quiz, Settings &settings)
    : model_(model), quiz_(quiz), settings_(settings), size_(settings.number("text", 100, 80, 200), this) {
    setWindowTitle(tr("Cartograph C17"));
    const QSize room = screen()->availableSize();
    size_.apply([=, this] {
        setMinimumSize(std::min(size_.px(TextSize::WindowWidth), room.width()), std::min(size_.px(TextSize::WindowHeight), room.height() - 32));
    });
    if (!restoreGeometry(settings_.bytes("window"))) resize(QSize(size_.px(1320), size_.px(820)).boundedTo(room * .9));
    auto *all = new QVBoxLayout(this);
    all->setContentsMargins(0, 0, 0, 0);
    all->setSpacing(0);

    auto *bar = new QHBoxLayout;
    bar->setContentsMargins(14, 10, 14, 10);
    bar->setSpacing(10);
    games_ = new QButtonGroup(this);
    games_->setExclusive(false);            // or Tab would only reach the one that is on
    int id = 0;
    for (const QString &name : {tr("&Explore"), tr("&Find on Map"), tr("&Capitals"), tr("Fla&gs")}) {
        auto *b = new QPushButton(name);
        size_.apply([=, this] { b->setMinimumSize(size_.px(96), size_.px(34)); });
        showWhenOn(b);
        b->setChecked(id == 0);
        games_->addButton(b, id++);
        bar->addWidget(b);
    }
    bar->addSpacing(12);
    search_ = new QLineEdit;
    search_->setPlaceholderText(tr("Search for a place"));
    search_->setClearButtonEnabled(true);
    search_->setAccessibleName(tr("Search"));
    random_ = new QPushButton(tr("&Random Place"));
    end_ = new QPushButton(tr("End &Practice"));
    size_.apply([this] {
        search_->setMaximumWidth(size_.px(460));
        for (QWidget *w : {static_cast<QWidget *>(search_), static_cast<QWidget *>(random_), static_cast<QWidget *>(end_)}) w->setMinimumHeight(size_.px(34));
    });
    end_->hide();
    bar->addWidget(search_, 1);
    bar->addStretch(1);
    makeSizeButtons(bar);
    bar->addWidget(random_);
    bar->addWidget(end_);
    all->addLayout(bar);

    auto *middle = new QHBoxLayout;
    middle->setSpacing(0);
    map_ = new MapView(model_, quiz_);
    middle->addWidget(map_, 1);
    side_ = new QStackedWidget;
    side_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    side_->addWidget(makeCard());
    practice_ = new PracticePanel(quiz_, size_);
    side_->addWidget(practice_);
    middle->addWidget(side_);
    all->addLayout(middle, 1);
    auto *foot = new QHBoxLayout;
    foot->setContentsMargins(14, 3, 14, 4);
    status_ = new QLabel;
    auto *sources = new QPushButton(tr("About and Sources"));
    sources->setFlat(true);
    connect(sources, &QPushButton::clicked, this, &MainWindow::about);
    foot->addWidget(status_, 1);
    foot->addWidget(sources);
    all->addLayout(foot);

    // On the map
    zoom_ = new QWidget(map_);
    auto *column = new QVBoxLayout(zoom_);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(4);
    auto *in = new QPushButton("+"), *out = new QPushButton("−"), *fit = new QPushButton(tr("Fit"));
    in->setAccessibleName(tr("Zoom in"));
    out->setAccessibleName(tr("Zoom out"));
    fit->setToolTip(tr("Show everything (Home)"));
    for (QPushButton *b : {in, out, fit}) {
        size_.apply([=, this] { b->setFixedSize(size_.px(44), size_.px(36)); });
        column->addWidget(b);
    }
    layers_ = new QWidget(map_);
    auto *row = new QHBoxLayout(layers_);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(4);
    auto toggle = [&](const QString &name, const char *key, auto set) {
        auto *b = new QPushButton(name);
        showWhenOn(b);
        b->setChecked(settings_.flag(key, true));
        set(b->isChecked());
        size_.apply([=, this] { b->setMinimumHeight(size_.px(34)); });
        connect(b, &QPushButton::toggled, this, [this, key, set](bool on) { set(on); settings_.set(key, on); });
        row->addWidget(b);
        return b;
    };
    toggle(tr("Roads"), "roads", [this](bool on) { model_.setRoads(on); });
    names_ = toggle(tr("Labels"), "labels", [this](bool on) { map_->setLabels(on); });
    toggle(tr("Water"), "water", [this](bool on) { model_.setWater(on); });
    streets_ = new QLabel(map_);
    streets_->setAutoFillBackground(true);
    streets_->setContentsMargins(6, 2, 6, 3);
    streets_->setTextInteractionFlags(Qt::LinksAccessibleByMouse);
    streets_->setOpenExternalLinks(true);
    streets_->hide();
    connect(&model_, &AtlasModel::detailsChanged, this, &MainWindow::showStreets);
    hits_ = new QListWidget(this);
    hits_->hide();
    hits_->setAccessibleName(tr("Search results"));
    hits_->setFocusPolicy(Qt::NoFocus);

    auto centre = [this] { return QPointF(model_.width() / 2.0, model_.height() / 2.0); };
    connect(in, &QPushButton::clicked, this, [=, this] { model_.magnify(1.6f, centre()); });
    connect(out, &QPushButton::clicked, this, [=, this] { model_.magnify(.625f, centre()); });
    connect(fit, &QPushButton::clicked, &model_, &AtlasModel::fit);
    connect(random_, &QPushButton::clicked, &model_, [this] { model_.random(); });
    connect(search_, &QLineEdit::textChanged, this, &MainWindow::showHits);
    connect(hits_, &QListWidget::itemClicked, this, [this] { choose(hits_->currentRow()); });
    connect(map_, &MapView::pointed, this, &MainWindow::showHint);
    connect(games_, &QButtonGroup::idClicked, this, [this](int game) {
        if (game == 0 || !model_.ready()) quiz_.stop(); else quiz_.start(QuizModel::Game(game - 1));
        showGame();
    });
    connect(end_, &QPushButton::clicked, &quiz_, &QuizModel::stop);
    quiz_.setArea(settings_.number("part", 0, 0, 6));
    connect(&quiz_, &QuizModel::changed, this, [this] { settings_.set("part", quiz_.part()); showPractice(); });
    connect(practice_, &PracticePanel::mapWanted, map_, qOverload<>(&QWidget::setFocus));
    connect(&model_, &AtlasModel::cardChanged, this, &MainWindow::showCard);
    connect(&model_, &AtlasModel::opened, this, [this](bool ok, const QString &trouble) {
        if (ok) settings_.set("opening", model_.placeName(model_.selected()));       // another one next time
        else status_->setText(tr("The atlas could not be opened. %1. Reinstalling Cartograph brings it back.").arg(trouble));
    });
    for (const QKeySequence &key : {QKeySequence(QKeySequence::Find), QKeySequence(Qt::Key_Slash)}) {
        connect(new QShortcut(key, this), &QShortcut::activated, search_, [this] {
            if (quiz_.active()) return;
            search_->setFocus();
            search_->selectAll();
        });
    }
    search_->installEventFilter(this);
    map_->installEventFilter(this);
    showHint();
    map_->setFocus();
}

void MainWindow::makeSizeButtons(QHBoxLayout *bar) {
    // The percentage comes first, so that the other two stay under the pointer when it appears.
    auto *now = new QPushButton, *smaller = new QPushButton(tr("A−")), *greater = new QPushButton(tr("A+"));
    smaller->setAccessibleName(tr("Smaller text"));
    greater->setAccessibleName(tr("Larger text"));
    smaller->setToolTip(tr("Smaller text (Ctrl −)"));
    greater->setToolTip(tr("Larger text (Ctrl +)"));
    now->setToolTip(tr("Back to 100% (Ctrl 0)"));
    size_.apply([=, this] {
        for (QPushButton *b : {now, smaller, greater}) b->setFixedSize(size_.px(b == now ? 56 : 40), size_.px(34));
        now->setText(QString::number(size_.percent()) + "%");
        now->setAccessibleName(tr("Text size %1%, back to 100%").arg(size_.percent()));
        now->setVisible(size_.percent() != 100);
        smaller->setEnabled(size_.canChange(-1));
        greater->setEnabled(size_.canChange(1));
    });
    for (QPushButton *b : {now, smaller, greater}) bar->addWidget(b);
    connect(now, &QPushButton::clicked, &size_, &TextSize::reset);
    connect(smaller, &QPushButton::clicked, &size_, [this] { size_.change(-1); });
    connect(greater, &QPushButton::clicked, &size_, [this] { size_.change(1); });
    const std::pair<const char *, int> keys[] = {{"Ctrl++", 1}, {"Ctrl+=", 1}, {"Ctrl+-", -1}, {"Ctrl+0", 0}};
    for (const auto &[key, by] : keys) {
        connect(new QShortcut(QKeySequence(key), this), &QShortcut::activated, &size_, [this, by] { if (by) size_.change(by); else size_.reset(); });
    }
    connect(&size_, &TextSize::changed, this, [this] {
        settings_.set("text", size_.percent());
        if (model_.ready()) showCard();
        if (quiz_.active()) practice_->refresh();
        QMetaObject::invokeMethod(this, &MainWindow::placeOverlays, Qt::QueuedConnection);
    });
}

void MainWindow::about() {
    auto *box = new QMessageBox(this);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setWindowTitle(tr("About Cartograph"));
    box->setTextFormat(Qt::RichText);
    box->setTextInteractionFlags(Qt::TextBrowserInteraction);
    box->setText(tr("<h3>Cartograph C17 %1</h3>"
        "<p>An offline atlas. Its own code is in the public domain.</p>"
        "<p><b>Facts</b>: CIA World Factbook, with the dates of its figures.<br>"
        "<b>Towns and divisions</b>: <a href='https://github.com/dr5hn/countries-states-cities-database'>Countries, States and Cities Database</a>, "
        "under the <a href='https://opendatacommons.org/licenses/odbl/1-0/'>ODbL 1.0</a>.<br>"
        "<b>Rivers, lakes, roads, major towns</b>: Natural Earth.<br>"
        "<b>Borders and centres</b>: geoBoundaries, GeoNames, and © <a href='https://www.openstreetmap.org/copyright'>OpenStreetMap contributors</a> (ODbL).<br>"
        "<b>Flags</b>: Flagpedia.<br>"
        "<b>Streets, borders, shores and water up close</b>: the regions downloaded with Offline Maps, if there are any. © OpenStreetMap contributors, Geofabrik (ODbL).</p>"
        "<p>Uses Qt %2 under the LGPL 3. All licences are in the <i>licences</i> folder beside the program.</p>").arg(cg_version(), qVersion()));
    box->open();
}

// The makers of the streets and shores are named wherever these show.
void MainWindow::showStreets() {
    const bool there = model_.details() != nullptr;
    if (!there && model_.detailsLoading()) {
        // Most take less time than it takes to read a message.
        QTimer::singleShot(500, this, [this] {
            if (model_.details() || !model_.detailsLoading()) return;
            streets_->setText(tr("Loading details…"));
            streets_->show();
            placeOverlays();
        });
        return;
    }
    if (there) streets_->setText(tr("Details © <a href='https://www.openstreetmap.org/copyright'>OpenStreetMap contributors</a>, Geofabrik"));
    if (there != streets_->isVisibleTo(map_)) streets_->setVisible(there);
    placeOverlays();
}

void MainWindow::closeEvent(QCloseEvent *e) {
    settings_.set("window", saveGeometry());
    settings_.write();
    QWidget::closeEvent(e);
}

void MainWindow::showHint(const QString &where) {
    status_->setText(!where.isEmpty() ? where : quiz_.onMap() ? tr("Drag to move   ·   Scroll to zoom   ·   Click your answer")
                     : quiz_.active() ? tr("Drag to move   ·   Scroll to zoom") : tr("Drag to move   ·   Scroll to zoom   ·   Click a place for its card"));
}

void MainWindow::showGame() {
    const int now = quiz_.active() ? 1 + int(quiz_.game()) : 0;
    for (QAbstractButton *b : games_->buttons()) b->setChecked(games_->id(b) == now);
}

void MainWindow::showPractice() {
    const bool on = quiz_.active();
    hits_->hide();
    search_->setVisible(!on);
    random_->setVisible(!on);
    end_->setVisible(on);
    names_->setVisible(!on || quiz_.answered());        // names would give the answer away
    showGame();
    side_->setCurrentIndex(on);
    if (on) practice_->refresh(); else map_->setFocus();
    placeOverlays();
    showHint();
}

// Keys that nothing with the focus had a use for
void MainWindow::keyPressEvent(QKeyEvent *e) {
    if (!quiz_.active() || e->modifiers() & ~Qt::KeypadModifier) { QWidget::keyPressEvent(e); return; }
    const int key = e->key();
    if (key == Qt::Key_Escape) quiz_.stop();
    else if (e->isAutoRepeat()) return;
    else if (key >= Qt::Key_1 && key <= Qt::Key_4) quiz_.choose(key - Qt::Key_1);
    else if (key == Qt::Key_Space || key == Qt::Key_Return || key == Qt::Key_Enter) quiz_.next();
    else QWidget::keyPressEvent(e);
}

QWidget *MainWindow::makeCard() {
    auto *card = new QWidget;
    size_.apply([=, this] { card->setFixedWidth(size_.px(390)); });
    auto *all = new QVBoxLayout(card);
    all->setContentsMargins(22, 14, 22, 8);
    all->setSpacing(9);
    auto *head = new QHBoxLayout;
    auto *left = new QVBoxLayout;
    kicker_ = new QLabel;
    QPalette amber = palette();
    if (amber.window().color().lightness() < 128) amber.setColor(QPalette::WindowText, QColor("#ffc36e"));
    kicker_->setPalette(amber);
    context_ = new QLabel;
    context_->setWordWrap(true);
    left->addWidget(kicker_);
    left->addWidget(context_);
    flag_ = new QLabel;
    flag_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    head->addLayout(left, 1);
    head->addWidget(flag_);
    all->addLayout(head);
    title_ = new QLabel;
    title_->setWordWrap(true);
    title_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    subtitle_ = new QLabel;
    subtitle_->setWordWrap(true);
    all->addWidget(title_);
    all->addWidget(subtitle_);

    auto *actions = new QHBoxLayout;
    actions->setSpacing(6);
    locate_ = new QPushButton;
    second_ = new QPushButton;
    capital_ = new QPushButton;
    size_.apply([this] {
        kicker_->setFont(size_.font(.85, true));
        flag_->setFixedSize(size_.px(72), size_.px(48));
        title_->setFont(size_.font(2, true));
        subtitle_->setFont(size_.font(1.15));
        for (QPushButton *b : {locate_, second_, capital_}) b->setMinimumHeight(size_.px(34));
    });
    actions->addWidget(locate_, 1);
    actions->addWidget(second_, 1);
    all->addLayout(actions);
    all->addWidget(capital_);
    connect(locate_, &QPushButton::clicked, &model_, &AtlasModel::locate);
    connect(capital_, &QPushButton::clicked, &model_, &AtlasModel::zoomToCapital);
    connect(second_, &QPushButton::clicked, this, [this] {
        if (model_.town() < 0 && model_.layer() == 0) model_.openDivisions(); else model_.backToCountry();
    });

    pages_ = new QWidget;
    auto *tabs = new QHBoxLayout(pages_);
    tabs->setContentsMargins(0, 0, 0, 0);
    tabs->setSpacing(2);
    auto *group = new QButtonGroup(card);
    model_.setPage(AtlasModel::Page(settings_.number("page", 0, 0, 2)));
    int n = 0;
    for (const QString &name : {tr("Essentials"), tr("Geography"), tr("Full Card")}) {
        auto *b = new QPushButton(name);
        showWhenOn(b);
        b->setChecked(n == int(model_.page()));
        size_.apply([=, this] { b->setMinimumHeight(size_.px(32)); });
        group->addButton(b, n++);
        tabs->addWidget(b, 1);
    }
    connect(group, &QButtonGroup::idClicked, this, [this](int id) { model_.setPage(AtlasModel::Page(id)); settings_.set("page", id); });
    all->addWidget(pages_);
    facts_ = new QTextBrowser;
    facts_->setFrameShape(QFrame::NoFrame);
    facts_->setAccessibleName(tr("Facts"));
    facts_->setOpenLinks(false);
    all->addWidget(facts_, 1);
    return card;
}

void MainWindow::showCard() {
    const AtlasModel::Card c = model_.card();
    kicker_->setText(c.kicker);
    context_->setText(c.context);
    title_->setText(c.title);
    subtitle_->setText(c.subtitle);
    subtitle_->setVisible(!c.subtitle.isEmpty());
    const qreal d = devicePixelRatioF();
    QPixmap flag(c.flag);
    if (!flag.isNull()) {
        flag = flag.scaled(flag_->size() * d, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        flag.setDevicePixelRatio(d);
    }
    flag_->setPixmap(flag);
    locate_->setText(c.town ? tr("City View") : tr("Locate"));
    second_->setText(c.town ? tr("Country View") : c.inside ? tr("Back to Country") : tr("Divisions (%1)").arg(c.divisions));
    second_->setVisible(c.town || c.inside || c.divisions > 0);
    capital_->setText(c.inside ? tr("Zoom to Centre") : tr("Zoom to Capital"));
    capital_->setVisible(c.pinned);
    pages_->setVisible(!c.town);
    QString html;
    for (const AtlasModel::Row &row : c.rows) {
        if (!row.title.isEmpty()) html += "<p style='margin:0 0 2px 0; color:" + palette().color(QPalette::Link).name() + "'><b><small>" + row.title.toHtmlEscaped().toUpper() + "</small></b></p>";
        html += "<p style='margin:0 0 14px 0'>" + row.body.toHtmlEscaped().replace('\n', "<br>") + "</p>";
    }
    facts_->setHtml(html);
}

void MainWindow::showHits() {
    const auto found = model_.search(search_->text());
    hits_->clear();
    for (const AtlasModel::Hit &h : found) hits_->addItem(h.name + "\n" + h.note);
    const bool none = found.isEmpty() && !search_->text().trimmed().isEmpty() && model_.ready();
    if (none) {
        auto *item = new QListWidgetItem(tr("No matching places"), hits_);
        item->setFlags(Qt::NoItemFlags);
    }
    hits_->setVisible(none || !found.isEmpty());
    if (!found.isEmpty()) hits_->setCurrentRow(0);
    placeOverlays();
}
void MainWindow::choose(int row) {
    if (row < 0) return;
    model_.choose(row);
    search_->clear();
    hits_->hide();
    map_->setFocus();
}

void MainWindow::placeOverlays() {
    zoom_->adjustSize();
    layers_->adjustSize();
    zoom_->move(16, map_->height() - zoom_->height() - 16);
    layers_->move(map_->width() - layers_->width() - 16, 14);
    streets_->adjustSize();
    streets_->move(map_->width() - streets_->width(), map_->height() - streets_->height());
    if (hits_->isVisible()) {
        int height = 2 * hits_->frameWidth();
        for (int i = 0; i < hits_->count(); ++i) height += hits_->sizeHintForRow(i);
        hits_->setGeometry(QRect(search_->mapTo(this, QPoint(0, search_->height() + 2)), QSize(search_->width(), std::min(height, this->height() - 80))));
        hits_->raise();
    }
}
void MainWindow::resizeEvent(QResizeEvent *) { placeOverlays(); }

bool MainWindow::eventFilter(QObject *o, QEvent *e) {
    if (o == map_ && e->type() == QEvent::Resize) QMetaObject::invokeMethod(this, &MainWindow::placeOverlays, Qt::QueuedConnection);
    if (o == map_ && e->type() == QEvent::MouseButtonPress) hits_->hide();
    if (o == search_ && e->type() == QEvent::FocusIn && !search_->text().isEmpty()) showHits();
    if (o == search_ && e->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent *>(e)->key(), n = hits_->count();
        if (key == Qt::Key_Escape) { hits_->hide(); map_->setFocus(); return true; }
        if (hits_->isVisible() && (key == Qt::Key_Down || key == Qt::Key_Up)) {
            hits_->setCurrentRow((hits_->currentRow() + (key == Qt::Key_Down ? 1 : n - 1)) % n);
            return true;
        }
        if (hits_->isVisible() && (key == Qt::Key_Return || key == Qt::Key_Enter)) { choose(hits_->currentRow()); return true; }
    }
    return QWidget::eventFilter(o, e);
}
