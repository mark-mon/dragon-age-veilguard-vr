// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 mark-mon (Dragon Age: The Veilguard VR) - GPL-3.0, see LICENSE

// Stereo Rebuild, "left every frame" (vr_mode = rebuild). See rebuild.h.
//
// Per frame:
//   1. slhook, inside the game's DLSS evaluate: the depth Streamline is given (render size, reversed Z, D32S8) is copied
//      into a small ring of our own (CopyResource on the game's list - nothing else of the list's state is touched).
//   2. replay_classic (ExecuteCommandLists, mode 2): the game's batch runs as is (with the HUD grabbed and blanked as in
//      native stereo), the composite (the drawn eye's final image) is copied out, and Record() rebuilds the other eye:
//        Clear   - the depth map of the rebuilt eye (render size, R32_UINT, key = 1 / view depth: bigger = nearer)
//        Splat   - every drawn-eye depth texel goes to where the rebuilt eye sees it (InterlockedMax: nearest wins)
//        Resolve - every rebuilt-eye pixel looks its surface up in the drawn eye (4 nearest map texels, the one whose
//                  depth the drawn eye agrees with best), cracks from the farthest 3 x 3 neighbour; what the drawn eye
//                  cannot see (behind things) is filled from the farthest surface found in rings around the gap, looked
//                  up at that surface's own position (background stretched over the gap).
//   Cameras: everything is in the drawn eye's camera space; the rebuilt eye = the headset's eye-to-eye transform of the
//   frame (OpenXR poses of both eyes, translation x world_scale), so no game camera matrices are needed. Depth to view
//   distance from the near / far planes of the frame (Streamline constants).
//
// The rebuild method (forward depth splat + resolve against the drawn eye, gap fill from the background side) follows
// Rift Apart VR's "Frame Warp, Depth Based" (MIT, scubasteve2365, https://github.com/scubasteve2365/RiftApartVR) as used
// in Crimson Desert VR's Stereo Rebuild; the left-every-frame gap fill (farthest key in rings 2 .. 96 cells, looked up at
// that cell's own ray and depth) is CDVR 1.4.x's. Shader code written for this mod. See THIRD_PARTY_NOTICES.md.
#include "rebuild.h"

#include <windows.h>
#include <d3d12.h>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "xr_host.h"
#include "globals.h"
#include "log.h"

