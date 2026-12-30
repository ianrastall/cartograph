#include "offline_maps.hpp"
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>

QString offlineMapsFolder(const QString &settings) {
    const QString local = qEnvironmentVariable("LOCALAPPDATA");
    if (settings.isEmpty() && local.isEmpty()) return {};
    QFile file(settings.isEmpty() ? QDir(local).filePath("Jupiter/OfflineMaps/settings.json") : settings);
    if (!file.open(QFile::ReadOnly) || file.size() > 1 << 20) return {};
    QString folder = QJsonDocument::fromJson(file.readAll()).object().value("MapFolder").toString().trimmed();
    if (folder.isEmpty()) folder = QFileInfo(file).absoluteDir().filePath("Maps");
    folder = QDir::cleanPath(QDir::fromNativeSeparators(folder));
    return QDir::isAbsolutePath(folder) && !folder.startsWith("//") ? folder : QString();       // nothing from the network
}
