/* Native test of the audio player's source (docs/studies/S11; C++17): opens a .wav or .mp3 track the way the guest does, reads the given
 * number of seconds of PCM from it (the track loops, so more than its length is fine) and writes them to a file as raw 16-bit little-endian
 * samples, for comparing with another decoder on the laptop.
 *   audio_selftest <track> <out.raw> <seconds> */
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <vector>

#include "../common/parse.hpp"
#include "pcm_source.hpp"

int main(int argc, char** argv)
{
    double seconds = 0.0;
    if ((argc != 4) || !sdv::ui::parseDouble(argv[3], seconds) || (seconds <= 0.0)) {
        std::cerr << "usage: " << argv[0] << " <track.wav|track.mp3> <out.raw> <seconds>\n";
        return 2;
    }
    const auto source = sdv::guest::openPcmSource(argv[1]);
    if (!source) {
        return 1;
    }
    const std::size_t frameBytes = 2U * source->channels();
    const std::size_t frames = static_cast<std::size_t>(seconds * static_cast<double>(source->rate()));
    std::ofstream out(argv[2], std::ios::binary);
    std::vector<std::uint8_t> block(1024U * frameBytes);   // the same block size as the player (4096 bytes at two channels)
    for (std::size_t done = 0U; done < frames;) {
        const std::size_t n = std::min<std::size_t>(1024U, frames - done);
        source->read(block.data(), n * frameBytes);
        out.write(reinterpret_cast<const char*>(block.data()), static_cast<std::streamsize>(n * frameBytes));
        done += n;
    }
    std::cout << "audio_selftest: " << source->rate() << " Hz, " << source->channels() << " channels, " << frames << " frames written\n";
    return out ? 0 : 1;
}
