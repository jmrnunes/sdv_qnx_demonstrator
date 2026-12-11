/* Infotainment for the Linux guest (docs/studies/S06; layout in S09 and docs/architecture/infotainment_design.md; C++17, S12). Runs inside the
 * guest (a static aarch64 Linux program).
 *   lx_ui <factory-paddr-hex> <frames-name> <touch-name> <seconds (0 = forever)> <fps> [full] [verify] [track=<file>] [viz-delay=<ms>] [autoplay]
 * Creates two shared regions through the shmem vdev's factory page (MMIO, /dev/mem): one for frames (layout in tests/shm_frame.h, 1280 x 800,
 * two slots) and one for touch events (tests/shm_touch.h). Draws the infotainment (a static background once, then the changing parts every
 * frame) into ordinary memory, copies the frame into the shared slot, publishes it, and reads the touch events the host forwards.
 * The copy into the shared region goes through a /dev/mem mapping, which the kernel maps as device memory; it uses memcpy (S09). Only what
 * changed since the slot was last written is copied, unless `full` is given: the copy through the mapping is the slowest step (S06, S09).
 * `verify` reads every 50th slot back and compares it (a test aid). With `track=` (a .wav or .mp3 file) the music application's sound is sent to the host through a
 * third region, `lxaudio` (S11); `autoplay` plays without the play button (a test aid). The music
 * application's bars follow the sound (S13); `viz-delay=<ms>` (default 250) is how long after it is written to the ring the sound is heard, besides what is queued
 * there, so that the bars and the sound agree. */
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "../../tests/shm_frame.h"
#include "../../tests/shm_touch.h"
#include "vehicle_reader.hpp"
#include "../common/parse.hpp"
#include "audio_player.hpp"
#include "infotainment.hpp"
#ifdef SDV_LOG_APP
#include "log_reader.hpp"
#endif
#include "shared_memory.hpp"

namespace {

using sdv::guest::AudioPlayer;
using sdv::guest::FactoryPage;
using sdv::guest::PhysicalMemory;
using sdv::guest::Region;
using sdv::ui::Canvas;
using sdv::ui::Infotainment;
using sdv::ui::TouchPhase;

constexpr int kWidth = sdv::ui::kWidth;
constexpr int kHeight = sdv::ui::kHeight;
constexpr std::size_t kUnit = 64U;   // accesses to the shared region keep the 64-byte alignment of the whole-frame copy

static_assert(static_cast<unsigned>(TOUCH_DOWN) == static_cast<unsigned>(TouchPhase::Down), "touch phases of the ring and of the UI must match");
static_assert(static_cast<unsigned>(TOUCH_MOVE) == static_cast<unsigned>(TouchPhase::Move), "touch phases of the ring and of the UI must match");
static_assert(static_cast<unsigned>(TOUCH_UP) == static_cast<unsigned>(TouchPhase::Up), "touch phases of the ring and of the UI must match");

double now()
{
    const auto t = std::chrono::steady_clock::now().time_since_epoch();
    return std::chrono::duration<double>(t).count();
}

/* Pixels in ordinary memory, 64-byte aligned, released when the object goes. */
class PixelBuffer {
public:
    explicit PixelBuffer(std::size_t count)
        : bytes_(count * sizeof(std::uint32_t)),
          data_(static_cast<std::uint32_t*>(::operator new(bytes_, std::align_val_t{kUnit})), Deleter{})
    {
        std::memset(data_.get(), 0, bytes_);
    }
    std::uint32_t* pixels() const noexcept { return data_.get(); }
    std::uint8_t* bytes() const noexcept { return reinterpret_cast<std::uint8_t*>(data_.get()); }   // deviation from rule 8.2.5: the same memory as bytes
    std::size_t size() const noexcept { return bytes_; }

private:
    struct Deleter {
        void operator()(std::uint32_t* p) const noexcept { ::operator delete(p, std::align_val_t{kUnit}); }
    };
    std::size_t bytes_;
    std::unique_ptr<std::uint32_t, Deleter> data_;
};

/* What the command line asked for. */
struct Options {
    std::uint64_t factory{0U};
    std::string framesName;
    std::string touchName;
    double seconds{0.0};
    double fps{30.0};
    bool changedOnly{true};
    bool verify{false};
    std::string track;
    bool autoplay{false};
    double vizDelayMs{250.0};
};

bool parseOptions(int argc, char** argv, Options& o)
{
    if (argc < 6) {
        return false;
    }
    if (!sdv::ui::parseInteger(std::string_view(argv[1]), o.factory, 16) || !sdv::ui::parseDouble(argv[4], o.seconds) || !sdv::ui::parseDouble(argv[5], o.fps)) {
        return false;
    }
    o.framesName = argv[2];
    o.touchName = argv[3];
    for (int i = 6; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if (arg == "full") {
            o.changedOnly = false;
        } else if (arg == "verify") {
            o.verify = true;
        } else if (arg == "autoplay") {
            o.autoplay = true;
        } else if (arg.substr(0, 6) == "track=") {
            o.track = std::string(arg.substr(6));
        } else if (arg.substr(0, 10) == "viz-delay=") {
            if (!sdv::ui::parseDouble(arg.substr(10), o.vizDelayMs) || (o.vizDelayMs < 0.0) || (o.vizDelayMs > 2000.0)) {
                return false;
            }
        } else if (arg == "memcpy") {
            // accepted and ignored: memcpy is the only copy there is (S09)
        } else {
            return false;
        }
    }
    return true;
}

/* The touch events the host forwards, read from the shared ring. */
class TouchReader {
public:
    explicit TouchReader(shm_touch_ring* ring) noexcept : ring_(ring) {}

