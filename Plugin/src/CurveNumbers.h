#pragma once
#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <string>

namespace fusion::curve_numbers {
// Older Apple standard libraries lack floating-point charconv. Only used
// while reading and writing presets, never in the audio callback.
inline std::string decimal(double value) {
    std::ostringstream stream;
    stream.imbue(std::locale::classic());
    stream << std::setprecision(std::numeric_limits<double>::max_digits10) << value;
    return stream.str();
}
inline bool number(const char* start, const char* end, double& value) {
    if (start == end || *start == '+') return false;
    std::istringstream stream{std::string(start,end)};
    stream.imbue(std::locale::classic());
    stream >> std::noskipws >> value;
    return !stream.fail() && stream.eof() && std::isfinite(value);
}
}
