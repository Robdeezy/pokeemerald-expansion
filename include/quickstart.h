#ifndef GUARD_QUICKSTART_H
#define GUARD_QUICKSTART_H

#include "config/quickstart.h"

// Custom: quickstart (and the QUICKSTART screen on the main menu) is part of
// the game, so it stays on in release builds too
#define QUICKSTART ENABLE_QUICKSTART

void CreateQuickstartHud(void);
void Quickstart(void);

#endif // GUARD_QUICKSTART_H
