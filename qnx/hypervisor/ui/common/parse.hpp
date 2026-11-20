/* Reading numbers from text (command-line arguments and small files), without the C library's atoi/atof (which cannot report an error)
 * and without std::from_chars for floating point (the C++ library of the QNX host does not have it yet) (C++17, docs/studies/S12).
 * The whole text must be the number. */
#ifndef SDV_COMMON_PARSE_HPP
#define SDV_COMMON_PARSE_HPP
#include <charconv>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>

namespace sdv::ui {

/* An integer in the given base. */
template <typename Integer>
bool parseInteger(std::string_view text, Integer& value, int base = 10)
{
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value, base);
    return (result.ec == std::errc{}) && (result.ptr == (text.data() + text.size()));
}

/* A decimal number such as "30" or "0.5". */
inline bool parseDouble(std::string_view text, double& value)
{
    std::istringstream in{std::string(text)};
    double parsed = 0.0;
    in >> parsed;
    if (in.fail() || !in.eof()) {
        return false;
    }
    value = parsed;
    return true;
}

}  // namespace sdv::ui
#endif
