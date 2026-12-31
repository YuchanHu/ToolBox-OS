#pragma once
#include "protocol.h"
#include <array>
#include <string>

namespace toolbox::lighting {
struct Device {
    Brand brand = Brand::Inkee;
    std::array<uint8_t, 6> address{};
    uint8_t address_type = 0;
    int rssi = 0;
    char name[40]{};
    char product[12]{};
    Capability caps{};
    uint16_t channel = 0;
    uint8_t group = 0;
    uint16_t controller = 0;
    YnVariant variant = YnVariant::Modern;
    uint16_t target = 0xffff;
    uint16_t mesh_address = 0;
    uint16_t mesh_element = 0;
    uint16_t mesh_company = 0;
    uint16_t mesh_model = 0;
    std::array<uint8_t, 16> uuid{};
    uint16_t universe = 0;
};
enum class Phase { Off, Starting, Scanning, Connecting, Ready, Sending, Error };
struct RadioState {
    Phase phase = Phase::Off;
    std::string message;
    std::vector<Device> devices;
    Device selected;
    bool selected_valid = false;
    bool channel_known = false;
    Report report{};
};
const char *brand_name(Brand brand);
bool is_broadcast(Brand brand);
bool is_mesh(Brand brand);
void start(Brand brand);
void stop();
void stop_discovery(bool keep_candidates = false);
bool inspect(const Device &device, RadioState &result);
bool activate(const Device &device, bool refresh = false);
void forget(const Device &device);
void tick();
void defer_readback();
RadioState status();
void connect(const Device &device);
void set_channel(uint16_t channel);
void send(const State &state, bool force = false);
void pair_inkee();
} // namespace toolbox::lighting
