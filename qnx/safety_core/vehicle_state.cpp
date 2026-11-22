#include "vehicle_state.hpp"

namespace sdv::core {

const char* rejectName(Reject reason)
{
    switch (reason) {
        case Reject::DecodeTooShort: return "decode: too short";
        case Reject::DecodeTooLong: return "decode: too long";
        case Reject::DecodeBadEncoding: return "decode: bad encoding";
        case Reject::DecodeBadLength: return "decode: bad length field";
        case Reject::DecodeBadCrc: return "decode: bad CRC";
        case Reject::DecodeBadVersion: return "decode: bad version";
        case Reject::DecodeBadChannel: return "decode: bad channel";
        case Reject::UnknownUnit: return "unit not paired";
        case Reject::TestChannel: return "test channel frame";
        case Reject::UnknownType: return "type not known for the unit";
        case Reject::BadLength: return "payload length wrong for the type";
        case Reject::Repeated: return "repeated counter";
        case Reject::Old: return "old counter (replay)";
        case Reject::TimestampBackwards: return "timestamp went backwards";
        case Reject::Count: break;
    }
    return "?";
}

void initialise(Region& region) noexcept
{
    region.sizeBytes = static_cast<uint32_t>(sizeof(Region));
    region.version = kRegionVersion;
    std::atomic_thread_fence(std::memory_order_release);
    region.magic = kRegionMagic;   // last
}

bool looksValid(const Region& region) noexcept
{
    return (region.magic == kRegionMagic) && (region.version == kRegionVersion) && (region.sizeBytes == sizeof(Region));
}

}  // namespace sdv::core
