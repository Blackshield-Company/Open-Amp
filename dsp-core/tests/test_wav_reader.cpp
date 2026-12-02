#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "openamp/wav_reader.h"
#include "openamp/ir_loader.h"
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <thread>

using Catch::Approx;
using namespace openamp;

namespace {

void put16(std::string& s, uint16_t v) { s.push_back(char(v & 0xFF)); s.push_back(char(v >> 8)); }
void put32(std::string& s, uint32_t v) { for (int i = 0; i < 4; ++i) s.push_back(char((v >> (8 * i)) & 0xFF)); }

std::string chunk(const char* id, const std::string& body) {
    std::string c(id, 4);
    put32(c, static_cast<uint32_t>(body.size()));
    c += body;
    if (body.size() & 1) c.push_back('\0');
    return c;
}

std::string fmtBody(uint16_t format, uint16_t channels, uint32_t rate, uint16_t bits) {
    std::string b;
    put16(b, format); put16(b, channels); put32(b, rate);
    put32(b, rate * channels * (bits / 8 ? bits / 8 : 1));
    put16(b, static_cast<uint16_t>(channels * (bits / 8 ? bits / 8 : 1)));
    put16(b, bits);
    return b;
}

std::string riff(const std::string& chunks) {
    std::string w = "RIFF";
    put32(w, static_cast<uint32_t>(4 + chunks.size()));
    return w + "WAVE" + chunks;
}

std::string pcm16(size_t n, int16_t value = 16384) {
    std::string d;
    for (size_t i = 0; i < n; ++i) put16(d, static_cast<uint16_t>(value));
    return d;
}

std::string writeTemp(const std::string& name, const std::string& bytes) {
    std::string path = "/tmp/openamp_test_" + name + ".wav";
    std::ofstream(path, std::ios::binary) << bytes;
    return path;
}

}  // namespace

TEST_CASE("WAV reader - valid files", "[wav_reader]") {
    WavData wav;
    std::string err;

    SECTION("16-bit PCM mono") {
        auto p = writeTemp("pcm16", riff(chunk("fmt ", fmtBody(1, 1, 48000, 16)) + chunk("data", pcm16(100))));
        REQUIRE(readWav(p, wav, err));
        REQUIRE(wav.samples.size() == 100);
        REQUIRE(wav.samples[0] == Approx(0.5f));
        std::remove(p.c_str());
    }

    SECTION("32-bit IEEE float (format 3) is accepted") {
        std::string d;
        float f = 0.25f; uint32_t raw; std::memcpy(&raw, &f, 4);
        for (int i = 0; i < 10; ++i) put32(d, raw);
        auto p = writeTemp("float32", riff(chunk("fmt ", fmtBody(3, 1, 48000, 32)) + chunk("data", d)));
        REQUIRE(readWav(p, wav, err));
        REQUIRE(wav.samples.size() == 10);
        REQUIRE(wav.samples[3] == Approx(0.25f));
        std::remove(p.c_str());
    }

    SECTION("32-bit integer PCM is read as integer, not float") {
        std::string d;
        for (int i = 0; i < 4; ++i) put32(d, 0x40000000u);  // 0.5 full scale
        auto p = writeTemp("int32", riff(chunk("fmt ", fmtBody(1, 1, 48000, 32)) + chunk("data", d)));
        REQUIRE(readWav(p, wav, err));
        REQUIRE(wav.samples[0] == Approx(0.5f));
        std::remove(p.c_str());
    }

    SECTION("odd-sized chunk before data honours the pad byte") {
        auto p = writeTemp("pad", riff(chunk("fmt ", fmtBody(1, 1, 48000, 16)) + chunk("LIST", "abc") +
                                        chunk("data", pcm16(8))));
        REQUIRE(readWav(p, wav, err));
        REQUIRE(wav.samples.size() == 8);
        std::remove(p.c_str());
    }

    SECTION("data chunk before fmt") {
        auto p = writeTemp("datafirst", riff(chunk("data", pcm16(8)) + chunk("fmt ", fmtBody(1, 1, 44100, 16))));
        REQUIRE(readWav(p, wav, err));
        REQUIRE(wav.samples.size() == 8);
        REQUIRE(wav.sampleRate == 44100);
        std::remove(p.c_str());
    }
}