namespace davg {
namespace rebuild {
namespace {

static const char kHlsl[] = R"(
cbuffer C : register(b0) {
    float4 dR, dU, dB, dP;   // the rebuilt eye's camera axes (right, up, back) and position in the drawn eye's camera space
    float4 sTan, dTan;       // view tangents left, right, up, down: drawn eye, rebuilt eye
    float4 dp;               // x near, y far, z 1 = reversed depth, w depth agreement tolerance (0.07 = 7 %)
    float4 ext;              // the depth's extent in its texture: x left, y top, z width, w height (texels)
    float4 opt;              // x gap search radius (map texels), y debug view (1 = tint by source), z 1 = held image valid, w unused
    float4 hR, hU, hB, hP;   // Alternate: the rebuilt eye's own last drawn frame (held image) - its camera in the drawn eye's space
    float4 hTan;             // its tangents
};
Texture2D<float4> srcColor : register(t0);   // drawn eye, output size (display encoded)
Texture2D<float>  srcDepth : register(t1);   // drawn eye's depth (raw)
Texture2D<float4> heldColor : register(t2);  // Alternate: the rebuilt eye's own last drawn frame (output size)
RWTexture2D<uint>   map : register(u0);      // rebuilt eye's depth map (extent size), key = asuint(1 / view depth)
RWTexture2D<float4> outColor : register(u1); // rebuilt eye, output size
SamplerState lin : register(s0);

int2 Size() { return int2(ext.zw); }
float LinZ(float d) {
    float n = dp.x, f = dp.y;
    return dp.z > 0.5 ? n * f / max(d * (f - n) + n, 1e-12) : n * f / max(f - d * (f - n), 1e-12);
}
float SrcZ(int2 q) { return LinZ(srcDepth[int2(ext.xy) + clamp(q, int2(0, 0), Size() - 1)]); }
float3 Ray(float2 uv, float4 t) { return float3(lerp(t.x, t.y, uv.x), lerp(t.z, t.w, uv.y), -1); }
float3 DestToSrc(float3 p) { return dP.xyz + dR.xyz * p.x + dU.xyz * p.y + dB.xyz * p.z; }
float3 DestDirToSrc(float3 p) { return dR.xyz * p.x + dU.xyz * p.y + dB.xyz * p.z; }
float3 SrcToDest(float3 w) { float3 v = w - dP.xyz; return float3(dot(v, dR.xyz), dot(v, dU.xyz), dot(v, dB.xyz)); }
float2 ToUv(float3 e, float4 t) { float2 q = e.xy / -e.z; return float2((q.x - t.x) / (t.y - t.x), (q.y - t.z) / (t.w - t.z)); }

[numthreads(16, 16, 1)] void Clear(uint3 id : SV_DispatchThreadID) {
    if (all(id.xy < (uint2)Size())) map[id.xy] = 0;
}

[numthreads(16, 16, 1)] void Splat(uint3 id : SV_DispatchThreadID) {
    int2 size = Size();
    if (any(id.xy >= (uint2)size)) return;
    float z = SrcZ(int2(id.xy));
    float3 e = SrcToDest(Ray((id.xy + 0.5) / float2(size), sTan) * z);
    if (e.z >= -1e-4) return;
    float2 t = ToUv(e, dTan);
    if (any(t < 0) || any(t >= 1)) return;
    uint old;
    InterlockedMax(map[uint2(t * size)], asuint(1.0 / -e.z), old);
}

// A surface at map key `key` on this pixel's ray, looked up in the drawn eye: how well the drawn eye's depth agrees there
// (relative, smaller is better; 1e9 = it does not see it), and its colour.
float TryDrawn(uint key, float3 ray, out float4 color) {
    color = 0;
    if (key == 0) return 1e9;
    float3 w = DestToSrc(ray / asfloat(key));
    if (w.z >= -1e-4) return 1e9;
    float2 s = ToUv(w, sTan);
    if (any(s < 0) || any(s > 1)) return 1e9;
    float seen = SrcZ(int2(s * Size()));
    if (!(seen > -w.z * (1.0 - dp.w))) return 1e9;   // something nearer is in front of it in the drawn eye
    color = srcColor.SampleLevel(lin, s, 0);
    return abs(seen + w.z) / -w.z;
}

[numthreads(16, 16, 1)] void Resolve(uint3 id : SV_DispatchThreadID) {
    uint W, H;
    outColor.GetDimensions(W, H);
    if (id.x >= W || id.y >= H) return;
    int2 size = Size();
    float2 uv = (id.xy + 0.5) / float2(W, H);
    float3 ray = Ray(uv, dTan);
    int2 at = clamp(int2(uv * size), int2(0, 0), size - 1);
    float4 col = 0;
    int src = 0;
    // the 4 map texels around this pixel: the one the drawn eye agrees with best (outlines follow the drawn image)
    float2 f = uv * size - 0.5;
    int2 b = int2(floor(f));
    float best = 1e9;
    [unroll] for (int k = 0; k < 4; ++k) {
        int2 q = clamp(b + int2(k & 1, k >> 1), int2(0, 0), size - 1);
        float4 c;
        float m = TryDrawn(map[q], ray, c);
        if (m < best) { best = m; col = c; }
    }
    if (best < 1e8) src = 1;
    else {
        // cracks between splatted texels: the farthest neighbour (a crack at an outline is background)
        uint kk = 0;
        for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) {
            uint m = map[clamp(at + int2(x, y), int2(0, 0), size - 1)];
            if (m != 0 && (kk == 0 || m < kk)) kk = m;
        }
        float4 c;
        if (TryDrawn(kk, ray, c) < 1e8) { col = c; src = 1; }
    }
    if (src == 0) {
        // seen by neither: the farthest surface in rings around the gap, at its own position (background stretched over
        // the gap). Looking the drawn eye up along THIS pixel's ray instead lands on the thing that hides the gap.
        static const int kR[10] = {2, 3, 5, 8, 12, 18, 27, 40, 60, 96};
        uint bk = 0;
        int2 bq = at;
        for (int i = 0; i < 10 && bk == 0 && kR[i] <= opt.x; ++i) {
            for (int k = 0; k < 8; ++k) {
                int2 d = int2(k == 0 || k == 1 || k == 7 ? 1 : k == 3 || k == 4 || k == 5 ? -1 : 0,
                              k == 1 || k == 2 || k == 3 ? 1 : k == 5 || k == 6 || k == 7 ? -1 : 0);
                int2 q = clamp(at + d * kR[i], int2(0, 0), size - 1);
                uint m = map[q];
                if (m != 0 && (bk == 0 || m < bk)) { bk = m; bq = q; }
            }
        }
        if (opt.z > 0.5) {
            // Alternate: this eye's own last drawn frame saw behind the occluder - the gap's background (the farthest surface
            // found around it, or far away) looked up in the held image
            float zb = bk != 0 ? 1.0 / asfloat(bk) : dp.y * 0.5;
            float3 v = DestToSrc(ray * zb) - hP.xyz;
            float3 e = float3(dot(v, hR.xyz), dot(v, hU.xyz), dot(v, hB.xyz));
            if (e.z < -1e-4) {
                float2 h = ToUv(e, hTan);
                if (all(h >= 0) && all(h <= 1)) { col = heldColor.SampleLevel(lin, h, 0); src = 4; }
            }
        }
        if (src == 0 && bk != 0) {
            float3 w = DestToSrc(Ray((bq + 0.5) / float2(size), dTan) / asfloat(bk));
            if (w.z < -1e-4) { col = srcColor.SampleLevel(lin, saturate(ToUv(w, sTan)), 0); src = 2; }
        }
        if (src == 0) {   // nothing around: the drawn eye in this direction (far away)
            float3 v = DestDirToSrc(ray);
            col = srcColor.SampleLevel(lin, saturate(v.z < 0 ? ToUv(v, sTan) : uv), 0);
            src = 3;
        }
    }
    if (opt.y >= 0.5 && src > 1) col.rgb = col.rgb * 0.4 + (src == 2 ? float3(0, 0, 0.6) : src == 4 ? float3(0, 0.5, 0) : float3(0.6, 0, 0.6));
    outColor[id.xy] = float4(col.rgb, 1);
}
)";

struct Consts {
    float dR[4], dU[4], dB[4], dP[4];
    float sTan[4], dTan[4];
    float dp[4];
    float ext[4];
    float opt[4];
    float hR[4], hU[4], hB[4], hP[4];
    float hTan[4];
};
static_assert(sizeof(Consts) <= 256, "constants");

std::mutex g_mu;
ID3D12Device* g_dev = nullptr;
bool g_failed = false;
ID3D12RootSignature* g_rs = nullptr;
ID3D12PipelineState *g_clear = nullptr, *g_splat = nullptr, *g_resolve = nullptr;
ID3D12DescriptorHeap* g_heap = nullptr;
UINT g_inc = 0;
constexpr UINT kPerSet = 5, kSets = 8;
UINT g_set = 0;
ID3D12Resource* g_cb = nullptr;
uint8_t* g_cbMapped = nullptr;
constexpr UINT kCbSlot = 256, kCbSlots = 8;
UINT g_cbNext = 0;

// depth captures (ring)
constexpr int kCaps = 2;
struct Cap {
    ID3D12Resource* tex = nullptr;
    D3D12_RESOURCE_DESC desc{};
    uint32_t state = D3D12_RESOURCE_STATE_COMMON;
    uint32_t ext[4] = {};   // left, top, width, height
    float nearZ = 0.06f, farZ = 20000.f;
    uint64_t seq = 0;       // capture number (0 = none)
    bool valid = false;
};
Cap g_cap[kCaps];
uint64_t g_capSeq = 0;
std::unordered_map<ID3D12CommandList*, uint64_t> g_listCap;   // game list -> capture recorded on it
uint64_t g_submitted = 0;     // newest capture whose list was submitted
uint64_t g_usedSubmitted = 0; int g_reuse = 0;   // capture the last rebuild used / rebuilds in a row with the same one
ID3D12Resource* g_map = nullptr; UINT g_mapW = 0, g_mapH = 0;
std::vector<std::pair<ULONGLONG, ID3D12Resource*>> g_grave;   // replaced textures, released 5 s later (frames in flight)

std::atomic<uint64_t> s_held{0}; bool s_heldLogged = false;
std::atomic<uint64_t> s_caps{0}, s_capsWin{0}, s_rebuilds{0}, s_noDepth{0}, s_stale{0}, s_capFail{0};
std::atomic<int> c_search{96}, c_debug{0};
std::atomic<float> c_tol{0.07f};

void Retire(ID3D12Resource*& r) { if (r) { g_grave.push_back({GetTickCount64(), r}); r = nullptr; } }
void Bury() {
    const ULONGLONG now = GetTickCount64();
    for (size_t i = 0; i < g_grave.size();)
        if (now - g_grave[i].first > 5000) { g_grave[i].second->Release(); g_grave[i] = g_grave.back(); g_grave.pop_back(); } else ++i;
}

void Tr(ID3D12GraphicsCommandList* l, ID3D12Resource* r, uint32_t a, uint32_t b) {
    if (a == b) return;
    D3D12_RESOURCE_BARRIER x{};
    x.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    x.Transition = {r, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, (D3D12_RESOURCE_STATES)a, (D3D12_RESOURCE_STATES)b};
    l->ResourceBarrier(1, &x);
}

DXGI_FORMAT DepthSrv(DXGI_FORMAT f) {
    switch (f) {
    case DXGI_FORMAT_R32G8X24_TYPELESS: case DXGI_FORMAT_D32_FLOAT_S8X24_UINT: return DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS;
    case DXGI_FORMAT_R32_TYPELESS: case DXGI_FORMAT_D32_FLOAT: case DXGI_FORMAT_R32_FLOAT: return DXGI_FORMAT_R32_FLOAT;
    case DXGI_FORMAT_R24G8_TYPELESS: case DXGI_FORMAT_D24_UNORM_S8_UINT: return DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
    case DXGI_FORMAT_R16_TYPELESS: case DXGI_FORMAT_D16_UNORM: return DXGI_FORMAT_R16_UNORM;
    default: return DXGI_FORMAT_UNKNOWN;
    }
}
DXGI_FORMAT Typed(DXGI_FORMAT f) {
    switch (f) {
    case DXGI_FORMAT_R10G10B10A2_TYPELESS: return DXGI_FORMAT_R10G10B10A2_UNORM;
    case DXGI_FORMAT_R8G8B8A8_TYPELESS: case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: return DXGI_FORMAT_R8G8B8A8_UNORM;
    case DXGI_FORMAT_B8G8R8A8_TYPELESS: case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: return DXGI_FORMAT_B8G8R8A8_UNORM;
    case DXGI_FORMAT_R16G16B16A16_TYPELESS: return DXGI_FORMAT_R16G16B16A16_FLOAT;
    default: return f;
    }
}

bool Init(ID3D12Device* dev) {
    if (g_rs) return true;
    if (g_failed || !dev) return false;
    g_failed = true;   // until everything below worked
    g_dev = dev;
    using Compile_t = HRESULT(WINAPI*)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO*, ID3DInclude*, LPCSTR, LPCSTR, UINT, UINT, ID3DBlob**, ID3DBlob**);
    HMODULE m = LoadLibraryW(L"d3dcompiler_47.dll");
    auto compile = m ? reinterpret_cast<Compile_t>(GetProcAddress(m, "D3DCompile")) : nullptr;
    if (!compile) { LOGE("rebuild: d3dcompiler_47.dll not found"); return false; }
    D3D12_DESCRIPTOR_RANGE ranges[2]{};
    ranges[0] = {D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 3, 0, 0, 0};
    ranges[1] = {D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 2, 0, 0, 3};
    D3D12_ROOT_PARAMETER params[2]{};
    params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    params[1].DescriptorTable = {2, ranges};
    D3D12_STATIC_SAMPLER_DESC ss{};
    ss.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    ss.AddressU = ss.AddressV = ss.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    ss.MaxLOD = D3D12_FLOAT32_MAX;
    D3D12_ROOT_SIGNATURE_DESC rsd{2, params, 1, &ss, D3D12_ROOT_SIGNATURE_FLAG_NONE};
    ID3DBlob *blob = nullptr, *err = nullptr;
    if (FAILED(D3D12SerializeRootSignature(&rsd, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &err)) ||
        FAILED(dev->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&g_rs)))) {
        LOGE("rebuild: root signature failed");
        g_rs = nullptr;
        return false;
    }
    blob->Release();
    const struct { const char* entry; ID3D12PipelineState** out; } stages[3] = {{"Clear", &g_clear}, {"Splat", &g_splat}, {"Resolve", &g_resolve}};
    for (const auto& st : stages) {
        ID3DBlob *cs = nullptr, *e = nullptr;
        if (FAILED(compile(kHlsl, sizeof(kHlsl) - 1, "davg_rebuild", nullptr, nullptr, st.entry, "cs_5_1", 0, 0, &cs, &e))) {
            LOGE("rebuild: shader %s failed: %s", st.entry, e ? (const char*)e->GetBufferPointer() : "?");
            g_rs->Release(); g_rs = nullptr;
            return false;
        }
        D3D12_COMPUTE_PIPELINE_STATE_DESC pd{};
        pd.pRootSignature = g_rs;
        pd.CS = {cs->GetBufferPointer(), cs->GetBufferSize()};
        HRESULT hr = dev->CreateComputePipelineState(&pd, IID_PPV_ARGS(st.out));
        cs->Release();
        if (FAILED(hr)) { LOGE("rebuild: pipeline %s failed (%08lX)", st.entry, (unsigned long)hr); g_rs->Release(); g_rs = nullptr; return false; }
    }
    D3D12_DESCRIPTOR_HEAP_DESC hd{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, kPerSet * kSets, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0};
    if (FAILED(dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&g_heap)))) { g_rs->Release(); g_rs = nullptr; return false; }
    g_inc = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    D3D12_HEAP_PROPERTIES up{D3D12_HEAP_TYPE_UPLOAD};
    D3D12_RESOURCE_DESC bd{};
    bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    bd.Width = (UINT64)kCbSlot * kCbSlots;
    bd.Height = 1; bd.DepthOrArraySize = 1; bd.MipLevels = 1; bd.SampleDesc.Count = 1;
    bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (FAILED(dev->CreateCommittedResource(&up, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&g_cb))) ||
        FAILED(g_cb->Map(0, nullptr, reinterpret_cast<void**>(&g_cbMapped)))) { g_rs->Release(); g_rs = nullptr; return false; }
    g_cb->SetName(L"davgvr rebuild constants");
    g_failed = false;
    LOGI("rebuild: pipelines ready");
    return true;
}

