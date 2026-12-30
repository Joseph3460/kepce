#pragma once
#include <string>

#include "engine.h"

namespace kepce {

// Kullanıcıya gösterilen Türkçe metinler.
std::string sizeText(double bytes);       // "4.2 MB"
std::string timeText(int64_t seconds);    // "1 dk 12 sn"
std::string errorText(ErrorCode error, int httpStatus);

}  // namespace kepce
