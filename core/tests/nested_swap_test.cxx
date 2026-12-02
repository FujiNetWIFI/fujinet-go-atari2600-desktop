/*
 * nested_swap_test -- a game booted by a FujiNet client that CONFIG booted
 * gets the console's after-boot setup, as a game CONFIG boots itself does.
 *
 * An image that claims the mailbox (the Game Lobby, say) is detected as
 * FUJI, so CONFIG's cartridge boots it as a CartridgeFUJI of its own: the
 * inner cart. When THAT boots a game, the swap is flagged on the inner cart,
 * and the console only asked the outer one. Console::cartridgeSwapped()
 * never ran: no properties, controllers, frame layout or debugger rebuild,
 * and no onConsoleReplaced for the frontends.
 *
 * Both boots are driven the way the FujiNet drives them, through the cart's
 * own port: the image streamed in, the swap armed, then the client's store
 * to the swap hotspot. Nothing listens on the link (port 1).
 *
 * Copyright (C) 2026 Thomas Cherryhomes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "CartFUJI.hxx"
#include "Console.hxx"
#include "OSystem.hxx"
#include "System.hxx"
#include "fuji_mailbox.hxx"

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

  // A frame loop, VSYNC then 256 lines, placed at `org`: the client's runs
  // from its bank 0 at $1000, the game's at $F000.
  std::vector<uInt8> frameLoop(uInt8 orgHigh)
  {
    return {
      0x78,                   // +00 SEI
      0xD8,                   // +01 CLD
      0xA9, 0x02,             // +02 LDA #2      frame:
      0x85, 0x00,             // +04 STA VSYNC
      0x85, 0x02,             // +06 STA WSYNC
      0x85, 0x02,             // +08 STA WSYNC
      0x85, 0x02,             // +0A STA WSYNC
      0xA9, 0x00,             // +0C LDA #0
      0x85, 0x00,             // +0E STA VSYNC
      0xA2, 0x00,             // +10 LDX #0
      0x85, 0x02,             // +12 STA WSYNC   256 lines
      0xCA,                   // +14 DEX
      0xD0, 0xFB,             // +15 BNE +12
      0x4C, 0x02, orgHigh,    // +17 JMP +02
    };
  }

  // The client: bank 0, then the fixed half carrying the claim at $1F10 and
  // the reset vector. The rest of the fixed half is the mailbox, painted by
  // the cart.
  std::vector<uInt8> clientImage()
  {
    std::vector<uInt8> rom(2 * FN_BANK_SIZE, 0);
    const auto code = frameLoop(0x10);
    std::copy(code.begin(), code.end(), rom.begin());
    const size_t fixed = FN_BANK_SIZE;
    const char* claim = FN_R_CLAIM_SIG;
    std::copy(claim, claim + FN_R_CLAIM_LEN,
              rom.begin() + fixed + (FN_R_CLAIM - 0x1800));
    rom[fixed + 0x7FC] = 0x00;
    rom[fixed + 0x7FD] = 0x10;
    return rom;
  }

  // The game: a plain 2K cartridge.
  std::vector<uInt8> gameImage()
  {
    std::vector<uInt8> rom(FN_BANK_SIZE, 0);
    const auto code = frameLoop(0xF0);
    std::copy(code.begin(), code.end(), rom.begin());
    rom[0x7FC] = 0x00;
    rom[0x7FD] = 0xF0;
    return rom;
  }

  // What a boot does to the cart serving the client: the FujiNet streams the
  // image and arms the swap, and the client opens the gate and stores to the
  // swap hotspot. Then the 6507 starts the new image, as the swap stub's
  // jump through $FFFC would.
  bool boot(OSystem& os, CartridgeFUJI& cart, const std::vector<uInt8>& image)
  {
    const auto size = static_cast<uInt32>(image.size());
    if(cart.streamOpen(FN_STREAM_ROM, size) != 0) return false;
    cart.streamWrite(FN_STREAM_ROM, image.data(), static_cast<unsigned>(image.size()));
    if(cart.streamClose(FN_STREAM_ROM, size, false) != 0) return false;
    cart.armSwap();

    System& sys = os.console().system();
    sys.poke(FN_H_REGSEL + FN_HOT_ARM1, FN_ARM_MAGIC1);
    sys.poke(FN_H_REGSEL + FN_HOT_ARM2, FN_ARM_MAGIC2);
    sys.poke(FN_H_REGSEL + FN_HOT_SWAP, 0);
    sys.reset();
    return true;
  }
}

int main()
{
  const auto tmp = std::filesystem::temp_directory_path() /
    ("a2600-nested-swap-test-" + std::to_string(std::random_device{}()));
  std::filesystem::create_directories(tmp);

  StellaHost host;
  StellaHost::Config cfg;
  cfg.baseDir = tmp.string() + "/";
  cfg.options["fujinet"] = true;
  cfg.options["fujinet.host"] = "127.0.0.1";
  cfg.options["fujinet.port"] = static_cast<Int32>(1);

  std::atomic<int> replaced{0};
  StellaHost::Callbacks callbacks;
  callbacks.onConsoleReplaced = [&] { ++replaced; };
  host.setCallbacks(callbacks);

  std::string err;
  check(host.start(cfg, err), "host starts the CONFIG client");
  if(!err.empty()) { std::printf("error: %s\n", err.c_str()); return 1; }
  check(waitFrames(host, 30, 5000), "30 frames arrive from CONFIG");

  // Creating the console counts once; each boot must count once more.
  const int started = replaced.load();

  // CONFIG boots a client.
  const bool clientBooted = host.withStella([](OSystem& os) {
    auto* config = dynamic_cast<CartridgeFUJI*>(&os.console().cartridge());
    return config && boot(os, *config, clientImage());
  });
  check(clientBooted, "CONFIG boots the client image");
  check(waitFrames(host, 30, 5000), "30 frames arrive from the client");

  const bool clientLive = host.withStella([](OSystem& os) {
    auto* config = dynamic_cast<CartridgeFUJI*>(&os.console().cartridge());
    return config && config->bootedClient() != nullptr &&
           os.console().cartridge().hasExternalState();
  });
  check(clientLive, "the client runs as CONFIG's inner CartridgeFUJI, a live link");
  char what[160];
  std::snprintf(what, sizeof what, "the console was set up for the client (%d time(s))",
                replaced.load() - started);
  check(replaced.load() - started == 1, what);

  // The client boots a game.
  const bool gameBooted = host.withStella([](OSystem& os) {
    auto* config = dynamic_cast<CartridgeFUJI*>(&os.console().cartridge());
    CartridgeFUJI* client = config ? config->bootedClient() : nullptr;
    return client && boot(os, *client, gameImage());
  });
  check(gameBooted, "the client boots the game image");
  check(waitFrames(host, 30, 5000), "30 frames arrive from the game");

  std::snprintf(what, sizeof what, "the console was set up for the game too (%d time(s))",
                replaced.load() - started - 1);
  check(replaced.load() - started == 2, what);
  const bool gameLocal = host.withStella([](OSystem& os) {
    return !os.console().cartridge().hasExternalState();
  });
  check(gameLocal, "the game is no live link");

  host.stop();
  std::error_code rmerr;
  std::filesystem::remove_all(tmp, rmerr);
  std::printf("%d failure(s)\n", failures);
  return failures ? 1 : 0;
}