bool EnsureMap(UINT w, UINT h) {
    if (g_map && g_mapW == w && g_mapH == h) return true;
    Retire(g_map);
    D3D12_HEAP_PROPERTIES hp{D3D12_HEAP_TYPE_DEFAULT};
    D3D12_RESOURCE_DESC d{};
    d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    d.Width = w; d.Height = h; d.DepthOrArraySize = 1; d.MipLevels = 1; d.Format = DXGI_FORMAT_R32_UINT; d.SampleDesc.Count = 1;
    d.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    if (FAILED(g_dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, nullptr, IID_PPV_ARGS(&g_map)))) {
        LOGE("rebuild: depth map %ux%u failed", w, h);
        g_map = nullptr; g_mapW = g_mapH = 0;
        return false;
    }
    g_map->SetName(L"davgvr rebuild map");
    g_mapW = w; g_mapH = h;
    LOGI("rebuild: depth map %u x %u", w, h);
    return true;
}

// quaternion helpers (OpenXR: x, y, z, w)
struct V3 { float x, y, z; };
V3 QRot(const XrQuaternionf& q, V3 v) {
    V3 u{q.x, q.y, q.z};
    float s = q.w;
    V3 t{2 * (u.y * v.z - u.z * v.y), 2 * (u.z * v.x - u.x * v.z), 2 * (u.x * v.y - u.y * v.x)};
    return {v.x + s * t.x + (u.y * t.z - u.z * t.y), v.y + s * t.y + (u.z * t.x - u.x * t.z), v.z + s * t.z + (u.x * t.y - u.y * t.x)};
}
XrQuaternionf QInv(const XrQuaternionf& q) { return {-q.x, -q.y, -q.z, q.w}; }
void Put(float* o, V3 v, float w = 0) { o[0] = v.x; o[1] = v.y; o[2] = v.z; o[3] = w; }
void PutTan(float* o, const XrFovf& f) { o[0] = std::tan(f.angleLeft); o[1] = std::tan(f.angleRight); o[2] = std::tan(f.angleUp); o[3] = std::tan(f.angleDown); }

}  // namespace