TEST_CASE("WAV reader - malformed files are rejected or clamped", "[wav_reader]") {
    WavData wav;
    std::string err;

    SECTION("odd data size does not overflow (16-bit)") {
        auto p = writeTemp("odd16", riff(chunk("fmt ", fmtBody(1, 1, 48000, 16)) + chunk("data", pcm16(500) + "\x7f")));
        REQUIRE(readWav(p, wav, err));
        REQUIRE(wav.samples.size() == 500);
        std::remove(p.c_str());
    }

    SECTION("data size larger than the file is clamped") {
        std::string c = chunk("fmt ", fmtBody(1, 1, 48000, 16)) + "data";
        put32(c, 0xFFFFFFF0u);
        c += pcm16(10);
        auto p = writeTemp("trunc", riff(c));
        REQUIRE(readWav(p, wav, err));
        REQUIRE(wav.samples.size() == 10);
        std::remove(p.c_str());
    }

    SECTION("bit depth below 8 is rejected (no division by zero)") {
        auto p = writeTemp("bits4", riff(chunk("fmt ", fmtBody(1, 1, 48000, 4)) + chunk("data", std::string(100, '\x11'))));
        REQUIRE_FALSE(readWav(p, wav, err));
        std::remove(p.c_str());
    }

    SECTION("zero sample rate or channels is rejected") {
        auto p = writeTemp("sr0", riff(chunk("fmt ", fmtBody(1, 1, 0, 16)) + chunk("data", pcm16(8))));
        REQUIRE_FALSE(readWav(p, wav, err));
        auto q = writeTemp("ch0", riff(chunk("fmt ", fmtBody(1, 0, 48000, 16)) + chunk("data", pcm16(8))));
        REQUIRE_FALSE(readWav(q, wav, err));
        std::remove(p.c_str());
        std::remove(q.c_str());
    }

    SECTION("short fmt chunk is rejected") {
        auto p = writeTemp("shortfmt", riff(chunk("fmt ", std::string("\x01\x00\x01\x00", 4)) + chunk("data", pcm16(8))));
        REQUIRE_FALSE(readWav(p, wav, err));
        std::remove(p.c_str());
    }

    SECTION("not a WAV") {
        auto p = writeTemp("junk", "hello");
        REQUIRE_FALSE(readWav(p, wav, err));
        std::remove(p.c_str());
    }
}

TEST_CASE("IRLoader - loading an IR while audio is processing", "[ir_loader]") {
    std::string shortIr, longIr;
    for (int i = 0; i < 200; ++i) put16(shortIr, static_cast<uint16_t>(int16_t(30000 * std::exp(-i / 50.0))));
    for (int i = 0; i < 4000; ++i) put16(longIr, static_cast<uint16_t>(int16_t(30000 * std::exp(-i / 500.0))));
    auto s = writeTemp("ir_short", riff(chunk("fmt ", fmtBody(1, 1, 48000, 16)) + chunk("data", shortIr)));
    auto l = writeTemp("ir_long", riff(chunk("fmt ", fmtBody(1, 1, 48000, 16)) + chunk("data", longIr)));

    IRLoader ir;
    ir.prepare(48000, 256);
    ir.setEnabled(true);
    std::string err;
    REQUIRE(ir.loadIR(s, err));

    std::atomic<bool> stop{false};
    std::thread audio([&] {
        std::vector<float> buf(256);
        AudioBuffer b{buf.data(), 1, 256, 48000};
        while (!stop) {
            std::fill(buf.begin(), buf.end(), 0.1f);
            ir.process(b);
            // A real audio callback leaves gaps between blocks.
            std::this_thread::sleep_for(std::chrono::microseconds(50));
        }
    });
    bool allOk = true;
    for (int i = 0; i < 100; ++i) allOk = ir.loadIR(i % 2 ? l : s, err) && allOk;
    stop = true;
    audio.join();

    REQUIRE(allOk);
    REQUIRE(ir.isIRLoaded());
    REQUIRE(ir.getIRName() == "openamp_test_ir_long.wav");  // last load (i = 99)
    std::remove(s.c_str());
    std::remove(l.c_str());
}