    void initialise() noexcept
    {
        ring_->head = 0U;
        ring_->tail = 0U;
        ring_->dropped = 0U;
        ring_->cap = SHM_TOUCH_CAP;
        ring_->magic = SHM_TOUCH_MAGIC;
    }
    /* Written again every frame, so that a reader that opens late (or sees an old copy) finds it. */
    void refreshHeader() noexcept
    {
        ring_->magic = SHM_TOUCH_MAGIC;
        ring_->cap = SHM_TOUCH_CAP;
    }
    bool next(touch_event& e) noexcept
    {
        if (ring_->tail == ring_->head) {
            return false;
        }
        const volatile touch_event* const src = &ring_->ev[ring_->tail % SHM_TOUCH_CAP];
        e.seq = src->seq;   // field by field: no wide load from device memory
        e.x = src->x;
        e.y = src->y;
        e.state = src->state;
        std::atomic_thread_fence(std::memory_order_seq_cst);
        ring_->tail = ring_->tail + 1U;
        return true;
    }
    std::uint32_t dropped() const noexcept { return ring_->dropped; }

private:
    shm_touch_ring* ring_;
};

/* Copies finished frames into the two slots of the shared frame region and publishes them. */
class FramePublisher {
public:
    FramePublisher(Region region, bool changedOnly, bool verify)
        : header_(region.at<shm_frame_hdr>(0U)),
          pixelBytes_(static_cast<std::size_t>(kWidth) * static_cast<std::size_t>(kHeight) * 4U),
          slots_{{reinterpret_cast<std::uint8_t*>(header_ + 1), reinterpret_cast<std::uint8_t*>(header_ + 1) + pixelBytes_}},   // deviation from rule 8.2.5: pixels follow the header
          shadows_{{PixelBuffer(pixelBytes_ / 4U), PixelBuffer(pixelBytes_ / 4U)}},
          check_(pixelBytes_ / 4U),
          changedOnly_(changedOnly),
          verify_(verify)
    {
        header_->width = static_cast<std::uint32_t>(kWidth);
        header_->height = static_cast<std::uint32_t>(kHeight);
        header_->latest = 0U;
        header_->magic = SHM_FRAME_MAGIC;
    }

    static std::size_t regionBytes() noexcept { return sizeof(shm_frame_hdr) + (2U * static_cast<std::size_t>(kWidth) * static_cast<std::size_t>(kHeight) * 4U); }

    /* Frame number n (1, 2, ...) goes to slot n&1. Returns the bytes copied. */
    std::size_t publish(const PixelBuffer& frame, std::uint64_t n)
    {
        const std::size_t slot = static_cast<std::size_t>(n & 1U);
        std::size_t copied = pixelBytes_;
        if (changedOnly_ && shadowOk_[slot]) {
            copied = copyChanged(slots_[slot], shadows_[slot].bytes(), frame.bytes());
        } else {
            std::memcpy(slots_[slot], frame.bytes(), pixelBytes_);
            std::memcpy(shadows_[slot].bytes(), frame.bytes(), pixelBytes_);
            shadowOk_[slot] = true;   // not trusted until the slot has been written in full once
        }
        if (verify_ && ((n % 50U) == 0U)) {   // read the slot back (slow, from device memory) and compare it with the frame just drawn
            std::memcpy(check_.bytes(), slots_[slot], pixelBytes_);
            ++verified_;
            if (std::memcmp(check_.bytes(), frame.bytes(), pixelBytes_) != 0) {
                ++mismatches_;
                std::cout << "lx_ui: VERIFY frame " << n << ": the slot differs from the frame" << std::endl;
            }
        }
        std::atomic_thread_fence(std::memory_order_seq_cst);
        header_->latest = n;
        return copied;
    }