void ApplyConfig() {
    c_search = G().cfg.GetInt("rebuild_gap_search", 96);
    c_debug = G().cfg.GetBool("rebuild_debug_view", false) ? 1 : 0;
    c_tol = G().cfg.GetFloat("rebuild_depth_tolerance", 0.07f);
}

void CaptureDepth(ID3D12GraphicsCommandList* cl, ID3D12Resource* depth, uint32_t state, const uint32_t extent[4], float nearZ, float farZ) {
    if (!cl || !depth) return;
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_dev) {
        ID3D12Device* dev = nullptr;
        if (FAILED(cl->GetDevice(IID_PPV_ARGS(&dev))) || !dev) return;
        const bool ok = Init(dev);
        dev->Release();   // the game's device outlives us
        if (!ok) return;
    }
    if (!g_rs) return;
    const D3D12_RESOURCE_DESC dd = depth->GetDesc();
    if (dd.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D || DepthSrv(dd.Format) == DXGI_FORMAT_UNKNOWN || dd.SampleDesc.Count != 1) {
        static int warned = 0;
        if (warned++ < 5) LOGW("rebuild: DLSS depth %p is not a plain depth texture (format %d, %llux%u, samples %u) - not captured", depth, (int)dd.Format,
                               (unsigned long long)dd.Width, dd.Height, dd.SampleDesc.Count);
        s_capFail++;
        return;
    }
    Bury();
    Cap& c = g_cap[g_capSeq % kCaps];
    if (!c.tex || c.desc.Width != dd.Width || c.desc.Height != dd.Height || c.desc.Format != dd.Format || c.desc.MipLevels != dd.MipLevels ||
        c.desc.DepthOrArraySize != dd.DepthOrArraySize || c.desc.Flags != (dd.Flags & ~D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE)) {
        Retire(c.tex);
        D3D12_HEAP_PROPERTIES hp{D3D12_HEAP_TYPE_DEFAULT};
        D3D12_RESOURCE_DESC d = dd;
        d.Flags &= ~D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE;
        d.Alignment = 0;
        if (FAILED(g_dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&c.tex)))) {
            LOGE("rebuild: depth copy %llux%u format %d failed", (unsigned long long)dd.Width, dd.Height, (int)dd.Format);
            c.tex = nullptr; c.valid = false; s_capFail++;
            return;
        }
        c.tex->SetName(L"davgvr rebuild depth");
        c.desc = d;
        c.state = D3D12_RESOURCE_STATE_COPY_DEST;
        LOGI("rebuild: depth copy %llu x %u format %d (game state %X, extent %u,%u %ux%u, near %.3f far %.1f)", (unsigned long long)dd.Width, dd.Height,
             (int)dd.Format, state, extent[0], extent[1], extent[2], extent[3], nearZ, farZ);
    }
    const uint32_t kCopySrc = D3D12_RESOURCE_STATE_COPY_SOURCE;
    if (state != kCopySrc) Tr(cl, depth, state, kCopySrc);
    Tr(cl, c.tex, c.state, D3D12_RESOURCE_STATE_COPY_DEST);
    cl->CopyResource(c.tex, depth);
    const uint32_t kRead = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
    Tr(cl, c.tex, D3D12_RESOURCE_STATE_COPY_DEST, kRead);
    if (state != kCopySrc) Tr(cl, depth, kCopySrc, state);
    c.state = kRead;
    uint32_t l = extent[0], t = extent[1], w = extent[2], h = extent[3];
    if (!w || !h || l + w > dd.Width || t + h > dd.Height) { l = t = 0; w = (uint32_t)dd.Width; h = dd.Height; }
    c.ext[0] = l; c.ext[1] = t; c.ext[2] = w; c.ext[3] = h;
    c.nearZ = nearZ > 0 ? nearZ : 0.06f;
    c.farZ = farZ > c.nearZ ? farZ : 20000.f;
    c.seq = ++g_capSeq;
    c.valid = true;
    if (g_listCap.size() > 64) g_listCap.clear();
    g_listCap[cl] = c.seq;
    s_capsWin++;
    if (s_caps++ == 0) LOGI("rebuild: first depth capture (%ux%u at %u,%u)", w, h, l, t);
}

