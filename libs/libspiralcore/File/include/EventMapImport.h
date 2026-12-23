// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPIRAL_EVENT_MAP_IMPORT_H
#define SPIRAL_EVENT_MAP_IMPORT_H
#include "Description.h"

namespace Spiral { namespace Core {
namespace EventMapImport {
enum { Sequencer = 17, Patterns = 16, ClipRate = 44100, Ticks = 40000 };
enum { SlowestTempo = 5, FastestTempo = 900 };
bool Convert(const Description &old, Description &roll);
} } }
#endif