    std::uint64_t verified() const noexcept { return verified_; }
    std::uint64_t mismatches() const noexcept { return mismatches_; }

private:
    /* Copy to `dst` (a slot in the shared region) only what differs from `shadow` (a local copy of what that slot holds), row by row. In
     * each row the differing stretch is widened to whole 64-byte units, so every access to the shared region keeps the alignment of the
     * whole-frame copy (device memory faults on unaligned accesses). `shadow` is updated. Returns the number of bytes copied. */
    static std::size_t copyChanged(std::uint8_t* dst, std::uint8_t* shadow, const std::uint8_t* src)
    {
        const std::size_t rowBytes = static_cast<std::size_t>(kWidth) * 4U;   // a multiple of 64
        const std::size_t units = rowBytes / kUnit;
        std::size_t total = 0U;
        for (std::size_t y = 0U; y < static_cast<std::size_t>(kHeight); ++y) {
            const std::size_t row = y * rowBytes;
            std::size_t a = 0U;
            while ((a < units) && (std::memcmp(src + row + (a * kUnit), shadow + row + (a * kUnit), kUnit) == 0)) {
                ++a;
            }
            if (a == units) {
                continue;   // the row is unchanged
            }
            std::size_t b = units;
            while (std::memcmp(src + row + ((b - 1U) * kUnit), shadow + row + ((b - 1U) * kUnit), kUnit) == 0) {
                --b;
            }
            const std::size_t from = row + (a * kUnit);
            const std::size_t length = (b - a) * kUnit;
            std::memcpy(dst + from, src + from, length);
            std::memcpy(shadow + from, src + from, length);
            total += length;
        }
        return total;
    }

    shm_frame_hdr* header_;
    std::size_t pixelBytes_;
    std::array<std::uint8_t*, 2> slots_;
    std::array<PixelBuffer, 2> shadows_;   // what each slot holds
    std::array<bool, 2> shadowOk_{{false, false}};
    PixelBuffer check_;
    bool changedOnly_;
    bool verify_;
    std::uint64_t verified_{0U};
    std::uint64_t mismatches_{0U};
};

void sleepUntil(double target)
{
    const double wait = target - now();
    if (wait > 0.0) {
        std::this_thread::sleep_for(std::chrono::duration<double>(wait));
    }
}

}  // namespace

