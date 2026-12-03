/* The fault from inside the Linux guest (docs/architecture/fault_injection.md, test 60; C++17, QNX): the agent tells the guest where the safety data really is,
 * the guest writes false values at that address (qnx/hypervisor/linux-guest/fault_hook), and the agent looks whether anything changed. The two talk through a
 * shared region that the guest makes. Part of the fault agent, so of development builds only.
 *
 * Words of the region's data page, 32 bits each (the guest's script has the same layout):
 *   0 magic, written by the guest when it listens   1 request number, written by the agent    2 address of the safety data's unused header word
 *   3 address of the remote's demands in it         4 number of the request carried out       5 writes made             6 what the guest read back
 *   7 what is asked: 0 write at the addresses, 1 take all of the guest's processor */
#ifndef SDV_FAULT_AGENT_LINUX_ATTACK_HPP
#define SDV_FAULT_AGENT_LINUX_ATTACK_HPP
#include <cstdint>

#include "vehicle_state.hpp"

namespace sdv::fault {

class LinuxAttack {
public:
    /* Asks the guest to attack `safety`, the agent's own mapping of the safety data. False if no guest is listening or the address cannot be told to it. */
    bool start(const sdv::core::Region& safety) noexcept;

    /* Asks the guest to take all of its processor until it is restarted (test 64). False if no guest is listening. */
    bool startBusy() noexcept;

    /* Call often while an attack may be under way. */
    void poll(const sdv::core::Region& safety) noexcept;

    /* What to report in place of `code`: nothing until the guest has said that it wrote, then the code, with sdv::injection::kBreachBit if the data changed. */
    std::uint16_t report(std::uint16_t code) const noexcept;

private:
    bool attach() noexcept;   // maps the region of a guest that is listening
    void release() noexcept;

    volatile std::uint32_t* words_ = nullptr;   // the data page of the guest's region, while an attack is under way
    void* mapped_ = nullptr;
    std::uint32_t request_ = 0U;
    bool written_ = false;
    bool breached_ = false;
};

}  // namespace sdv::fault
#endif
