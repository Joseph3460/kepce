#include "theme.h"

#ifdef _WIN32
#include <KIconTheme>

void setupIcons() { KIconTheme::initTheme(); }
#else
void setupIcons() {}
#endif