void OnSubmit(ID3D12CommandList* const* lists, unsigned n) {
    std::lock_guard<std::mutex> lk(g_mu);
    if (g_listCap.empty()) return;
    for (unsigned i = 0; i < n; i++) {
        auto it = g_listCap.find(lists[i]);
        if (it == g_listCap.end()) continue;
        if (it->second > g_submitted) g_submitted = it->second;
        g_listCap.erase(it);
    }
}

bool HaveDepth() {
    std::lock_guard<std::mutex> lk(g_mu);
    return g_submitted != 0 && g_capSeq - g_submitted < kCaps;
}

bool Record(ID3D12GraphicsCommandList* l, ID3D12Resource* drawn, ID3D12Resource* held, ID3D12Resource* out, const Cams& cams) {
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_rs || !l || !drawn || !out) return false;
    if (!g_submitted) { s_noDepth++; return false; }
    if (g_capSeq - g_submitted >= kCaps) { s_noDepth++; return false; }   // overwritten since (should not happen)
    Cap& c = g_cap[(g_submitted - 1) % kCaps];
    if (!c.valid || c.seq != g_submitted || !c.tex) { s_noDepth++; return false; }
    // the same capture again (a frame without a DLSS pass - menus, loading): fine for a few frames, then stop
    if (g_submitted == g_usedSubmitted) { if (++g_reuse > 3) { s_stale++; return false; } } else { g_reuse = 0; g_usedSubmitted = g_submitted; }
    if (!EnsureMap(c.ext[2], c.ext[3])) return false;
    const D3D12_RESOURCE_DESC od = out->GetDesc();
    // constants: the rebuilt eye in the drawn eye's camera space
    Consts k{};
    // world cameras (rows right, up, back, position) -> the drawn eye's camera space (double: world positions can be large)
    auto inDrawn = [&](const float* x, float* R, float* U, float* B, float* P) {
        const float* d = cams.drawn;
        auto axis = [&](const float* a, float* o) {
            for (int i = 0; i < 3; i++) o[i] = (float)((double)a[0] * d[i * 3] + (double)a[1] * d[i * 3 + 1] + (double)a[2] * d[i * 3 + 2]);
            o[3] = 0;
        };
        axis(x + 0, R); axis(x + 3, U); axis(x + 6, B);
        const double v[3] = {(double)x[9] - d[9], (double)x[10] - d[10], (double)x[11] - d[11]};
        for (int i = 0; i < 3; i++) P[i] = (float)(v[0] * d[i * 3] + v[1] * d[i * 3 + 1] + v[2] * d[i * 3 + 2]);
        P[3] = 0;
    };
    inDrawn(cams.other, k.dR, k.dU, k.dB, k.dP);
    PutTan(k.sTan, cams.drawnFov);
    PutTan(k.dTan, cams.otherFov);
    const bool useHeld = held && cams.heldValid;
    if (useHeld) { inDrawn(cams.held, k.hR, k.hU, k.hB, k.hP); PutTan(k.hTan, cams.heldFov); }
    k.opt[2] = useHeld ? 1.f : 0.f;
    if (useHeld) s_held++;
    k.dp[0] = c.nearZ; k.dp[1] = c.farZ; k.dp[2] = 1.f; k.dp[3] = c_tol.load();
    for (int i = 0; i < 4; i++) k.ext[i] = (float)c.ext[i];
    k.opt[0] = (float)c_search.load();
    k.opt[1] = (float)c_debug.load();
    const UINT cbSlot = g_cbNext++ % kCbSlots;
    memcpy(g_cbMapped + (size_t)cbSlot * kCbSlot, &k, sizeof(k));
    // descriptors: t0 drawn colour, t1 depth, u0 map, u1 out
    const UINT set = (g_set++ % kSets) * kPerSet;
    D3D12_CPU_DESCRIPTOR_HANDLE cpu = g_heap->GetCPUDescriptorHandleForHeapStart();
    cpu.ptr += (SIZE_T)set * g_inc;
    D3D12_GPU_DESCRIPTOR_HANDLE gpu = g_heap->GetGPUDescriptorHandleForHeapStart();
    gpu.ptr += (UINT64)set * g_inc;
    D3D12_SHADER_RESOURCE_VIEW_DESC sd{};
    sd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    sd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    sd.Texture2D.MipLevels = 1;
    sd.Format = Typed(drawn->GetDesc().Format);
    g_dev->CreateShaderResourceView(drawn, &sd, cpu);
    cpu.ptr += g_inc;
    sd.Format = DepthSrv(c.desc.Format);
    g_dev->CreateShaderResourceView(c.tex, &sd, cpu);
    cpu.ptr += g_inc;
    ID3D12Resource* h = useHeld ? held : drawn;   // (unused when not valid)
    sd.Format = Typed(h->GetDesc().Format);
    g_dev->CreateShaderResourceView(h, &sd, cpu);
    cpu.ptr += g_inc;
    D3D12_UNORDERED_ACCESS_VIEW_DESC ud{};
    ud.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
    ud.Format = DXGI_FORMAT_R32_UINT;
    g_dev->CreateUnorderedAccessView(g_map, nullptr, &ud, cpu);
    cpu.ptr += g_inc;
    ud.Format = Typed(od.Format);
    g_dev->CreateUnorderedAccessView(out, nullptr, &ud, cpu);
    // record
    Tr(l, out, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    ID3D12DescriptorHeap* heaps[] = {g_heap};
    l->SetDescriptorHeaps(1, heaps);
    l->SetComputeRootSignature(g_rs);
    l->SetComputeRootConstantBufferView(0, g_cb->GetGPUVirtualAddress() + (UINT64)cbSlot * kCbSlot);
    l->SetComputeRootDescriptorTable(1, gpu);
    D3D12_RESOURCE_BARRIER ub{};
    ub.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
    ub.UAV.pResource = g_map;
    const UINT mx = (c.ext[2] + 15) / 16, my = (c.ext[3] + 15) / 16;
    l->SetPipelineState(g_clear);
    l->Dispatch(mx, my, 1);
    l->ResourceBarrier(1, &ub);
    l->SetPipelineState(g_splat);
    l->Dispatch(mx, my, 1);
    l->ResourceBarrier(1, &ub);
    l->SetPipelineState(g_resolve);
    l->Dispatch((UINT)((od.Width + 15) / 16), (od.Height + 15) / 16, 1);
    Tr(l, out, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COMMON);
    ++s_rebuilds;
    static bool s_firstLogged = false;   // (s_rebuilds is reset by the 10 s report)
    if (!s_firstLogged && (s_firstLogged = true))
        LOGI("rebuild: first rebuilt eye (%llux%u from depth %ux%u; other eye at %.4f %.4f %.4f in the drawn eye's space, near %.3f far %.1f, "
             "tan drawn %.3f %.3f %.3f %.3f rebuilt %.3f %.3f %.3f %.3f)", (unsigned long long)od.Width, od.Height, c.ext[2], c.ext[3],
             k.dP[0], k.dP[1], k.dP[2], c.nearZ, c.farZ, k.sTan[0], k.sTan[1], k.sTan[2], k.sTan[3], k.dTan[0], k.dTan[1], k.dTan[2], k.dTan[3]);
    if (useHeld && !s_heldLogged) { s_heldLogged = true; LOGI("rebuild: alternate - first held-image infill (held camera at %.4f %.4f %.4f)", k.hP[0], k.hP[1], k.hP[2]); }
    return true;
}

void Report() {
    LOGI("rebuild: %llu rebuilt eyes (%llu with held-image infill), %llu depth captures, %llu without depth, %llu stale, %llu capture failures (10 s)",
         (unsigned long long)s_rebuilds.exchange(0), (unsigned long long)s_held.exchange(0), (unsigned long long)s_capsWin.exchange(0),
         (unsigned long long)s_noDepth.exchange(0), (unsigned long long)s_stale.exchange(0), (unsigned long long)s_capFail.exchange(0));
}

}  // namespace rebuild
}  // namespace davg
