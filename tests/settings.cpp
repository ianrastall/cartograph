// Settings are kept, and a damaged file does no harm.
#include "settings.hpp"
#include "../app/placement.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <cstdio>

static int failed;
#define CHECK(x) do { if (!(x)) { ++failed; std::printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

static void write(const QString &file, const QByteArray &data) {
    QFile f(file);
    CHECK(f.open(QFile::WriteOnly) && f.write(data) == data.size());
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir folder;
    const QString file = folder.filePath("a new folder/settings.ini");
    const QByteArray window("\0\1\xff window", 10);
    {
        Settings s(file);
        CHECK(s.flag("water", true) && !s.flag("water", false) && s.number("text", 100, 80, 200) == 100 && s.bytes("window").isEmpty());
        s.set("water", false);
        s.set("text", 125);
        s.set("opening", QStringLiteral("Côte d'Ivoire, \"東京\" %1;"));
        s.set("window", window);
    }
    QByteArray good;
    {
        Settings s(file);
        CHECK(!s.flag("water", true) && s.number("text", 100, 80, 200) == 125 && s.number("text", 100, 0, 6) == 100);
        CHECK(s.text("opening") == QStringLiteral("Côte d'Ivoire, \"東京\" %1;") && s.bytes("window") == window);
        QFile f(file);
        CHECK(f.open(QFile::ReadOnly));
        good = f.readAll();
    }
    write(file, "[General]\ntext=huge\nwater=maybe\nwindow=\n");
    CHECK(Settings(file).number("text", 100, 80, 200) == 100 && Settings(file).flag("water", true));
    QRandomGenerator dice(9);
    for (int i = 0; i < 300; ++i) {
        QByteArray bad = good.left(i % 3 ? good.size() : dice.bounded(int(good.size())));
        for (int k = 0; k < i % 7 && !bad.isEmpty(); ++k) bad[dice.bounded(int(bad.size()))] = char(dice.bounded(256));
        write(file, bad);
        Settings s(file);
        const int text = s.number("text", 100, 80, 200);
        CHECK(text >= 80 && text <= 200);
        s.flag("water", true);
        s.text("opening");
        s.bytes("window");
    }
    // Nowhere to write: the program still works.
    write(folder.filePath("file"), "x");
    Settings nowhere(folder.filePath("file") + "/settings.ini");
    nowhere.set("text", 90);
    nowhere.write();
    CHECK(nowhere.number("text", 100, 80, 200) == 90);
    // The folder from when the program had another name comes along, once.
    {
        QTemporaryDir old;
        qputenv("LOCALAPPDATA", old.path().toUtf8());
        const QDir local(old.path());
        local.mkpath("Cartograph C17/Maps");
        { QFile f(local.filePath("Cartograph C17/settings.ini")); (void)f.open(QFile::WriteOnly); f.write("[General]\nzoom=5\n"); }
        const QString here = Settings::defaultFile();
        CHECK(here == local.filePath("Cartograph/settings.ini") && Settings(here).text("zoom") == "5" && !local.exists("Cartograph C17") && local.exists("Cartograph/Maps"));
        local.mkpath("Cartograph C17");
        CHECK(Settings::defaultFile() == here && local.exists("Cartograph C17"));
    }
    qputenv("LOCALAPPDATA", "C:\\Some where");
    CHECK(Settings::defaultFile() == "C:/Some where/Cartograph/settings.ini");
    // Below a taskbar at the top, the title bar can still be reached.
    const QRect below(0, 48, 1920, 1032);
    CHECK(placed({0, 0, 1553, 964}, below, false) == QRect(0, 48, 1553, 964));
    CHECK(placed({0, 0, 1553, 964}, below, true) == QRect(183, 82, 1553, 964));
    CHECK(placed({300, 100, 800, 600}, below, false) == QRect(300, 100, 800, 600));
    CHECK(placed({1500, 900, 800, 600}, below, false) == QRect(1120, 480, 800, 600));
    CHECK(placed({-500, 60, 2500, 1200}, below, false).topLeft() == QPoint(0, 48));         // larger than the room
    CHECK(placed({0, 0, 800, 600}, {60, 0, 1860, 1080}, false).left() == 60);               // a taskbar at the left
    CHECK(placed({-900, 10, 800, 600}, {-1280, 0, 1280, 1024}, false).left() == -900);      // a second screen
    std::printf("%d failed\n", failed);
    return failed ? 1 : 0;
}
