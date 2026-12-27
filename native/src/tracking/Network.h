#pragma once

#include <algorithm>
#include <cmath>

#include <net.h>

#include "Models.h"
#include "Picture.h"

// What the trackers of hands and bodies share: running a network, and cutting out what it looks at.

namespace spacemin {

/** Reads a network that is built into this binary. */
bool load(ncnn::Net& net, ModelFile param, ModelFile bin);

/**
 * Cuts a turned square of `side` pixels around (cx, cy) out of the picture, scaled to size by size.
 * Each colour goes from `black` to 1. Outside the picture is black, or with `extend` its nearest edge.
 */
ncnn::Mat cut(const Picture& picture, double cx, double cy, double side, double angle, int size, bool extend,
              float black = 0);

/** The turn that makes the line from one point to another point up in the square that is cut out. */
double upright(double fromX, double fromY, double toX, double toY);

/** Shared area by total area of two boxes, given as their middle and size. */
double iou(double ax, double ay, double aw, double ah, double bx, double by, double bw, double bh);

inline double sigmoid(double x) { return 1 / (1 + std::exp(-x)); }

}  // namespace spacemin
