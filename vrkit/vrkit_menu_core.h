// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 mark-mon (Dragon Age: The Veilguard VR) - GPL-3.0, see LICENSE

// vrkit - renderer-independent part of the in-game settings menu (used by the D3D11 and D3D9 backends).
// Owns the ImGui context, input handling (open/close, navigation) and the menu layout. A backend creates its
// device objects, calls InitImGui once, and each frame: UpdateInput(); if open: <backend>_NewFrame(), BuildFrame(),
// then renders ImGui::GetDrawData().
#pragma once
#include <string>
#include <cstdint>
#include <functional>
#include "vrkit_input.h"

namespace vrkit { namespace menu {

// DAVG fork (2026-11-28): this Theme is NOT the sharedtools vrkit Theme (styled / cut-corner layout). The user chose
// this Veilguard-specific look (diamond rules, violet marker) over the shared one. Look of the menu panel. The defaults are vrkit's original neutral style; a game can supply its own palette,
// ornaments and fonts (TTF in memory, e.g. embedded OFL fonts) to match its UI. Colours are IM_COL32 values
// (0xAABBGGRR).
struct Theme {
    uint32_t bgTop = 0, bgBottom = 0;   // 0 = the old flat panel colour with Settings::backgroundAlpha
    uint32_t text = 0xFFF5EEEB, dim = 0xFFAF9E96, accent = 0xFFFFB46E, selFill = 0xFF8C5A3C, warn = 0xFF5ABEFF;
    uint32_t rule = 0;                  // separator / ornament colour (0 = dim)
    uint32_t title = 0;                 // title colour (0 = text)
    float rounding = 14.f;              // panel corner radius
    float ruleThickness = 2.f;
    bool ornaments = false;             // rules with diamond end caps + centre notch, framed panel
    bool centreHeader = false;          // title, status and page tabs centred
    bool selBand = false;               // selected row: dark band between two thin rules (instead of a rounded fill)
    bool upperTabs = false;             // page names in capitals
    uint32_t marker = 0;                // non-zero: a glowing double-diamond marker left of the selected row, this colour
    uint32_t value = 0;                 // value text colour (0 = text; the selected row's value uses accent)
    float titleScale = 1.0f;            // title font size = fontPx * titleScale
    float letterSpacing = 0.f;          // extra px between title characters
    // optional fonts (TTF bytes, kept alive by the caller); null = Windows Segoe UI / Arial
    const void* bodyFont = nullptr; int bodyFontBytes = 0;
    const void* titleFont = nullptr; int titleFontBytes = 0;
    const void* tabFont = nullptr; int tabFontBytes = 0;
};

struct Settings {
    std::string title = "VR mod";
    unsigned texW = 1280, texH = 960;   // menu size (layout units = texture pixels for D3D11)
    float fontPx = 34.f;                // text size in layout units
    float fontOversample = 1.f;         // D3D9 backend: rasterise the font this much larger (the menu is scaled up when drawn)
    float backgroundAlpha = 0.94f;      // panel opacity (1 = nothing behind the menu shows through)
    std::wstring configPath;            // where Options::Save writes on close (empty: not saved)
    std::function<std::string()> statusLine;   // optional line under the title (fps, version...)
    input::Settings input;
    Theme theme;
};

namespace core {
bool InitImGui(const Settings& s);    // ImGui context, font, style (also configures + hooks input)
void ShutdownImGui();
const Settings& Get();
// Poll input, handle open/close and navigation. Returns true while the menu is open.
bool UpdateInput();
// Build this frame's menu (ImGui::NewFrame ... ImGui::Render). Call after the backend's NewFrame.
void BuildFrame();
bool IsOpen();
void SetOpen(bool open);
void SetInputCapture(std::function<bool()> capturing);   // (shared vrkit API, kept for compatibility)
} // namespace core

} } // namespace vrkit::menu
