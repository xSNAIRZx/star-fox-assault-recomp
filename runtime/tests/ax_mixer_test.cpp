#include "hw/ax.h"
#include "runtime.h"

#include <array>
#include <cstdio>
#include <cstdlib>

namespace {

constexpr uint32_t Commands = 0x100;
constexpr uint32_t Parameters = 0x200;
constexpr uint32_t Setup = 0x400;
constexpr uint32_t Main = 0x1000;
constexpr uint32_t AuxA = 0x1800;
constexpr uint32_t AuxB = 0x2000;
constexpr uint32_t Silence = 0x2800;
constexpr uint32_t FrameSamples = 160;
constexpr uint32_t ChannelBytes = FrameSamples * 4;
constexpr uint16_t Sample = 4096;
constexpr uint16_t Gain = 0x8000;
constexpr uint16_t GainDelta = 16;

std::array<uint8_t, 0x3000> memory{};

void run_voice(uint16_t mixer_control) {
    memory.fill(0);
    mem_w16(Parameters + 2 * 4, 2);  // Keep the same sample and skip interpolation.
    mem_w16(Parameters + 2 * 6, mixer_control);
    mem_w16(Parameters + 2 * 7, 1);  // Voice running.
    mem_w16(Parameters + 2 * 50, Gain);
    mem_w16(Parameters + 2 * 89, Sample);
    for (uint32_t output = 0; output < 9; ++output) {
        mem_w16(Parameters + 2 * (9 + 2 * output), Gain);
        mem_w16(Parameters + 2 * (10 + 2 * output), GainDelta);
    }

    uint32_t address = Commands;
    auto word = [&](uint16_t value) { mem_w16(address, value); address += 2; };
    auto pointer = [&](uint32_t value) { mem_w32(address, value); address += 4; };
    word(0x00); pointer(Setup);                 // Clear mix buffers.
    word(0x02); pointer(Parameters);            // Set parameter block address.
    word(0x03);                                 // Mix the voice.
    word(0x04); pointer(AuxA); pointer(Silence); // Upload AuxA without a return signal.
    word(0x05); pointer(AuxB); pointer(Silence); // Upload AuxB without a return signal.
    word(0x06); pointer(Main);                  // Upload main outputs.
    word(0x0F);
    ax_process_cmdlist(Commands, static_cast<uint16_t>(address - Commands));
}

void expect_channel(uint32_t bus, uint32_t channel, bool enabled, bool ramps = false) {
    const uint32_t first = mem_r32(bus + channel * ChannelBytes);
    const uint32_t last = mem_r32(bus + channel * ChannelBytes + (FrameSamples - 1) * 4);
    const uint32_t expected_first = enabled ? Sample : 0;
    const uint32_t expected_last = ramps ? Sample + 2 * (FrameSamples - 1) : expected_first;
    if (first != expected_first || last != expected_last) {
        std::fprintf(stderr, "bus %04X channel %u: got %u..%u, expected %u..%u\n",
                     bus, channel, first, last, expected_first, expected_last);
        std::exit(1);
    }
}

}  // namespace

uint8_t* g_mem = memory.data();
uint32_t vm_translate(uint32_t address, int) { return address & 0x3FFFFFFFu; }
uint8_t* g_aram = nullptr;
bool g_log_enabled[LOG_COUNT]{};
void log_msg(LogCat, const char*, ...) {}

int main() {
    ax_init(0x3DAF59B9);
    run_voice(0x0033);  // GF7E01 voice sent to main and to the portrait's AuxA meter.
    expect_channel(Main, 0, true);
    expect_channel(Main, 1, true);
    expect_channel(Main, 2, false);
    expect_channel(AuxA, 0, true);
    expect_channel(AuxA, 1, true);
    expect_channel(AuxA, 2, false);
    expect_channel(AuxB, 0, false);

    run_voice(0x7ADC);  // DPL2 with asymmetric sends and separate ramp groups.
    expect_channel(Main, 0, false);
    expect_channel(Main, 1, false);
    expect_channel(Main, 2, true, true);
    expect_channel(AuxA, 0, true, true);
    expect_channel(AuxA, 1, false);
    expect_channel(AuxA, 2, true);
    expect_channel(AuxB, 0, true, true);
    expect_channel(AuxB, 1, false);
    expect_channel(AuxB, 2, true, true);

    ax_init(0x4E8A8B21);
    run_voice(0x000D);  // The compact layout enables both main channels and ramps all sends.
    for (uint32_t channel = 0; channel < 3; ++channel) {
        expect_channel(Main, channel, true, true);
        expect_channel(AuxA, channel, true, true);
        expect_channel(AuxB, channel, false);
    }
}
