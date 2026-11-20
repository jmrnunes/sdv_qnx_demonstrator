/* A small fixed-size text buffer for the numbers and labels the user interface draws (C++17, docs/studies/S12). It replaces the C
 * library's snprintf (MISRA C++:2023 rule 30.0.1 forbids the C input/output functions) with std::to_chars. Text that does not fit is cut off. */
#ifndef SDV_GUEST_TEXT_HPP
#define SDV_GUEST_TEXT_HPP
#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstring>

namespace sdv::ui {

template <std::size_t Capacity>
class TextBuffer {
public:
    TextBuffer() noexcept { chars_[0] = '\0'; }

    const char* c_str() const noexcept { return chars_.data(); }

    TextBuffer& append(const char* text) noexcept
    {
        const std::size_t room = Capacity - 1U - length_;
        const std::size_t n = std::min(std::strlen(text), room);
        std::memcpy(&chars_[length_], text, n);
        length_ += n;
        chars_[length_] = '\0';
        return *this;
    }

    /* An integer in decimal, at least `digits` digits wide (padded with zeros), with a minus sign if negative. */
    TextBuffer& appendInt(int value, int digits = 1) noexcept
    {
        std::array<char, 16> tmp{};
        const unsigned magnitude = (value < 0) ? (0U - static_cast<unsigned>(value)) : static_cast<unsigned>(value);
        const auto result = std::to_chars(tmp.data(), tmp.data() + tmp.size() - 1U, magnitude);
        *result.ptr = '\0';
        if (value < 0) {
            append("-");
        }
        const int have = static_cast<int>(result.ptr - tmp.data());
        for (int i = have; i < digits; ++i) {
            append("0");
        }
        return append(tmp.data());
    }

    /* An unsigned integer in decimal. */
    TextBuffer& appendUnsigned(unsigned long long value) noexcept
    {
        std::array<char, 24> tmp{};
        const auto result = std::to_chars(tmp.data(), tmp.data() + tmp.size() - 1U, value);
        *result.ptr = '\0';
        return append(tmp.data());
    }

    /* A number with `decimals` decimals, rounded like printf's %.Nf; with `plus` a positive number gets a plus sign (%+.Nf). */
    TextBuffer& appendFixed(double value, int decimals, bool plus = false) noexcept
    {
        std::array<char, 32> tmp{};
        const auto result = std::to_chars(tmp.data(), tmp.data() + tmp.size() - 1U, value, std::chars_format::fixed, decimals);
        *result.ptr = '\0';
        if (plus && (tmp[0] != '-')) {
            append("+");
        }
        return append(tmp.data());
    }

private:
    std::array<char, Capacity> chars_{};
    std::size_t length_{0U};
};

}  // namespace sdv::ui
#endif
