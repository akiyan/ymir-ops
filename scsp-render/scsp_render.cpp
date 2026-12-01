// Runs a Saturn sound driver on Ymir's SCSP and MC68EC000 and records its audio and slot activity.
//
//   OUT/mix.raw     the SCSP's output, stereo signed 16-bit at 44.1 kHz (with the DSP's effects)
//   OUT/slots.raw   each of the 32 slots' output for each sample (32 x signed 16-bit, after EG and TL,
//                   before the direct send level and pan)
//   OUT/keyon.txt   every KYONEX while recording: the sample (counted in mix.raw), the slots keyed on and,
//                   per slot, its 24 register bytes and optional sound RAM record
//   OUT/frames.txt  every 1/60 s: the 24 register bytes of every slot (send levels and pan move)
//
// usage: scsp_render OUT SECONDS [--slot-records=ADDRESS,SIZE] LOAD... -- COMMAND...
//   --slot-records reads 32 consecutive records of SIZE bytes from ADDRESS in sound RAM (hex).
//   LOAD     ADDRESS=FILE: a file put into sound RAM (hex address)
//   COMMAND  WAIT=FRAMES or a host command as comma-separated hex bytes.
//            The tool writes the command to the block at 0x700 and waits up to 120 frames.
//
// No BIOS: the SH-2s spin in a two-instruction loop. Sound RAM, the driver and the data are the
// user's; nothing here comes from a disc.

#include <ymir/sys/saturn.hpp>
#include <ymir/debug/scsp_tracer_base.hpp>

#include <array>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

using namespace ymir;

static constexpr uint32 kSoundRAM = 0x25A00000;
static constexpr uint32 kSCSPRegs = 0x25B00000;

struct SlotRecords {
    uint32 address = 0;
    uint32 size = 0;
};

static bool parseSlotRecords(std::string_view spec, SlotRecords &records) {
    const size_t separator = spec.find(',');
    if (separator == spec.npos) {
        return false;
    }
    const char *comma = spec.data() + separator;
    const char *end = spec.data() + spec.size();
    const auto address = std::from_chars(spec.data(), comma, records.address, 16);
    const auto size = std::from_chars(comma + 1, end, records.size, 16);
    return address.ec == std::errc{} && address.ptr == comma &&
           size.ec == std::errc{} && size.ptr == end &&
           records.address < m68k::kM68KWRAMSize && records.size > 0 &&
           records.size <= (m68k::kM68KWRAMSize - records.address) / 32;
}

struct Tracer final : debug::ISCSPTracer {
    Saturn *saturn = nullptr;
    FILE *keyon = nullptr;
    uint64 sample = 0;
    const uint64 *recorded = nullptr;
    const bool *recording = nullptr;
    std::array<sint16, 32> slots{};
    SlotRecords slotRecords;

    void SlotSample(uint32 index, sint16 value) override {
        slots[index & 31] = value;
    }

    void KeyOnExecute(uint32 mask) override {
        if (!keyon || !*recording) {
            return;
        }
        std::fprintf(keyon, "%llu %08x", (unsigned long long)*recorded, mask);
        for (uint32 s = 0; s < 32; ++s) {
            if (!(mask >> s & 1)) {
                continue;
            }
            std::fprintf(keyon, " %u:", s);
            for (uint32 b = 0; b < 24; ++b) {
                std::fprintf(keyon, "%02x", saturn->mainBus.Peek<uint8>(kSCSPRegs + s * 0x20 + b));
            }
            if (slotRecords.size > 0) {
                std::fputc('/', keyon);
                const uint32 address = kSoundRAM + slotRecords.address + s * slotRecords.size;
                for (uint32 b = 0; b < slotRecords.size; ++b) {
                    std::fprintf(keyon, "%02x", saturn->mainBus.Peek<uint8>(address + b));
                }
            }
        }
        std::fputc('\n', keyon);
    }
};

static std::vector<uint8> readFile(const char *path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        std::fprintf(stderr, "cannot read %s\n", path);
        std::exit(1);
    }
    return {std::istreambuf_iterator<char>(in), {}};
}

