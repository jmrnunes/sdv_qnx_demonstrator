/* Native test of the spectrum analyser (docs/studies/S13; C++17).
 *   spectrum_selftest                 synthetic checks (a sine, silence, noise): prints PASS or FAIL for each, exits 1 on any failure
 *   spectrum_selftest <track> [secs]  decodes the track like the guest does and prints, per band, the 5th, 50th and 95th percentile and the
 *                                     maximum of the level (0..1) over the track, to choose the mapping (kFloorDb, kCeilDb, the tilt) */
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <vector>

#include "../common/parse.hpp"
#include "pcm_source.hpp"
#include "spectrum.hpp"

using sdv::ui::kSpectrumBands;
using sdv::ui::Spectrum;
using sdv::ui::SpectrumAnalyser;

namespace {

int failures = 0;

void check(bool ok, const char* what)
{
    std::cout << (ok ? "PASS  " : "FAIL  ") << what << '\n';
    if (!ok) {
        ++failures;
    }
}

int bandOf(const SpectrumAnalyser& a, double hz)
{
    for (int b = 0; b < kSpectrumBands; ++b) {
        if ((hz >= a.bandEdgeHz(b)) && (hz < a.bandEdgeHz(b + 1))) {
            return b;
        }
    }
    return -1;
}

/* Feeds `seconds` of a stereo sine of the given amplitude (0..1 of full scale) and returns the levels after the last block. */
Spectrum feedSine(SpectrumAnalyser& a, double hz, double amplitude, double seconds, double noise)
{
    constexpr double rate = 44100.0;
    constexpr std::size_t block = 1024U;
    std::vector<std::int16_t> pcm(block * 2U);
    Spectrum last{};
    std::uint32_t seed = 12345U;
    for (std::size_t n = 0U; n < static_cast<std::size_t>(seconds * rate); n += block) {
        for (std::size_t i = 0U; i < block; ++i) {
            seed = (seed * 1664525U) + 1013904223U;
            const double r = ((static_cast<double>(seed >> 8U) / 8388608.0) - 1.0) * noise;
            const double v = (amplitude * std::sin(2.0 * 3.14159265358979 * hz * static_cast<double>(n + i) / rate)) + r;
            pcm[2U * i] = pcm[(2U * i) + 1U] = static_cast<std::int16_t>(std::clamp(v, -1.0, 1.0) * 32767.0);
        }
        last = a.analyse(pcm.data(), block);
    }
    return last;
}

int synthetic()
{
    SpectrumAnalyser a;
    a.configure(44100U, 2U);
    for (const double hz : {100.0, 440.0, 1000.0, 4000.0, 10000.0}) {
        a.configure(44100U, 2U);
        const Spectrum s = feedSine(a, hz, 0.5, 0.5, 0.0);
        const int peak = static_cast<int>(std::max_element(s.begin(), s.end()) - s.begin());
        const int want = bandOf(a, hz);
        std::cout << std::fixed << std::setprecision(2) << "  " << hz << " Hz: peak band " << peak << " (expected " << want << "), level " << s[static_cast<std::size_t>(peak)] << '\n';
        check(std::abs(peak - want) <= 1, "a sine peaks in its own band (or the neighbour)");
    }
    a.configure(44100U, 2U);
    const Spectrum silent = feedSine(a, 1000.0, 0.0, 0.5, 0.0);
    check(*std::max_element(silent.begin(), silent.end()) == 0.0F, "silence gives 0 in every band");
    a.configure(44100U, 2U);
    const Spectrum loud = feedSine(a, 1000.0, 0.9, 0.5, 0.0);
    const Spectrum quiet = feedSine(a, 1000.0, 0.05, 0.5, 0.0);
    check(loud[static_cast<std::size_t>(bandOf(a, 1000.0))] > quiet[static_cast<std::size_t>(bandOf(a, 1000.0))], "a louder sine gives a higher level");
    a.configure(44100U, 2U);
    const Spectrum noise = feedSine(a, 1000.0, 0.0, 0.5, 0.5);
    check(*std::min_element(noise.begin(), noise.end()) > 0.0F, "white noise lights every band");
    a.configure(44100U, 1U);   // mono input is accepted
    std::vector<std::int16_t> mono(1024U, 8000);
    const Spectrum m = a.analyse(mono.data(), mono.size());
    check(m.size() == static_cast<std::size_t>(kSpectrumBands), "mono input works");
    std::cout << (failures == 0 ? "all checks passed" : "CHECKS FAILED") << '\n';
    return (failures == 0) ? 0 : 1;
}

int statistics(const char* path, double seconds)
{
    const auto source = sdv::guest::openPcmSource(path);
    if (!source) {
        return 1;
    }
    SpectrumAnalyser a;
    a.configure(source->rate(), source->channels());
    constexpr std::size_t block = 1024U;
    std::vector<std::uint8_t> bytes(block * 2U * source->channels());
    std::vector<std::int16_t> pcm(block * source->channels());
    std::vector<std::vector<float>> perBand(static_cast<std::size_t>(kSpectrumBands));
    for (std::size_t n = 0U; n < static_cast<std::size_t>(seconds * static_cast<double>(source->rate())); n += block) {
        source->read(bytes.data(), bytes.size());
        for (std::size_t i = 0U; i < pcm.size(); ++i) {
            pcm[i] = static_cast<std::int16_t>(static_cast<std::uint16_t>(bytes[2U * i]) | static_cast<std::uint16_t>(static_cast<std::uint16_t>(bytes[(2U * i) + 1U]) << 8U));
        }
        const Spectrum s = a.analyse(pcm.data(), block);
        for (std::size_t b = 0U; b < s.size(); ++b) {
            perBand[b].push_back(s[b]);
        }
    }
    std::cout << "band  from Hz   p5    p50   p95   max\n" << std::fixed << std::setprecision(2);
    for (int b = 0; b < kSpectrumBands; ++b) {
        auto& v = perBand[static_cast<std::size_t>(b)];
        std::sort(v.begin(), v.end());
        const auto at = [&v](double q) { return v[static_cast<std::size_t>(q * static_cast<double>(v.size() - 1U))]; };
        std::cout << std::setw(4) << b << std::setw(9) << std::setprecision(0) << a.bandEdgeHz(b) << std::setprecision(2) << "  " << at(0.05) << "  " << at(0.5) << "  " << at(0.95) << "  " << v.back() << '\n';
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv)
{
    if (argc == 1) {
        return synthetic();
    }
    double seconds = 190.0;
    if ((argc > 2) && !sdv::ui::parseDouble(argv[2], seconds)) {
        return 2;
    }
    return statistics(argv[1], seconds);
}
