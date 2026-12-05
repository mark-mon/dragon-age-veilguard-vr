// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 mark-mon (Dragon Age: The Veilguard VR) - GPL-3.0, see LICENSE

#include "vrkit_menu_core.h"
#include "vrkit_options.h"
#include <windows.h>
#include <vector>
#include <algorithm>
#include "imgui.h"
#include <cfloat>

namespace vrkit { namespace menu { namespace core {

namespace {
Settings g_s;
ImGuiContext* g_im = nullptr;
bool g_open = false;
int g_page = 0, g_sel = 0;
LARGE_INTEGER g_qpf, g_last;
ImFont* g_fBody = nullptr; ImFont* g_fTitle = nullptr; ImFont* g_fTab = nullptr;

ImFont* MemFont(const void* data, int bytes, float px) {
    if (!data || bytes <= 0) return nullptr;
    ImFontConfig fc; fc.FontDataOwnedByAtlas = false; fc.OversampleH = 2;
    return ImGui::GetIO().Fonts->AddFontFromMemoryTTF(const_cast<void*>(data), bytes, px, &fc);
}
// separator: plain line, or (themed) a rule with diamond end caps and a centre notch pointing `notch` (-1 up, +1 down, 0 none)
void Rule(ImDrawList* dl, float x0, float x1, float y, ImU32 c, float t, bool orn, int notch = 0) {
    if (!orn) { dl->AddLine(ImVec2(x0, y), ImVec2(x1, y), c, t); return; }
    const float d = t * 3.5f, cx = (x0 + x1) * 0.5f, n = t * 6.f;
    if (notch) {
        float ny = y + notch * n;
        dl->AddLine(ImVec2(x0 + d, y), ImVec2(cx - n * 1.6f, y), c, t);
        dl->AddLine(ImVec2(cx - n * 1.6f, y), ImVec2(cx, ny), c, t);
        dl->AddLine(ImVec2(cx, ny), ImVec2(cx + n * 1.6f, y), c, t);
        dl->AddLine(ImVec2(cx + n * 1.6f, y), ImVec2(x1 - d, y), c, t);
    } else dl->AddLine(ImVec2(x0 + d, y), ImVec2(x1 - d, y), c, t);
    for (float ex : { x0 + d, x1 - d })
        dl->AddQuadFilled(ImVec2(ex - d, y), ImVec2(ex, y - d * 0.75f), ImVec2(ex + d, y), ImVec2(ex, y + d * 0.75f), c);
}
// selection marker: glow + two nested diamond outlines pointing right (centre cx, cy, half height h)
void Marker(ImDrawList* dl, float cx, float cy, float h, ImU32 c) {
    {   // light streak through the marker (fades out both ways)
        const ImU32 c0 = c & 0x00FFFFFF, c1 = (c & 0x00FFFFFF) | 0x90000000;
        dl->AddRectFilledMultiColor(ImVec2(cx - h * 5.f, cy - h * 0.12f), ImVec2(cx, cy + h * 0.12f), c0, c1, c1, c0);
        dl->AddRectFilledMultiColor(ImVec2(cx, cy - h * 0.12f), ImVec2(cx + h * 9.f, cy + h * 0.12f), c1, c0, c0, c1);
    }
    for (int k = 4; k >= 1; --k) dl->AddCircleFilled(ImVec2(cx, cy), h * (0.6f + 0.35f * k), (c & 0x00FFFFFF) | ((ImU32)(18 * (5 - k)) << 24), 24);
    auto dia = [&](float w, float hh, float t, ImU32 col) {
        ImVec2 p[4] = {ImVec2(cx - w, cy), ImVec2(cx, cy - hh), ImVec2(cx + w * 1.3f, cy), ImVec2(cx, cy + hh)};
        dl->AddPolyline(p, 4, col, ImDrawFlags_Closed, t);
    };
    dia(h * 1.25f, h * 0.62f, 2.f, c);
    dia(h * 0.62f, h * 0.32f, 2.f, IM_COL32(255, 255, 255, 255));
}
// text with extra letter spacing (title)
float SpacedWidth(ImFont* f, float px, const char* t, float sp) {
    float w = 0; for (const char* p = t; *p; ++p) { char b[2] = {*p, 0}; w += f->CalcTextSizeA(px, FLT_MAX, 0, b).x + sp; }
    return *t ? w - sp : 0;
}
void SpacedText(ImDrawList* dl, ImFont* f, float px, ImVec2 pos, ImU32 c, const char* t, float sp) {
    for (const char* p = t; *p; ++p) { char b[2] = {*p, 0}; dl->AddText(f, px, pos, c, b); pos.x += f->CalcTextSizeA(px, FLT_MAX, 0, b).x + sp; }
}

std::vector<int> PageItems(int page) {
    auto& opts = Options::Get().All();
    auto pages = Options::Get().Pages();
    std::vector<int> r;
    if (pages.empty()) return r;
    page = (std::min)(page, (int)pages.size() - 1);
    for (int k = 0; k < (int)opts.size(); ++k)
        if (opts[k].page == pages[page] && (!opts[k].visible || opts[k].visible())) r.push_back(k);
    return r;
}

void Close() {
    g_open = false;
    input::SetBlocking(false);
    if (Options::Get().Dirty() && !g_s.configPath.empty()) {
        if (Options::Get().Save(g_s.configPath)) Log("vrkit: settings saved");
    }
}

void Navigate(uint32_t b) {
    auto pages = Options::Get().Pages();
    if (pages.empty()) return;
    if (b & input::PagePrev) { g_page = (g_page + (int)pages.size() - 1) % (int)pages.size(); g_sel = 0; }
    if (b & input::PageNext) { g_page = (g_page + 1) % (int)pages.size(); g_sel = 0; }
    auto items = PageItems(g_page);
    if (items.empty()) return;
    int n = (int)items.size();
    if (b & input::Up) g_sel = (g_sel + n - 1) % n;
    if (b & input::Down) g_sel = (g_sel + 1) % n;
    g_sel = (std::min)(g_sel, n - 1);
    Option& o = Options::Get().All()[items[g_sel]];
    if (b & input::Left) Options::Get().Step(o, -1);
    if (b & input::Right) Options::Get().Step(o, +1);
    if (b & input::Accept) Options::Get().Activate(o);
    if (b & input::Reset) Options::Get().Reset(o);
}
} // namespace

bool InitImGui(const Settings& s) {
    if (g_im) return true;
    g_s = s;
    input::Configure(s.input);
    input::InstallHooks();
    IMGUI_CHECKVERSION();
    g_im = ImGui::CreateContext();
    ImGui::SetCurrentContext(g_im);
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr; io.LogFilename = nullptr;
    io.DisplaySize = ImVec2((float)s.texW, (float)s.texH);
    // fonts: the theme's TTFs (body / title / tabs) or a clear UI font from Windows; ImGui's built-in font as fallback
    float os = s.fontOversample > 0 ? s.fontOversample : 1.f;
    const Theme& th = s.theme;
    ImFont* f = MemFont(th.bodyFont, th.bodyFontBytes, s.fontPx * os);
    wchar_t win[MAX_PATH]; char path[MAX_PATH * 2];
    if (!f && GetWindowsDirectoryW(win, MAX_PATH)) {
        for (const wchar_t* name : { L"\\Fonts\\segoeui.ttf", L"\\Fonts\\arial.ttf" }) {
            std::wstring p = std::wstring(win) + name;
            WideCharToMultiByte(CP_UTF8, 0, p.c_str(), -1, path, sizeof(path), nullptr, nullptr);
            if (GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES && (f = io.Fonts->AddFontFromFileTTF(path, s.fontPx * os))) break;
        }
    }
    if (!f) { ImFontConfig fc; fc.SizePixels = s.fontPx * os; f = io.Fonts->AddFontDefault(&fc); }
    g_fBody = f;
    g_fTitle = MemFont(th.titleFont, th.titleFontBytes, s.fontPx * th.titleScale * os); if (!g_fTitle) g_fTitle = g_fBody;
    g_fTab = MemFont(th.tabFont, th.tabFontBytes, s.fontPx * os); if (!g_fTab) g_fTab = g_fBody;
    io.FontDefault = g_fBody;
    io.FontGlobalScale = 1.f / os;
    ImGuiStyle& st = ImGui::GetStyle();
    st.WindowRounding = th.rounding; st.WindowBorderSize = 0.f; st.WindowPadding = ImVec2(0, 0);
    st.Colors[ImGuiCol_WindowBg] = (th.bgTop || th.bgBottom) ? ImVec4(0, 0, 0, 0) : ImVec4(0.07f, 0.08f, 0.11f, s.backgroundAlpha);
    QueryPerformanceFrequency(&g_qpf); QueryPerformanceCounter(&g_last);
    return true;
}

void ShutdownImGui() {
    if (g_im) { ImGui::DestroyContext(g_im); g_im = nullptr; }
    g_open = false;
}

const Settings& Get() { return g_s; }

bool UpdateInput() {
    if (!g_im) return false;
    static int rehook = 0;
    if ((++rehook % 300) == 1) input::InstallHooks();   // the game may load XInput late
    uint32_t b = input::Poll();
    if (b & input::Toggle) { if (g_open) Close(); else { g_open = true; input::SetBlocking(true); } b &= ~input::Toggle; }
    else if (g_open && (b & input::Back)) { Close(); return false; }
    if (!g_open) return false;
    Navigate(b);
    ImGui::SetCurrentContext(g_im);
    return true;
}

void BuildFrame() {
    ImGui::SetCurrentContext(g_im);
    ImGuiIO& io = ImGui::GetIO();
    LARGE_INTEGER now; QueryPerformanceCounter(&now);
    io.DeltaTime = (std::max)(0.001f, (float)(now.QuadPart - g_last.QuadPart) / (float)g_qpf.QuadPart); g_last = now;
    io.DisplaySize = ImVec2((float)g_s.texW, (float)g_s.texH);
    ImGui::NewFrame();
    const float W = (float)g_s.texW, H = (float)g_s.texH, pad = g_s.fontPx * 0.6f;
    ImGui::SetNextWindowPos(ImVec2(0, 0)); ImGui::SetNextWindowSize(ImVec2(W, H));
    ImGui::Begin("##vrkit", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoScrollbar);
    const Theme& th = g_s.theme;
    const ImU32 cText = th.text, cDim = th.dim, cAcc = th.accent, cSel = th.selFill, cWarn = th.warn,
                cRule = th.rule ? th.rule : th.dim, cTitle = th.title ? th.title : th.text;
    const bool orn = th.ornaments;
    const float rt = th.ruleThickness;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (th.bgTop || th.bgBottom) {
        dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(W, H), th.bgTop, th.bgTop, th.bgBottom, th.bgBottom);
        if (orn) {   // framed panel: copper rules top and bottom with a notch, thin side lines
            Rule(dl, pad * 0.4f, W - pad * 0.4f, pad * 0.35f, cRule, rt, true, +1);
            Rule(dl, pad * 0.4f, W - pad * 0.4f, H - pad * 0.35f, cRule, rt, true, -1);
            ImU32 side = (cRule & 0x00FFFFFF) | 0x50000000;
            dl->AddLine(ImVec2(pad * 0.4f, pad * 0.35f + rt * 4), ImVec2(pad * 0.4f, H - pad * 0.35f - rt * 4), side, 1.f);
            dl->AddLine(ImVec2(W - pad * 0.4f, pad * 0.35f + rt * 4), ImVec2(W - pad * 0.4f, H - pad * 0.35f - rt * 4), side, 1.f);
        }
    }
    float y = pad + (orn ? pad * 0.4f : 0.f);
    // title + status
    {
        const float tpx = g_s.fontPx * th.titleScale;
        float tw = SpacedWidth(g_fTitle, tpx, g_s.title.c_str(), th.letterSpacing);
        float tx = th.centreHeader ? (W - tw) * 0.5f : pad;
        SpacedText(dl, g_fTitle, tpx, ImVec2(tx, y), cTitle, g_s.title.c_str(), th.letterSpacing);
        y += tpx * 1.15f;
        if (g_s.statusLine) {
            std::string st = g_s.statusLine(); ImVec2 ts = ImGui::CalcTextSize(st.c_str());
            if (th.centreHeader) { dl->AddText(ImVec2((W - ts.x) * 0.5f, y), cDim, st.c_str()); y += g_s.fontPx * 1.25f; }
            else dl->AddText(ImVec2(W - pad - ts.x, y - tpx * 1.15f), cDim, st.c_str());
        }
        if (!th.centreHeader) y += g_s.fontPx * 0.25f;
    }
    // page tabs
    auto pages = Options::Get().Pages();
    {
        std::vector<std::string> names;
        float total = 0, gap = 28.f;
        for (auto& p : pages) {
            std::string n = p;
            if (th.upperTabs) for (auto& ch : n) ch = (char)toupper((unsigned char)ch);
            names.push_back(n);
            total += g_fTab->CalcTextSizeA(g_s.fontPx, FLT_MAX, 0, n.c_str()).x + gap;
        }
        total -= gap;
        float x = th.centreHeader ? (std::max)(pad, (W - total) * 0.5f) : pad;
        for (int p = 0; p < (int)names.size(); ++p) {
            ImVec2 ts = g_fTab->CalcTextSizeA(g_s.fontPx, FLT_MAX, 0, names[p].c_str());
            if (p == g_page) {
                if (orn) {
                    float cx = x + ts.x * 0.5f, by = y + ts.y + 6, d = rt * 3.f;
                    dl->AddLine(ImVec2(x - 4, by), ImVec2(x + ts.x + 4, by), cRule, rt);
                    dl->AddQuadFilled(ImVec2(cx - d, by), ImVec2(cx, by - d), ImVec2(cx + d, by), ImVec2(cx, by + d), cRule);
                } else dl->AddRectFilled(ImVec2(x - 8, y - 4), ImVec2(x + ts.x + 8, y + ts.y + 4), cSel, 6.f);
            }
            dl->AddText(g_fTab, g_s.fontPx, ImVec2(x, y), p == g_page ? cText : cDim, names[p].c_str());
            x += ts.x + gap;
        }
    }
    y += g_s.fontPx * 1.5f + (orn ? 6.f : 0.f);
    Rule(dl, pad, W - pad, y - 8, orn ? cRule : cDim, rt, orn);
    // rows (scrolled so the selection stays visible)
    auto items = PageItems(g_page);
    float rowH = g_s.fontPx * 1.35f, listTop = y, listBottom = H - g_s.fontPx * 5.2f;
    int visibleRows = (std::max)(1, (int)((listBottom - listTop) / rowH));
    int first = (std::max)(0, (std::min)(g_sel - visibleRows / 2, (int)items.size() - visibleRows));
    auto& opts = Options::Get().All();
    for (int r = first; r < (int)items.size() && r < first + visibleRows; ++r) {
        Option& o = opts[items[r]];
        float ry = listTop + (r - first) * rowH;
        if (r == g_sel) {
            if (th.selBand) {
                const float x0 = pad * 0.5f, x1 = W - pad * 0.5f, f = (x1 - x0) * 0.08f, y0 = ry - 4, y1 = ry + rowH - 6;
                const ImU32 c0 = cSel & 0x00FFFFFF;   // band fades out at both ends
                dl->AddRectFilledMultiColor(ImVec2(x0, y0), ImVec2(x0 + f, y1), c0, cSel, cSel, c0);
                dl->AddRectFilled(ImVec2(x0 + f, y0), ImVec2(x1 - f, y1), cSel);
                dl->AddRectFilledMultiColor(ImVec2(x1 - f, y0), ImVec2(x1, y1), cSel, c0, c0, cSel);
                Rule(dl, pad * 0.5f, W - pad * 0.5f, ry - 4, cRule, rt * 0.75f, orn);
                Rule(dl, pad * 0.5f, W - pad * 0.5f, ry + rowH - 6, cRule, rt * 0.75f, orn);
            } else dl->AddRectFilled(ImVec2(pad * 0.5f, ry - 4), ImVec2(W - pad * 0.5f, ry + rowH - 6), cSel, 6.f);
        }
        const float lx = th.marker ? pad + g_s.fontPx * 1.1f : pad;
        if (th.marker && r == g_sel) Marker(dl, pad + g_s.fontPx * 0.3f, ry + g_s.fontPx * 0.5f, g_s.fontPx * 0.32f, th.marker);
        dl->AddText(ImVec2(lx, ry), cText, o.label.c_str());
        std::string v = Options::Get().DisplayText(o);
        bool adjustable = o.type != OptType::Action;
        std::string shown = o.type == OptType::Action ? "[ run ]" : (r == g_sel && adjustable ? "<  " + v + "  >" : v);
        ImVec2 vs = ImGui::CalcTextSize(shown.c_str());
        float vx = W - pad - vs.x;
        if (o.needsRestart) {
            const char* rs = "restart";
            ImVec2 rsz = ImGui::CalcTextSize(rs);
            dl->AddText(ImVec2(vx - rsz.x - 24, ry), cWarn, rs);
        }
        dl->AddText(ImVec2(vx, ry), r == g_sel ? cAcc : (th.value ? th.value : cText), shown.c_str());
    }
    if (items.empty()) dl->AddText(ImVec2(pad, listTop), cDim, "(nothing on this page)");
    // help for the selected option + controls
    float hy = H - g_s.fontPx * 4.6f;
    Rule(dl, pad, W - pad, hy - 10, orn ? cRule : cDim, rt, orn);
    if (!items.empty()) {
        const Option& o = opts[items[(std::min)(g_sel, (int)items.size() - 1)]];
        std::string h = o.help;
        if (!o.key.empty()) h += (h.empty() ? "" : "   ") + std::string("[") + o.key + "]";
        ImGui::SetCursorScreenPos(ImVec2(pad, hy));
        ImGui::PushTextWrapPos(W - pad);
        ImGui::PushStyleColor(ImGuiCol_Text, cDim);
        ImGui::TextWrapped("%s", h.c_str());
        ImGui::PopStyleColor(); ImGui::PopTextWrapPos();
    }
    const char* keys = "A: change   Y: undo   LB/RB: page   B: close";
    dl->AddText(ImVec2(pad, H - g_s.fontPx * 1.4f), cDim, keys);
    ImGui::End();
    ImGui::Render();
}

void SetInputCapture(std::function<bool()> capturing) { (void)capturing; }
bool IsOpen() { return g_open; }
void SetOpen(bool open) { if (open == g_open) return; if (open) { g_open = true; input::SetBlocking(true); } else Close(); }

} } } // namespace vrkit::menu::core
