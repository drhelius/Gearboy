      ____                 _
    / ___| ___  __ _ _ __| |__   ___  _   _
   | |  _ / _ \/ _` | '__| '_ \ / _ \| | | |
   | |_| |  __/ (_| | |  | |_) | (_) | |_| |
    \____|\___|\__,_|_|  |_.__/ \___/ \__, |
                                      |___/

-----------------------------------------------------
Instructions and tips at:
https://github.com/drhelius/Gearboy
-----------------------------------------------------
Gearboy is an accurate cross-platform Game Boy and Game Boy Color emulator with an embedded MCP server for debugging and tooling.
Created by Nacho Sánchez. Follow me on X: https://x.com/drhelius
-----------------------------------------------------
Features:
    - Game Boy, Game Boy Color and Super Game Boy support.
    - Supported cartridges: ROM, ROM + RAM, MBC1, MBC2, MBC3, MBC5, MBC6, MBC7, HuC-1, HuC-3, MMM01, Pocket Camera, TAMA5, MBC1M, Wisdom Tree, M161, Sachen MMC1, Sachen MMC2, PKJD, Bung/EMS, Poke 2-in-1, Rocket Games, BHGOS, Li Cheng, NT newer, GGB81, Hitek, VF001, VF001 (SL), Sintax, NT old 1 and NT old 2.
    - LCD ghosting and dot-matrix effects.
    - Battery-backed RAM saves, save states with preview and rewind, and run-ahead.
    - ZIP ROM loading, boot ROM support, Game Genie and GameShark cheats, and VGM recording.
    - Full debugger with disassembly, breakpoints, symbols, memory editor, trace logger, IO inspector and VRAM viewer.
    - MCP server for AI-assisted debugging and hardware inspection.
    - Standalone builds for Windows, Linux, BSD and macOS, plus libretro support.
    - Portable mode, programmable shader chains, command-line loading, drag and drop, and modern controller support.
-----------------------------------------------------
Licensing:
    - Gearboy code — Copyright 2012-2026 Nacho Sánchez — GPL-3.0+

Third-party software and assets
-------------------------------

Emulation, audio and media
    - Gb_Snd_Emu — 2003–2007 Shay Green — LGPL-2.1+
    - Blip_Buffer — 2003–2007 Shay Green — LGPL-2.1+
    - Game_Music_Emu effects and multichannel buffers — 2003–2007 Shay Green — LGPL-2.1+
    - hhugboy mapper references — 2013–2022 taizou and 2020 NewRisingSun — CC0-1.0 (mapper files)
    - Barcode Boy card data from Dan Docs — Shonumi — Public domain
    - Power-up register values from Pan Docs — Pan Docs contributors — CC0-1.0
    - miniz — Rich Geldreich, Tenacious Software LLC, RAD Game Tools, Valve Software and Martin Raiber — MIT and Unlicense

Gearboy uses information from hhugboy for Rocket Games, Li Cheng, NT newer, GGB81, Hitek, VF001, VF001 (SL), Sintax, NT old 1 and NT old 2. The referenced mapper files use CC0-1.0. The hhugboy project uses GPL-2.0+.

The instruction timing tables use results from Shay Green’s Game Boy tests.

Desktop, libretro and iOS
    - libretro API header — 2010–2024 The RetroArch team — MIT
    - Gearboy libretro integration — 2012 Ignacio Sanchez, 2017 Andrés Suárez and Brad Parker — GPL-3.0+
    - SDL3 — 1997–2026 Sam Lantinga and contributors — zlib
    - SDL Game Controller DB — 1997–2025 Sam Lantinga and contributors — zlib
    - Dear ImGui — 2014–2026 Omar Cornut — MIT
    - UTF-8 decoder in Dear ImGui — Christopher Wellons — Public domain
    - Kanji lists in Dear ImGui — Agency for Cultural Affairs and Ministry of Justice, Japan — CC BY 4.0
    - ImPlot — 2020–2024 Evan Pezent and 2025–2026 Breno Cunha Queiroz — MIT
    - glad OpenGL loader — David Herberth, glad contributors and The Khronos Group — (WTFPL or CC0-1.0) and Apache-2.0
    - ImGui OpenGL loader (gl3w) — gl3w contributors and The Khronos Group — Public domain and MIT
    - stb_image_write and ImGui stb headers — Sean Barrett and contributors — MIT or public domain
    - mINI — 2018 Danijel Durakovic — MIT
    - nlohmann/json — 2013–2025 Niels Lohmann, 2008–2009 Björn Hoehrmann and 2009 Florian Loitsch — MIT
    - Hedley in nlohmann/json — 2016–2021 Evan Nemerson — CC0-1.0
    - Abseil in nlohmann/json — 2018 The Abseil Authors — Apache-2.0
    - Recipes sample code in the iOS app — 2021 Apple Inc. — MIT

Fonts and shaders
    - Roboto Medium and Material Icons — 2011 and 2018 Google Inc. — Apache-2.0
    - IconFontCppHeaders — 2017 Juliette Foucaut and Doug Binks — zlib
    - ProggyClean and ProggyForever — Tristan Grimmer and Disco Hello — MIT
    - Authentic GBC — 2024–2025 fishku — CC0-1.0
    - Game Boy and Game Boy Color dot matrix — 2013 Harlequin and 2024–2025 Matt Akins — GPL-3.0+
    - LCD 3x — Gigaherz — Public domain
    - LCD Grid v2 — cgwg and libretro contributors — No license stated in the upstream file
    - zfast LCD — 2017 Greg Hogan (SoltanGris42) — GPL-2.0+
    - MMPX (via mGBA) and MMPX Enhanced — 2020 Morgan McGuire and Mara Gagiu, with adaptations by hunterk and CrashGG — MIT
    - Sharp Bilinear — rsn8887 and TheMaister — Public domain

A plus sign after a license version means “or later.” For source files and license notices, see
https://github.com/drhelius/Gearboy/blob/master/THIRD_PARTY.md
