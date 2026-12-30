#pragma once
#include "main_window.hpp"
#include <QApplication>

// Uses the window with mouse and keys as a person would, then leaves the program: 0 if all went as expected.
// Saves pictures of the window in `pictures`, unless that is empty.
void checkWindow(QApplication &app, MainWindow &window, AtlasModel &model, QuizModel &quiz, Settings &settings, bool opened, const QString &pictures);
