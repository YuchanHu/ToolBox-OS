#include "bridge.h"
#include <hal/hal.h>
#include <esp_http_client.h>
#include <esp_attr.h>
#include <lwip/sockets.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <atomic>
#include <cstdio>
#include <memory>

namespace toolbox::lighting::bridge {
namespace {
struct Job {
    Device lamp;
    State value;
    uint32_t token;
};
std::atomic<uint32_t> generation{0};
std::atomic<Result> outcome{Result::Cancelled};
std::atomic<bool> busy{false};
struct Universe {
    std::array<uint8_t, 6> host{};
    uint16_t number = 0;
    uint8_t sequence = 0;
    std::array<uint8_t, 512> levels{};
};
EXT_RAM_BSS_ATTR Universe universes[8];
bool post(const char *host, uint16_t addr, const char *action, int level) {
    char url[96], body[28]{};
    snprintf(url, sizeof(url), "http://%s/lights/0x%04x/%s", host, addr, action);
    if (level >= 0)
        snprintf(body, sizeof(body), "{\"value\":%d}", level);
    esp_http_client_config_t config{};
    config.url = url;
    config.method = HTTP_METHOD_POST;
    config.timeout_ms = 1800;
    config.disable_auto_redirect = true;
    auto client = esp_http_client_init(&config);
    if (!client)
        return false;
    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_post_field(client, body, strlen(body));
    auto r = esp_http_client_perform(client);
    int code = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);
    return r == ESP_OK && code >= 200 && code < 300;
}
Result transmit(const Job &job) {
    auto &d = job.lamp;
    auto &ip = d.address;
    auto wifi = GetHAL().getWifiStatus();
    if (!wifi.connected || wifi.configMode || wifi.badgeMode)
        return Result::Offline;
    if (generation != job.token)
        return Result::Cancelled;
    char host[20];
    snprintf(host, sizeof(host), "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
    int b = job.value.power ? job.value.brightness : 0;
    if (d.brand == Brand::Http) {
        bool ok = b ? post(host, d.channel, "brightness", (b + 5) / 10) : post(host, d.channel, "off", -1);
        if (ok && b && generation == job.token && GetHAL().getWifiStatus().connected)
            ok = post(host, d.channel, "on", -1);
        return ok ? Result::Accepted : Result::Failed;
    }
    if (!d.channel || d.channel > 512 || d.universe > 32767)
        return Result::Failed;
    Universe *u = nullptr;
    for (auto &item : universes) {
        if (item.host == ip && item.number == d.universe) {
            u = &item;
            break;
        }
        if (!item.host[0])
            u = &item;
    }
    if (!u)
        return Result::NoMemory;
    u->host = ip;
    u->number = d.universe;
    if (!++u->sequence)
        ++u->sequence;
    auto levels = u->levels;
    levels[d.channel - 1] = (b * 255 + 500) / 1000;
    auto packet = artnet(d.universe, u->sequence, levels);
    sockaddr_in target{};
    target.sin_family = AF_INET;
    target.sin_port = htons(6454);
    target.sin_addr.s_addr = inet_addr(host);
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0)
        return Result::Failed;
    bool ok = generation == job.token &&
              sendto(fd, packet.data(), packet.size(), 0, reinterpret_cast<sockaddr *>(&target),
                     sizeof(target)) == int(packet.size());
    close(fd);
    if (ok)
        u->levels = levels;
    return ok ? Result::Datagram : Result::Failed;
}
void worker(void *arg) {
    auto *job = static_cast<Job *>(arg);
    auto r = transmit(*job);
    if (generation == job->token)
        outcome = r;
    delete job;
    busy = false;
    vTaskDelete(nullptr);
}
} // namespace
uint32_t submit(const Device &device, const State &value) {
    if (busy.exchange(true))
        return 0;
    uint32_t token = ++generation;
    outcome = Result::Busy;
    auto job = new (std::nothrow) Job{device, value, token};
    if (!job || xTaskCreate(worker, "light_net", 6144, job, 3, nullptr) != pdPASS) {
        delete job;
        outcome = Result::NoMemory;
        busy = false;
    }
    return token;
}
Result poll(uint32_t token) {
    return token == generation ? outcome.load() : Result::Cancelled;
}
void cancel() {
    ++generation;
}
} // namespace toolbox::lighting::bridge