int main(int argc, char **argv) {
    if (argc < 4) {
        std::fprintf(stderr, "usage: %s OUT SECONDS [--slot-records=ADDRESS,SIZE] ADDRESS=FILE... -- COMMAND...\n", argv[0]);
        return 2;
    }
    const std::string out = argv[1];
    const double seconds = std::atof(argv[2]);

    Tracer tracer;
    int arg = 3;
    constexpr std::string_view slotRecordsOption = "--slot-records=";
    if (const std::string_view option = argv[arg]; option.starts_with(slotRecordsOption)) {
        if (!parseSlotRecords(option.substr(slotRecordsOption.size()), tracer.slotRecords)) {
            std::fprintf(stderr, "--slot-records needs a hex address and size for 32 records within sound RAM\n");
            return 2;
        }
        ++arg;
    }

    auto saturn = std::make_unique<Saturn>();
    // An IPL that only spins: reset PC 0x100, SP 0x06001000; at 0x100 "bra $" with a nop.
    static std::array<uint8, sys::kIPLSize> ipl{};
    const uint8 head[] = {0x00, 0x00, 0x01, 0x00, 0x06, 0x00, 0x10, 0x00};
    std::memcpy(ipl.data(), head, sizeof head);
    ipl[0x100] = 0xAF; ipl[0x101] = 0xFE; ipl[0x102] = 0x00; ipl[0x103] = 0x09;
    saturn->LoadIPL(ipl);
    saturn->EnableDebugTracing(true);
    saturn->Reset(true);

    tracer.saturn = saturn.get();
    saturn->SCSP.UseTracer(&tracer);

    FILE *mix = std::fopen((out + "/mix.raw").c_str(), "wb");
    FILE *slots = std::fopen((out + "/slots.raw").c_str(), "wb");
    FILE *frames = std::fopen((out + "/frames.txt").c_str(), "w");
    tracer.keyon = std::fopen((out + "/keyon.txt").c_str(), "w");
    if (!mix || !slots || !frames || !tracer.keyon) {
        std::fprintf(stderr, "cannot write into %s\n", out.c_str());
        return 1;
    }
    struct Recorder {
        Tracer *tracer;
        FILE *mix;
        FILE *slots;
        bool recording = false;
        uint64 recorded = 0;
    } recorder{&tracer, mix, slots};
    saturn->SCSP.SetSampleCallback({&recorder, [](sint16 left, sint16 right, void *ctx) {
        auto &r = *static_cast<Recorder *>(ctx);
        if (r.recording) {
            const sint16 lr[2] = {left, right};
            std::fwrite(lr, sizeof lr, 1, r.mix);
            std::fwrite(r.tracer->slots.data(), sizeof(sint16), 32, r.slots);
            ++r.recorded;
        }
        ++r.tracer->sample;
    }});
    bool &recording = recorder.recording;
    uint64 &recorded = recorder.recorded;
    tracer.recorded = &recorder.recorded;
    tracer.recording = &recorder.recording;

    for (; arg < argc && std::strcmp(argv[arg], "--") != 0; ++arg) {
        const char *eq = std::strchr(argv[arg], '=');
        if (!eq) {
            std::fprintf(stderr, "bad load %s\n", argv[arg]);
            return 2;
        }
        const uint32 address = std::strtoul(std::string(argv[arg], eq - argv[arg]).c_str(), nullptr, 16);
        const auto data = readFile(eq + 1);
        for (size_t i = 0; i < data.size(); ++i) {
            saturn->mainBus.Poke<uint8>(kSoundRAM + address + i, data[i]);
        }
        std::fprintf(stderr, "loaded %zu bytes at 0x%05x from %s\n", data.size(), address, eq + 1);
    }
    saturn->SCSP.SetCPUEnabled(true);

    auto runFrames = [&](int count) {
        for (int i = 0; i < count; ++i) {
            saturn->RunFrame();
            if (recording) {
                std::fprintf(frames, "%llu", (unsigned long long)recorded);
                for (uint32 s = 0; s < 32; ++s) {
                    std::fputc(' ', frames);
                    for (uint32 b = 0; b < 24; ++b) {
                        std::fprintf(frames, "%02x", saturn->mainBus.Peek<uint8>(kSCSPRegs + s * 0x20 + b));
                    }
                }
                std::fputc('\n', frames);
            }
        }
    };
    runFrames(30);

    for (++arg; arg < argc; ++arg) {
        if (std::strncmp(argv[arg], "WAIT=", 5) == 0) {
            runFrames(std::atoi(argv[arg] + 5));
            continue;
        }
        std::vector<uint8> bytes;
        for (const char *p = argv[arg]; *p;) {
            char *end;
            bytes.push_back(static_cast<uint8>(std::strtoul(p, &end, 16)));
            p = *end == ',' ? end + 1 : end;
        }
        const bool last = arg == argc - 1;
        if (last) {
            recording = true;
        }
        // Parameters first, the command byte last: the driver acts once byte 0 is non-zero.
        const uint32 block = kSoundRAM + 0x700;
        for (size_t i = bytes.size(); i-- > 0;) {
            saturn->mainBus.Poke<uint8>(block + i, bytes[i]);
        }
        int waited = 0;
        while (saturn->mainBus.Peek<uint8>(block) != 0 && waited < 120) {
            runFrames(1);
            ++waited;
        }
        std::fprintf(stderr, "command %02x taken after %d frames\n", bytes[0], waited);
    }
    recording = true;
    const uint64 wanted = static_cast<uint64>(seconds * 44100);
    while (recorded < wanted) {
        runFrames(1);
    }
    std::fclose(mix);
    std::fclose(slots);
    std::fclose(frames);
    std::fclose(tracer.keyon);
    std::fprintf(stderr, "%llu samples\n", (unsigned long long)recorded);
    return 0;
}
