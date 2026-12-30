#pragma once
#include <QString>

// Where the program Offline Maps keeps the regions it has downloaded. Empty if it is not used here.
// `settings` is its settings file; by default that of the current user.
QString offlineMapsFolder(const QString &settings = {});
