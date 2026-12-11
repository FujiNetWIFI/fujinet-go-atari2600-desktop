# ctest suites. Each is a small program; the ones that need a running
# machine boot FujiNet's CONFIG client, which is always available (it is
# embedded in Stella), so nothing here ever skips for want of a ROM.

# M1: the Stella host layer on its own, before the C session API exists.
add_executable(host_test host_test.cxx)
target_link_libraries(host_test PRIVATE stella_core)
add_test(NAME host_test COMMAND host_test)
set_tests_properties(host_test PROPERTIES TIMEOUT 120)

# The debugger's FujiNet trace decoder, pure: synthetic SLIP bytes both
# ways, split input, folded repeats. No emulator, no network.
add_executable(fuji_trace_test fuji_trace_test.c "${CMAKE_SOURCE_DIR}/core/src/fuji_trace.cpp")
target_include_directories(fuji_trace_test PRIVATE
  "${CMAKE_SOURCE_DIR}/core/include" "${CMAKE_SOURCE_DIR}/core/src")
target_link_libraries(fuji_trace_test PRIVATE Threads::Threads)
add_test(NAME fuji_trace COMMAND fuji_trace_test)

# Watches, range and search parsing, breakpoint descriptions, region names
# and the trace ring's format and filters, pure (the debugger calls they make
# are stubbed in the test). No emulator, no SDL.
add_executable(memtools_test memtools_test.c
  "${CMAKE_SOURCE_DIR}/core/src/memtools.c" "${CMAKE_SOURCE_DIR}/core/src/m6502dasm.c")
target_include_directories(memtools_test PRIVATE
  "${CMAKE_SOURCE_DIR}/core/include" "${CMAKE_SOURCE_DIR}/core/src")
target_link_libraries(memtools_test PRIVATE Threads::Threads)
add_test(NAME memtools COMMAND memtools_test)