int main(int argc, char** argv)
{
    Options options;
    if (!parseOptions(argc, argv, options)) {
        std::cerr << "usage: " << argv[0] << " factory-hex frames-name touch-name seconds fps [full] [verify] [track=<file>] [viz-delay=<ms>] [autoplay]\n";
        return 2;
    }
    const PhysicalMemory memory;
    if (!memory.ok()) {
        std::cerr << "cannot open /dev/mem\n";
        return 1;
    }
    const FactoryPage factory(memory, options.factory);
    if (!factory.valid()) {
        std::cout << "lx_ui: bad factory signature" << std::endl;
        return 1;
    }

    const Region frames = factory.create(options.framesName.c_str(), FramePublisher::regionBytes());
    const Region touch = factory.create(options.touchName.c_str(), sizeof(shm_touch_ring));
    if (!frames.valid() || !touch.valid()) {
        return 1;
    }
    FramePublisher publisher(frames, options.changedOnly, options.verify);
    TouchReader touchReader(touch.at<shm_touch_ring>(0U));
    touchReader.initialise();

    // the vehicle's motion, which the QNX host copies in (tests/shm_vehicle.h); without the region the attitude screen has no data
    const Region vehicle = factory.create("lxvehicle", sizeof(shm_vehicle));
    std::optional<sdv::ui::VehicleReader> vehicleReader;
    if (vehicle.valid()) {
        vehicleReader.emplace(*vehicle.at<shm_vehicle>(0U));
    }

#ifdef SDV_LOG_APP
    // the safety path's record, which the QNX host copies in (tests/shm_log.h; development builds only)
    const Region record = factory.create("lxlog", sizeof(shm_log));
    std::unique_ptr<sdv::ui::LogReader> logReader;
    if (record.valid()) {
        logReader = std::make_unique<sdv::ui::LogReader>(*record.at<shm_log>(0U));
    }
#endif

    AudioPlayer audio;
    bool haveAudio = false;
    if (!options.track.empty()) {   // the audio ring is made only if a track was named and loads
        const Region ring = factory.create("lxaudio", sizeof(shm_audio_ring));
        haveAudio = ring.valid() && audio.start(ring.at<shm_audio_ring>(0U), options.track);
    }
    std::cout << "lx_ui: frames " << kWidth << 'x' << kHeight << " at " << std::fixed << std::setprecision(0) << options.fps << " fps, copy memcpy"
              << (options.changedOnly ? ", changed parts only" : ", whole frame") << std::endl;

    Infotainment ui;
    if (!ui.init()) {
        std::cerr << "lx_ui: a font could not be baked\n";
        return 1;
    }
    ui.attitude().useVehicle();
    if (haveAudio) {   // the music application shows the real track as the first entry of its list
        ui.music().setTrackInfo(audio.title(), audio.seconds(), audio.kind());
    }
    const std::size_t pixelCount = static_cast<std::size_t>(kWidth) * static_cast<std::size_t>(kHeight);
    PixelBuffer back(pixelCount);
    PixelBuffer background(pixelCount);
    const Canvas backCanvas(back.pixels(), kWidth, kHeight, kWidth);
    const Canvas backgroundCanvas(background.pixels(), kWidth, kHeight, kWidth);
    ui.drawBackground(backgroundCanvas);

    std::uint32_t lastSeq = 0U;
    std::uint32_t rearAnswered = 0U;   // the motion sample last answered with a rear angle
    std::uint32_t seqGaps = 0U;
    std::uint64_t events = 0U;
    const double t0 = now();
    double tLog = t0;
    double tNext = t0;
    double tPrev = t0;
    double drawTime = 0.0;
    double copyTime = 0.0;
    std::size_t copied = 0U;
    std::uint64_t n = 0U;
    std::uint64_t nLog = 0U;
    while ((options.seconds <= 0.0) || ((now() - t0) < options.seconds)) {
        touch_event e{};
        while (touchReader.next(e)) {   // touch: parse every event the host queued
            if ((lastSeq != 0U) && (e.seq != (lastSeq + 1U))) {
                ++seqGaps;
            }
            lastSeq = e.seq;
            ++events;
            if ((e.state >= static_cast<std::uint32_t>(TouchPhase::Down)) && (e.state <= static_cast<std::uint32_t>(TouchPhase::Up))) {   // anything else is not an event
                ui.touch(e.x, e.y, static_cast<TouchPhase>(e.state));
            }
        }
        touchReader.refreshHeader();
        const double d0 = now();
        if (vehicleReader) {
            ui.attitude().setData(vehicleReader->read(d0));
            ui.cruise().setData(vehicleReader->cruise());
            std::uint32_t proposal = 0U;
            if (ui.cruise().takeProposal(proposal)) {
                vehicleReader->propose(proposal);
            }
            // Rear steering, step 1 (docs/architecture/rear_steering.md): the link's latency only. Each new motion sample is answered with a rear angle of 0,
            // which the safety core receives and does not apply; the rear-steering application replaces this.
            const sdv::ui::RearData& rear = vehicleReader->rear();
            if (rear.current && (rear.motionCounter != rearAnswered)) {
                rearAnswered = rear.motionCounter;
                vehicleReader->askRear(0, rear.motionCounter);
            }
        }
#ifdef SDV_LOG_APP
        if (logReader) {
            logReader->read(d0, ui.logs().book());
            std::uint32_t request = 0U;
            if (ui.logs().takeRequest(request)) {
                logReader->ask(request);
            }
        }
#endif
        ui.tick(d0 - t0, d0 - tPrev);
        tPrev = d0;
        if (haveAudio) {   // the music application and the knob drive the audio thread
            audio.set(options.autoplay || ui.playing(), ui.volume(), ui.track());
            ui.music().setSpectrum(audio.spectrum(options.vizDelayMs));
        }
        std::memcpy(back.bytes(), background.bytes(), back.size());
        ui.draw(backCanvas);
        drawTime += now() - d0;
        ++n;
        const double c0 = now();
        copied += publisher.publish(back, n);
        copyTime += now() - c0;
        if (options.fps > 0.0) {
            tNext += 1.0 / options.fps;
            if (tNext > now()) {
                sleepUntil(tNext);
            } else {
                tNext = now();
            }
        }
        const double t = now();
        if ((t - tLog) >= 2.0) {
            const double frames2 = static_cast<double>(n - nLog);
            std::cout << "lx_ui: " << std::fixed << std::setprecision(1) << (frames2 / (t - tLog)) << " fps, draw " << (1000.0 * drawTime / frames2) << " ms, copy "
                      << (1000.0 * copyTime / frames2) << " ms (" << std::setprecision(0) << (100.0 * static_cast<double>(copied) / (static_cast<double>(back.size()) * frames2))
                      << "% of the frame), touch events parsed " << events << ", sequence gaps " << seqGaps << ", host dropped " << touchReader.dropped() << std::endl;
            if (options.verify) {
                std::cout << "lx_ui: verified " << publisher.verified() << " frames, " << publisher.mismatches() << " mismatches" << std::endl;
            }
            tLog = t;
            nLog = n;
            drawTime = 0.0;
            copyTime = 0.0;
            copied = 0U;
        }
    }
    return 0;
}
