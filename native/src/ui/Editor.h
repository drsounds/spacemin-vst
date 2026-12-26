#pragma once

#include "IPlug_include_in_plug_hdr.h"

class Spacemin;

namespace spacemin {

/** Fills an empty window with the theremin, what it plays, and the settings. */
void layOutEditor(iplug::igraphics::IGraphics& graphics, Spacemin& plugin);

}  // namespace spacemin
