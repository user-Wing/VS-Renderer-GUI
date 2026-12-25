#pragma once
#include "runtime/FfmpegVersions.h"

namespace vsr {
inline QString playerFfmpeg() { return ffTool("images", "ffmpeg"); }
}
