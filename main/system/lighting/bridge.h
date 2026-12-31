#pragma once
#include "radio.h"

namespace toolbox::lighting::bridge {
enum class Result { Busy, Accepted, Datagram, Offline, Failed, NoMemory, Cancelled };
uint32_t submit(const Device &d, const State &value);
Result poll(uint32_t token);
void cancel();
inline Bytes artnet(uint16_t universe, uint8_t sequence, const std::array<uint8_t, 512> &levels) {
    Bytes packet{'A',
                 'r',
                 't',
                 '-',
                 'N',
                 'e',
                 't',
                 0,
                 0,
                 0x50,
                 0,
                 14,
                 sequence,
                 0,
                 uint8_t(universe),
                 uint8_t(universe >> 8),
                 2,
                 0};
    packet.insert(packet.end(), levels.begin(), levels.end());
    return packet;
}
} // namespace toolbox::lighting::bridge
