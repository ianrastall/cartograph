#include "main_window.hpp"
#include "offline_maps.hpp"
#include "smoke.hpp"
#include "theme.hpp"
#include <QDir>
#include <QTemporaryDir>
#include <QTimer>
#include <windows.h>
#include <shobjidl.h>

int main(int argc, char **argv) {
    SetCurrentProcessExplicitAppUserModelID(L"Oberon.Cartograph.C17");
    CreateMutexW(nullptr, FALSE, L"Oberon.Cartograph.C17");      // tells the installer that it is open
    QApplication app(argc, argv);
    app.setApplicationName("Cartograph C17");
    app.setApplicationVersion(cg_version());
    app.setOrganizationName("Oberon");
    applyOberonDark(app);
    const QStringList args = app.arguments();
    const qsizetype smoke = args.indexOf("--smoke-test");
    const quint32 seed = smoke >= 0 ? 5 : QRandomGenerator::global()->generate();
    AtlasModel model(seed);
    QuizModel quiz(model, seed);
    // A check must neither read nor change what the user has set.
    QTemporaryDir scratch;
    Settings settings(smoke >= 0 ? scratch.filePath("settings.ini") : Settings::defaultFile());
    MainWindow window(model, quiz, settings);
    if (smoke >= 0) {
        QObject::connect(&model, &AtlasModel::opened, &window, [&](bool ok) {
            QTimer::singleShot(0, &window, [&, ok] { checkWindow(app, window, model, quiz, settings, ok, args.value(smoke + 1)); });
        });
    }
    window.show();
    const QString atlas = app.applicationDirPath() + "/atlas";
    model.openStreets(atlas, smoke >= 0 ? QDir::current().filePath("maps") : offlineMapsFolder());
    model.open(atlas, settings.text("opening"));
    return app.exec();
}
