/*
 * live_redetect_test -- a live FujiNet client is never run ahead to detect
 * its frame layout.
 *
 * Console::redetectFrameLayout() runs the cartridge for sixty frames and
 * loads the machine back. After a FujiNet boot that ran the booted client
 * against the real FujiNet, and load() cannot take its requests back: one
 * still out when the pass ended made the client's first real request get
 * dropped (the 2600 lobby waited out 12 s, then asked for a name it had).
 *
 * The probe is the CPU's instruction tap, which a load() cannot rewind: the
 * redetect must execute nothing under the CONFIG client with the link on,
 * and still runs a plain image, which proves the probe works.
 *
 * Copyright (C) 2026 Thomas Cherryhomes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <array>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <thread>

#include "Cart.hxx"
#include "Console.hxx"
#include "M6502.hxx"
#include "OSystem.hxx"
#include "System.hxx"

#include "StellaHost.hxx"

namespace {
  int failures = 0;

  void check(bool passed, const std::string& what)
  {
    std::printf("%s: %s\n", passed ? "ok" : "FAIL", what.c_str());
    if(!passed) ++failures;
  }

  bool waitFrames(StellaHost& host, int count, int timeoutMs)
  {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    const uInt64 start = host.frameCount();
    while(std::chrono::steady_clock::now() < deadline)
    {
      if(host.frameCount() >= start + static_cast<uInt64>(count)) return true;
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return false;
  }

  // A 2K image that loops on frames: VSYNC, then 256 lines.
  constexpr std::array<uInt8, 26> code = {
    0x78,             // F000 SEI
    0xD8,             // F001 CLD
    0xA9, 0x02,       // F002 LDA #2      frame:
    0x85, 0x00,       // F004 STA VSYNC
    0x85, 0x02,       // F006 STA WSYNC
    0x85, 0x02,       // F008 STA WSYNC
    0x85, 0x02,       // F00A STA WSYNC
    0xA9, 0x00,       // F00C LDA #0
    0x85, 0x00,       // F00E STA VSYNC
    0xA2, 0x00,       // F010 LDX #0
    0x85, 0x02,       // F012 STA WSYNC   256 lines
    0xCA,             // F014 DEX
    0xD0, 0xFB,       // F015 BNE $F012
    0x4C, 0x02, 0xF0, // F017 JMP $F002
  };

  bool writeImage(const std::filesystem::path& path)
  {
    std::array<uInt8, 2048> rom{};
    std::copy(code.begin(), code.end(), rom.begin());
    rom[0x7FC] = 0x00; rom[0x7FD] = 0xF0;   // RESET
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(rom.data()), rom.size());
    return static_cast<bool>(out);
  }

  // What Console::cartridgeSwapped() does after a FujiNet boot, with every
  // instruction it runs counted. Also says whether the cart is a live link.
  struct Probe { uInt64 instructions; bool external; };

  Probe redetect(StellaHost& host)
  {
    return host.withStella([](OSystem& os) {
      M6502& cpu = os.console().system().m6502();
      uInt64 count = 0;
      cpu.setInstructionTap([&count](uInt16, uInt8, uInt8, uInt8, uInt8, uInt8, uInt64) {
        ++count;
      });
      os.console().setFormat(0, true);
      cpu.setInstructionTap(nullptr);
      return Probe{ count, os.console().cartridge().hasExternalState() };
    });
  }

  bool run(const StellaHost::Config& cfg, const char* what, Probe& probe)
  {
    StellaHost host;
    std::string err;
    const bool started = host.start(cfg, err);
    check(started, std::string{"host starts "} + what);
    if(!started)
    {
      std::printf("error: %s\n", err.c_str());
      return false;
    }
    check(waitFrames(host, 30, 5000), std::string{"30 frames arrive from "} + what);
    probe = redetect(host);
    check(waitFrames(host, 10, 5000), std::string{"frames flow after the redetect of "} + what);
    host.stop();
    return true;
  }
}

int main()
{
  const auto tmp = std::filesystem::temp_directory_path() /
    ("a2600-live-redetect-test-" + std::to_string(std::random_device{}()));
  std::filesystem::create_directories(tmp);
  const auto rom = tmp / "frames.a26";
  check(writeImage(rom), "wrote the image");

  char what[160];

  // A plain cartridge: the redetect runs it, so the probe can see it.
  StellaHost::Config plain;
  plain.baseDir = tmp.string() + "/plain/";
  plain.options["fujinet"] = false;
  plain.startRom = rom.string();
  Probe probe{};
  if(run(plain, "a plain image", probe))
  {
    check(!probe.external, "a plain image has no external state");
    std::snprintf(what, sizeof what,
                  "the redetect runs a plain image (%llu instructions)",
                  static_cast<unsigned long long>(probe.instructions));
    check(probe.instructions > 10000, what);
  }

  // The CONFIG client with the link on. Nothing listens on port 1, so the
  // link stays down, but the cartridge is a live FujiNet client all the same.
  StellaHost::Config live;
  live.baseDir = tmp.string() + "/live/";
  live.options["fujinet"] = true;
  live.options["fujinet.host"] = "127.0.0.1";
  live.options["fujinet.port"] = static_cast<Int32>(1);
  if(run(live, "the CONFIG client", probe))
  {
    check(probe.external, "the CONFIG client is a live link");
    std::snprintf(what, sizeof what,
                  "the redetect never runs a live client (%llu instructions)",
                  static_cast<unsigned long long>(probe.instructions));
    check(probe.instructions == 0, what);
  }

  std::error_code rmerr;
  std::filesystem::remove_all(tmp, rmerr);
  std::printf("%d failure(s)\n", failures);
  return failures ? 1 : 0;
}