# The batari Basic source map: dasm listings (new and old marker formats)
# against the real fixtures in data/bbasic. Pure.
add_executable(srcmap_test srcmap_test.c "${CMAKE_SOURCE_DIR}/core/src/srcmap.c")
target_include_directories(srcmap_test PRIVATE "${CMAKE_SOURCE_DIR}/core/include")
target_compile_definitions(srcmap_test PRIVATE
  BBASIC_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/bbasic")
target_link_libraries(srcmap_test PRIVATE Threads::Threads)
add_test(NAME srcmap COMMAND srcmap_test)

# These need the session layer, which needs SDL3. On a build without it
# (a cross-toolchain, or a lean machine) the core's own tests still run.
if(TARGET a2600_session)

# The frontend contract, against a real temporary XDG tree: settings persist,
# paths resolve, the CONFIG client boots and paints, input reaches the ports.
add_executable(session_test session_test.c)
target_link_libraries(session_test PRIVATE a2600_session)
add_test(NAME session COMMAND session_test)
set_tests_properties(session PROPERTIES TIMEOUT 120)

# The built-in Help covers every setting, key and context.
add_executable(help_test help_test.c)
target_link_libraries(help_test PRIVATE a2600_session)
add_test(NAME help COMMAND help_test)

# The remappable binding table and the keyboard translator, pure.
add_executable(bindings_test bindings_test.c)
target_link_libraries(bindings_test PRIVATE a2600_session)
add_test(NAME bindings COMMAND bindings_test)

# The external-FujiNet address field, pure.
add_executable(hostport_test hostport_test.c)
target_link_libraries(hostport_test PRIVATE a2600_session)
add_test(NAME hostport COMMAND hostport_test)

# "Use external FujiNet" end to end: a bad address refuses, a good one is
# dialled by the cartridge (a stand-in listener sees it), no runtime starts.
add_executable(external_test external_test.c)
target_link_libraries(external_test PRIVATE a2600_session)
add_test(NAME external COMMAND external_test)
set_tests_properties(external PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)

# Where a dropped file goes.
add_executable(media_test media_test.c)
target_link_libraries(media_test PRIVATE a2600_session)
add_test(NAME media COMMAND media_test)

# The real in-process FujiNet: brings libfujinet up on its port, boots the
# CONFIG client and confirms the cartridge's link came up. SKIPs (77) when
# the runtime was not built (-DWITH_FUJINET=OFF). Serial: it owns the port.
add_executable(fujibus_smoke fujibus_smoke.c)
target_link_libraries(fujibus_smoke PRIVATE a2600_session)
add_test(NAME fujibus_smoke COMMAND fujibus_smoke)
set_tests_properties(fujibus_smoke PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120 RUN_SERIAL ON)

# The gamepad layer's pure helpers, and that the SDL subsystem starts and
# stops with no hardware attached.
add_executable(gamepad_test gamepad_test.c)
target_link_libraries(gamepad_test PRIVATE a2600_session)
target_include_directories(gamepad_test PRIVATE "${CMAKE_SOURCE_DIR}/core/src")
add_test(NAME gamepad COMMAND gamepad_test)

# The remembered pad -> port table (text form, escaping, lookup, the cap),
# pure.
add_executable(pad_assign_test pad_assign_test.c)
target_link_libraries(pad_assign_test PRIVATE a2600_session)
target_include_directories(pad_assign_test PRIVATE "${CMAKE_SOURCE_DIR}/core/src")
add_test(NAME pad_assign COMMAND pad_assign_test)

# Every way of holding an input merged: the keyboard, the window's pointer and
# each gamepad are separate sources, opposed pairs cancel, a toggle flips on
# each source's press, release_all and a pad that goes away let go of the right
# things; then on a running machine, what is held across a start, the wheel's
# pulses and a restart.
add_executable(input_merge_test input_merge_test.c)
target_link_libraries(input_merge_test PRIVATE a2600_session)
target_include_directories(input_merge_test PRIVATE "${CMAKE_SOURCE_DIR}/core/src")
add_test(NAME input_merge COMMAND input_merge_test)
set_tests_properties(input_merge PROPERTIES TIMEOUT 120)

# The keyboard as a KeyPortari, read by a program on the console: the bytes
# it sends, the firmware's quirks (any key up floats the bus, a key pressed
# with the chip enable low waits for the keyboard's repeat), the joystick
# passing through, and auto mode attaching it for an image tagged "KP".
add_executable(keyportari_test keyportari_test.c)
target_link_libraries(keyportari_test PRIVATE a2600_session)
add_test(NAME keyportari COMMAND keyportari_test)
set_tests_properties(keyportari PROPERTIES TIMEOUT 120)

# An absolute paddle position set through the analog API stays put on a running
# machine (Stella acts on an analog event for one frame unless it keeps
# changing; the host re-sends a held position every frame): read the pot the
# way a game does, set once, 600 ms later, then back to centre with 0.
add_executable(paddle_hold_test paddle_hold_test.c)
target_link_libraries(paddle_hold_test PRIVATE a2600_session)
target_include_directories(paddle_hold_test PRIVATE "${CMAKE_SOURCE_DIR}/core/tests")
add_test(NAME paddle_hold COMMAND paddle_hold_test)
set_tests_properties(paddle_hold PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)

# The on-screen controllers' layout, hit test and drag maths, pure.
add_executable(controls_test controls_test.c)
target_link_libraries(controls_test PRIVATE a2600_session)
add_test(NAME controls COMMAND controls_test)

# The gamepad layer end to end with SDL virtual joysticks: ports, assignment,
# unplug, the analog controllers, a raw HID adapter, the remembered
# assignment and the toasts. SKIPs (77) with no virtual joysticks or real pads.
add_executable(gamepad_layer_test gamepad_layer_test.c)
target_link_libraries(gamepad_layer_test PRIVATE a2600_session)
target_include_directories(gamepad_layer_test PRIVATE "${CMAKE_SOURCE_DIR}/core/src")
add_test(NAME gamepad_layer COMMAND gamepad_layer_test)
set_tests_properties(gamepad_layer PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 RUN_SERIAL ON)

# The debugger contract against the running CONFIG client: stop, registers,
# step, disassembly with the PC line, breakpoints, TIA state, resume.
add_executable(debug_test debug_test.c)
target_link_libraries(debug_test PRIVATE a2600_session)
add_test(NAME debug COMMAND debug_test)
set_tests_properties(debug PROPERTIES TIMEOUT 120)

# BASIC line stepping on real batari Basic cartridges (data/bbasic).
add_executable(bbstep_test bbstep_test.c)
target_link_libraries(bbstep_test PRIVATE a2600_session)
target_compile_definitions(bbstep_test PRIVATE
  BBASIC_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/bbasic")
add_test(NAME bbstep COMMAND bbstep_test)
set_tests_properties(bbstep PROPERTIES TIMEOUT 120)

# A cartridge named .a26 (most dumps) loads and runs, like the same image as .bin.
add_executable(a26_test a26_test.c)
target_link_libraries(a26_test PRIVATE a2600_session)
target_compile_definitions(a26_test PRIVATE
  BBASIC_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/bbasic")
add_test(NAME a26 COMMAND a26_test)
set_tests_properties(a26 PROPERTIES TIMEOUT 60)

# A running cartridge survives Stella's frame-layout redetect (save, sixty
# frames, load), which runs after every FujiNet boot: the load once read zeros.
add_executable(redetect_test redetect_test.cxx)
target_link_libraries(redetect_test PRIVATE stella_core)
add_test(NAME redetect COMMAND redetect_test)
set_tests_properties(redetect PROPERTIES TIMEOUT 60)

# ...but never runs a live FujiNet client: its requests would reach the
# FujiNet, and the load cannot take them back.
add_executable(live_redetect_test live_redetect_test.cxx)
target_link_libraries(live_redetect_test PRIVATE stella_core)
add_test(NAME live_redetect COMMAND live_redetect_test)
set_tests_properties(live_redetect PROPERTIES TIMEOUT 60)

# A game booted by a client that CONFIG booted gets the console's after-boot
# setup: the client is CONFIG's inner cart, and its swap was never seen.
add_executable(nested_swap_test nested_swap_test.cxx)
target_link_libraries(nested_swap_test PRIVATE stella_core)
add_test(NAME nested_swap COMMAND nested_swap_test)
set_tests_properties(nested_swap PROPERTIES TIMEOUT 60)

# A job posted while the core is phase-locked to the frame clock runs at once
# (GNOME calls withStella from the thread that ticks).
add_executable(vsync_jobs_test vsync_jobs_test.cxx)
target_link_libraries(vsync_jobs_test PRIVATE stella_core)
add_test(NAME vsync_jobs COMMAND vsync_jobs_test)
set_tests_properties(vsync_jobs PROPERTIES TIMEOUT 60)

# The Video tab's controller (core/src/vidtab.c): the TIA's priority encoder
# replayed from synthetic captures, the views, the inspector, the tables and
# a fuzz; then against the real machine (CONFIG): Display is the TIA's frame
# at a stop, the replay matches it, write traps from a swatch.
add_executable(vidtab_test vidtab_test.c)
target_link_libraries(vidtab_test PRIVATE a2600_session)
add_test(NAME vidtab COMMAND vidtab_test)
add_executable(vidtab_live_test vidtab_live_test.c)
target_link_libraries(vidtab_live_test PRIVATE a2600_session)
add_test(NAME vidtab_live COMMAND vidtab_live_test)
set_tests_properties(vidtab_live PROPERTIES TIMEOUT 120)


endif()
