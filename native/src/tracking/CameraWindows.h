#pragma once

#include <memory>
#include <string>

#include "Camera.h"

struct IMFMediaSource;

namespace spacemin {

/** Reads a Media Foundation source: a camera, or in the tests a film. Null if it can't. */
std::unique_ptr<Camera> openSource(IMFMediaSource* source, CameraProblem& problem);
/** Opens a film as if it was a camera, for the tests. */
std::unique_ptr<Camera> openFilm(const std::wstring& path, CameraProblem& problem);

}  // namespace spacemin
