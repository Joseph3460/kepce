#include "theme.h"

#ifdef _WIN32
#include <BreezeIcons>
#include <QGuiApplication>
#include <QIcon>
#include <QStyleHints>

void setupIcons() {
  BreezeIcons::initIcons();
  const auto apply = [](Qt::ColorScheme scheme) { QIcon::setThemeName(scheme == Qt::ColorScheme::Dark ? "breeze-dark" : "breeze"); };
  QIcon::setFallbackThemeName("breeze");
  apply(QGuiApplication::styleHints()->colorScheme());
  QObject::connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, qApp, apply);
}
#else
void setupIcons() {}
#endif
