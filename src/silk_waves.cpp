#include "silk_waves.h"
#include "tracy_helper.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <unordered_map>

namespace silk_waves {

namespace {

// ---------------------------------------------------------------------------
// GLSL ES 3.00 shaders ported from https://github.com/kacboy/silk-waves-web
// Original shader code: MIT License, Copyright (c) 2026 the MaiCord authors.
// ---------------------------------------------------------------------------

const char *kVertexShader = R"GLSL(#version 300 es
precision highp float;
void main() {
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)GLSL";

const char *kFragmentPrelude = R"GLSL(#version 300 es
precision highp float;
precision highp int;
precision highp sampler2D;

uniform vec3 iResolution;
uniform float iTime;
uniform float iTimeDelta;
uniform int iFrame;
uniform vec4 iDate;
uniform vec4 iMouse;
uniform sampler2D iChannel0;
uniform sampler2D iChannel1;
uniform sampler2D iChannel2;
uniform sampler2D iChannel3;

uniform float uWaves;
uniform float uGlitter;
uniform vec3 uColorTop;
uniform vec3 uColorBottom;
uniform vec3 uColorGlow;

out vec4 _outColor;
)GLSL";

const char *kCommonGlsl = R"GLSL(
// Silk Waves (Shadertoy port), Common.
// MIT License. Copyright (c) 2026 the MaiCord authors.
// Ported from https://github.com/kacboy/silk-waves-web

#define MONTH    0
#define SKY      0
#define SPEED    1.0
#define WAVES    uWaves
#define GLITTER  uGlitter
#define GLARE    1.0

const float kPi = 3.14159265;

const float kStep = 2.0e-4, kWrap = 10.0, kFade = 0.0216, kStartClock = 0.8, kStartLag = 0.7982;
const float kRest = 0.306, kTension = 0.25, kDamping = 2.0e-4, kPush = 0.1, kPull = 0.04;
const vec2 kEdge = vec2(0.4, 0.2);
const int kMoodRow = 76, kFlakeRow = 77;

float frame_steps(float delta) { return clamp(delta * 60.0 * SPEED, 0.0, 8.0); }

vec3 driven_edge(int row, float t) {
    float tau = float(row) / 19.0 + t;
    return vec3(0.0, kEdge.x * (0.5 + 0.5 * sin(11.0 * tau)), kEdge.y * 0.5 * (1.0 + cos(15.0 * tau)));
}

vec4 hash4(vec2 p) {
    uvec4 v = uvec4(floatBitsToUint(p.x), floatBitsToUint(p.y), floatBitsToUint(p.x + p.y), 0x9e3779b9u) * 1664525u + 1013904223u;
    v.x += v.y * v.w; v.y += v.z * v.x; v.z += v.x * v.y; v.w += v.y * v.z;
    v ^= v >> 16u;
    v.x += v.y * v.w; v.y += v.z * v.x; v.z += v.x * v.y; v.w += v.y * v.z;
    return vec4(v >> 8u) * (1.0 / 16777216.0);
}

struct Mood {
    float sky; vec2 sun; float brightness, sheen, density, exposure, white, turn, flake, flare;
    vec3 scale, top, bottom, glow;
};
const vec4 kBrightness = vec4(0.9, 1.12, 0.7, 1.06), kSheen = vec4(0.52, 0.46, 0.64, 0.5);
const vec4 kDensity = vec4(1.76, 1.87, 1.87, 1.76), kExposure = vec4(1.41, 1.10, 1.05, 1.20);
const vec4 kWhite = vec4(1.0, 1.0, 0.9, 1.0), kTurn = vec4(10.0, 18.1, 18.1, 18.1);
const vec4 kFlakeSize = vec4(0.054, 0.054, 0.047, 0.047), kFlare = vec4(-1.834, -1.34, -1.34, -1.834);
const vec4 kScaleY = vec4(1.2, 1.275, 1.275, 1.2), kScaleZ = vec4(3.0, 2.89, 2.89, 3.0);

Mood mood(vec4 date) {
    Mood m;
    float h = SKY == 2 ? 12.0 : SKY == 3 ? 0.0 : date.w / 3600.0;
    float dawn = smoothstep(1.0, 5.0, h), day = smoothstep(7.0, 11.0, h), dusk = smoothstep(13.0, 17.0, h);
    float night = smoothstep(19.0, 23.0, h);
    vec4 w = vec4(1.0 - dawn + night, dawn * (1.0 - day), day * (1.0 - dusk), dusk * (1.0 - night));
    m.sky = 1.0 - smoothstep(0.0, 5.2, h) * (1.0 - smoothstep(18.5, 20.3, h));
    float x = h / 24.0, hour = 24.0 * (x * x * (3.0 - 2.0 * x) + 2.7 * x * (1.0 - x) * (1.0 - 2.0 * x));
    m.sun = vec2(pow(clamp(sin((hour - 5.5) * kPi / 13.0), 0.0, 1.0), 0.8), (hour - 6.0) / 12.0);
    m.brightness = dot(w, kBrightness);
    m.sheen = dot(w, kSheen);
    m.density = dot(w, kDensity);
    m.exposure = dot(w, kExposure) * 1.006;
    m.white = dot(w, kWhite);
    m.turn = dot(w, kTurn);
    m.flake = dot(w, kFlakeSize);
    m.flare = dot(w, kFlare);
    m.scale = vec3(3.2, dot(w, kScaleY), dot(w, kScaleZ));
    m.top = m.bottom = m.glow = vec3(0.0);
    return m;
}

vec3 month_colour(int which, vec4 date) {
    return which == 0 ? uColorTop : which == 1 ? uColorBottom : uColorGlow;
}

vec4 mood_texel(Mood m, int index, vec4 date) {
    return index == 0 ? vec4(m.brightness, m.sheen, m.density, m.exposure)
         : index == 1 ? vec4(m.white, m.turn, m.flake, m.flare)
         : index == 2 ? vec4(m.scale.yz, m.sky, m.sun.x)
         : vec4(month_colour(min(index, 5) - 3, date), index == 3 ? m.sun.y : 0.0);
}
Mood stored_mood(sampler2D state) {
    vec4 v0 = texelFetch(state, ivec2(0, kMoodRow), 0), v1 = texelFetch(state, ivec2(1, kMoodRow), 0);
    vec4 v2 = texelFetch(state, ivec2(2, kMoodRow), 0), v3 = texelFetch(state, ivec2(3, kMoodRow), 0);
    vec4 v4 = texelFetch(state, ivec2(4, kMoodRow), 0), v5 = texelFetch(state, ivec2(5, kMoodRow), 0);
    Mood m;
    m.brightness = v0.x; m.sheen = v0.y; m.density = v0.z; m.exposure = v0.w;
    m.white = v1.x; m.turn = v1.y; m.flake = v1.z; m.flare = v1.w;
    m.scale = vec3(3.2, v2.xy); m.sky = v2.z; m.sun = vec2(v2.w, v3.w);
    m.top = v3.xyz; m.bottom = v4.xyz; m.glow = v5.xyz;
    return m;
}

const vec3 kBox = vec3(5.677, 1.0, 1.0);
const float kOriginY = -0.47;
const vec3 kAxis = vec3(-0.9942, 0.0868, 0.0654);
const vec3 kOffset = vec3(-8.2, -1.088, -8.4);
const float kFocalY = 2.00569, kFocalX = 2.00569 / (16.0 / 9.0);

vec4 bspline(float t) {
    float s = 1.0 - t, t2 = t * t;
    return vec4(s * s * s, 3.0 * t2 * t - 6.0 * t2 + 4.0, -3.0 * t2 * t + 3.0 * t2 + 3.0 * t + 1.0, t2 * t) / 6.0;
}
vec4 bspline_slope(float t) {
    float s = 1.0 - t;
    return vec4(-s * s, 3.0 * t * t - 4.0 * t, -3.0 * t * t + 2.0 * t + 1.0, t * t) * 0.5;
}
float lattice_height(float u, float T) {
    float bump = u - (sin(0.1 * T) + 0.2) / 1.2;
    return 0.24 * (1.0 + tanh(u - 0.5)) * (3.0 + sin(2.0 * T)) * sin(7.85 * u - 2.5 * T - 1.25)
         + 0.5 * sin(0.25 * T) + exp(-50.0 * bump * bump);
}
vec3 deform(vec3 g, float T, float fade, vec3 scale) {
    vec3 box = (g - vec3(0.0, kOriginY, 0.0)) / kBox;
    vec3 s = clamp(box, 0.0, 0.999) * vec3(8.0, 4.0, 4.0);
    vec3 cell = floor(s);
    vec4 bx = bspline(s.x - cell.x), bz = bspline(s.z - cell.z);
    vec2 ripple = vec2(0.0);
    for (int c = 0; c < 4; ++c) {
        float w = 6.28 * clamp(cell.z + float(c) - 1.0, 0.0, 3.0) * 0.25;
        ripple += bz[c] * sin(vec2(T + 100.0, T) - w) * 0.125;
    }
    vec2 shift = vec2(0.0);
    for (int a = 0; a < 4; ++a) {
        float u = clamp(cell.x + float(a) - 1.0, 0.0, 7.0) * 0.125;
        float height = mix(lattice_height(u, T + 100.0) + ripple.x, lattice_height(u, T) + ripple.y, fade);
        shift += bx[a] * vec2(kBox.x * (1.3 * u * u + 0.2 * u - 0.15), kBox.y * height + kOriginY);
    }
    return (box + vec3(shift, 0.0)) * scale;
}
vec3 control_point(vec3 node, float t, Mood m) {
    float x = node.x - m.flare, u = clamp(x * 0.2, 0.0, 1.0);
    float flare = x < 0.0 ? 0.3 : 1.3 - cos(x * kPi * 0.5) * (1.0 - u * u * (3.0 - 2.0 * u));
    vec3 p = deform(vec3(node.x, node.yz * flare), 10.0 * t, clamp(t / kFade, 0.0, 1.0), m.scale);
    float s = sin(radians(m.turn)), c = cos(radians(m.turn));
    return p * c + cross(kAxis, p) * s + kAxis * dot(kAxis, p) * (1.0 - c) + kOffset;
}

void surface(sampler2D state, vec2 uv, int block, out vec3 position, out vec3 along, out vec3 across) {
    ivec2 cell = min(ivec2(uv), 15);
    vec2 f = uv - vec2(cell);
    vec4 bu = bspline(f.x), bv = bspline(f.y), du = bspline_slope(f.x), dv = bspline_slope(f.y);
    position = along = across = vec3(0.0);
    for (int a = 0; a < 4; ++a) {
        vec3 row = vec3(0.0), row_slope = vec3(0.0);
        for (int b = 0; b < 4; ++b) {
            vec3 c = texelFetch(state, ivec2(cell.x + b, block + cell.y + a), 0).xyz;
            row += bu[b] * c;
            row_slope += du[b] * c;
        }
        position += bv[a] * row;
        along += bv[a] * row_slope;
        across += dv[a] * row;
    }
}

vec4 clip_of(vec3 p) { return vec4(kFocalX * p.x, kFocalY * p.y, -1.0002 * p.z - 0.2002, -p.z); }
vec2 output_scale(vec2 res) {
    float stretch = 16.0 / 9.0 * res.y / res.x;
    return stretch >= 1.0 ? vec2(stretch, 1.0) : vec2(1.0, 1.0 / stretch);
}
vec2 frame_uv(vec2 uv, vec2 res) { return 0.5 + (uv - 0.5) / output_scale(res); }
vec3 to_pixel(vec3 p, vec2 res) {
    vec4 c = clip_of(p);
    vec2 ndc = c.xy * output_scale(res) / c.w;
    return vec3((ndc.x * 0.5 + 0.5) * res.x, (0.5 - 0.5 * ndc.y) * res.y, c.w);
}
vec3 pixel_ray(vec2 pixel, vec2 res) {
    vec2 ndc = vec2(pixel.x / res.x * 2.0 - 1.0, 1.0 - pixel.y / res.y * 2.0) / output_scale(res);
    return vec3(ndc.x / kFocalX, ndc.y / kFocalY, -1.0);
}

const float kBlack = 0.061;
vec3 tone(vec3 radiance, Mood m) {
    vec3 x = max(m.exposure * (radiance - kBlack), 0.0);
    return x * (1.0 + x / (m.white * m.white)) / (1.0 + x);
}
vec3 day_sky(vec3 top, vec3 bottom, vec2 uv, vec2 sun) {
    vec3 base = mix(top, bottom, smoothstep(0.0, 1.0, uv.y));
    vec2 spot = vec2(sun.y, 0.75 - 0.5 * sun.x) - uv;
    vec3 shown = min(sun.x * (base + 0.12 * exp(-dot(spot, spot) * 6.0)), 0.98);
    float white2 = 0.9 * 0.9;
    vec3 x = (sqrt((1.0 - shown) * (1.0 - shown) + 4.0 * shown / white2) - (1.0 - shown)) * white2 * 0.5;
    return x / (1.05 * 1.006) + kBlack;
}
vec3 night_sky(vec3 glow, vec2 uv) {
    vec3 bottom = (glow / (1.41 * 1.006) + kBlack) * 0.74;
    return mix(bottom * 0.13, bottom, pow(clamp(uv.y, 0.0, 1.0), 1.35)) * (0.95 + 0.1 * uv.x);
}
vec3 sky(vec2 uv, Mood m) {
    return vec3(0.0);
}

float line_level(float k) { return k <= 0.375 ? 0.5 - 1.92 * max(k - 0.125, 0.0) : 0.02 * clamp((0.625 - k) * 4.0, 0.0, 1.0); }
float sheen_level(float u) {
    float x = (u - 0.058) / 0.0354;
    return u < 0.058 ? 0.99 * smoothstep(0.031, 0.058, u) : 0.99 * pow(1.0 + x * x, -1.53);
}
float rim(float n) { return min(1.0, min(n, 127.0 - n) * (10.0 / 127.0)); }

const float kTick = 0.0089, kDrag = 0.03, kKick = 0.225, kGravity = -6.8e-5, kSpin = 2.74 / 60.0;
const vec3 kBoundsLow = vec3(-10.0, -10.0, -12.0), kBoundsHigh = vec3(10.0, 10.0, 7.0);
const vec3 kEye = vec3(0.0, 0.0, 2.0), kLamp = vec3(4.2, 2.6, -7.6);
const vec4 kFocus = vec4(6.1, 7.4, 12.8, 16.9);

vec4 quaternion_product(vec4 a, vec4 b) {
    return vec4(a.w * b.xyz + b.w * a.xyz + cross(a.xyz, b.xyz), a.w * b.w - dot(a.xyz, b.xyz));
}
vec3 rotate(vec4 q, vec3 v) { return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v); }
vec3 film_tint(vec3 normal) {
    vec3 film = 0.5 + 0.5 * cos(2.0 * kPi * (length(normal.xy) * 1.7 + vec3(0.0, 0.33, 0.67)));
    return vec3(1.0, 0.89, 0.85) * mix(vec3(1.0), film * 1.4, 0.35);
}

const int kFlakeX = 128;
ivec2 flake_texel(int id, int item) { return ivec2(kFlakeX + (id & 63), (id >> 6) + 32 * item); }
int crossing_slots(vec2 res) { return res.y >= 300.0 ? 2 : 1; }
const int kBinTexels = 12;
int tile_size(vec2 res) { return max(kBinTexels, int(res.y / 34.0 + 0.5)); }
int bin_row(vec2 res) { return 128 * crossing_slots(res) + 8; }
)GLSL";

const char *kBufferAGlsl = R"GLSL(
const uvec4 kWarm[181] = uvec4[181](
    uvec4(2906191770u,2228755344u,2449172255u,2161822228u), uvec4(2301935314u,3306521363u,2607879810u,1171993695u),
    uvec4(1923972644u,2259061680u,2435382735u,1536345199u), uvec4(1856515414u,1658852928u,2284369144u,1876716180u),
    uvec4(2275796104u,1944040486u,2741285927u,1121557426u), uvec4(2791754706u,2162400616u,2246300514u,1574552614u),
    uvec4(2586139404u,1654797278u,2040898205u,1957731016u), uvec4(2330006078u,2391703991u,2074159572u,2773959953u),
    uvec4(2342873457u,1427895360u,2287974662u,2748971992u), uvec4(2346750117u,2149581824u,2691505977u,1432249741u),
    uvec4(2394052333u,2296404984u,2049996425u,2971319362u), uvec4(2339073582u,1189078083u,2242473416u,1970003248u),
    uvec4(2502401369u,1733409459u,2389032206u,2049510576u), uvec4(2640512154u,1366094569u,2221114433u,2288741690u),
    uvec4(2342308830u,2044480215u,2791508868u,2178691550u), uvec4(2548079387u,1322674915u,2514533039u,2901472354u),
    uvec4(2094881387u,2052967612u,1972945416u,3267937070u), uvec4(1570466221u,2166760562u,1608454478u,1865104927u),
    uvec4(1424064758u,2308217864u,2380101797u,2149581824u), uvec4(2649691896u,1931758791u,2234625661u,1940024401u),
    uvec4(2267987483u,2149196743u,2431305154u,2649349417u), uvec4(2376674657u,618468668u,2351090956u,2018661532u),
    uvec4(2422457506u,2056811226u,2653121596u,2274827627u), uvec4(2464357336u,1394297885u,2485089146u,2334590023u),
    uvec4(2233801506u,2963254396u,2451237555u,2691198481u), uvec4(2334241360u,1062794535u,2161824255u,3038819579u),
    uvec4(2006493591u,1943862727u,1360609619u,1829891152u), uvec4(1159741705u,1298023710u,1134299280u,2888943203u),
    uvec4(2279225509u,2149581824u,1785237159u,1516490065u), uvec4(1869110863u,2808924806u,1965563352u,3151740007u),
    uvec4(2011219345u,2597203065u,1709376791u,2615610917u), uvec4(1524704458u,1662151731u,1659112535u,2728087420u),
    uvec4(1725850624u,1003805702u,1541542797u,2384683846u), uvec4(1936087869u,1767877649u,1944416993u,2891441547u),
    uvec4(1709099644u,2820635557u,1629784592u,3563140188u), uvec4(1537167797u,1881357279u,1633599822u,1633936477u),
    uvec4(1625600241u,2195307012u,1252282520u,2955418643u), uvec4(2044612685u,1138129797u,2098718885u,2149581824u),
    uvec4(1419994845u,1688243369u,1046826612u,2133080917u), uvec4(1486882319u,1524712114u,1197835697u,2401238010u),
    uvec4(1080419670u,3714312788u,925160693u,2828391280u), uvec4(933598349u,2283295089u,1214202921u,2170825384u),
    uvec4(1067787220u,1784734524u,1273459566u,2758048812u), uvec4(958501641u,2372488620u,1445302945u,2795832121u),
    uvec4(879090242u,2741044007u,1206278632u,3161040334u), uvec4(1315512700u,2115943460u,1911109951u,2773619744u),
    uvec4(2238245077u,3160521542u,2677967045u,2644478586u), uvec4(1947682981u,2149581824u,1319046988u,1768543400u),
    uvec4(1138970359u,2133449744u,1625816729u,2371892228u), uvec4(916653615u,2127977501u,1223013838u,2958891822u),
    uvec4(870706537u,2976126021u,958702855u,2686731098u), uvec4(1054856350u,2485964124u,950299711u,1725906210u),
    uvec4(1260940259u,1696168832u,1088279422u,2435021631u), uvec4(1218906910u,1410259841u,1289763511u,1712860496u),
    uvec4(1336314459u,1499182192u,1529278964u,2102315943u), uvec4(2238067117u,980822854u,2082873648u,3211330865u),
    uvec4(2707292417u,1362031831u,1914212517u,2149581824u), uvec4(1314490248u,1617378707u,1423830826u,1369768956u),
    uvec4(1218236095u,1504119864u,1835095652u,942185744u), uvec4(1495401992u,1994879902u,1486818712u,3085149381u),
    uvec4(1314710847u,2040939006u,1822559443u,1758809136u), uvec4(1524475015u,1708955015u,1394564130u,2149960336u),
    uvec4(1746756528u,1544813516u,1373553501u,1746738048u), uvec4(1503398631u,1156291796u,1642160795u,2079445524u),
    uvec4(1554016798u,2379551659u,2229113315u,2279883911u), uvec4(1407070553u,2771680274u,1574721851u,1517147154u),
    uvec4(2019248293u,2149581824u,2308253610u,1264196492u), uvec4(1989551926u,703425145u,2149111529u,2741065046u),
    uvec4(2228979311u,2925874627u,2119869985u,1852294165u), uvec4(2052787630u,2221814538u,1964668234u,2896757664u),
    uvec4(2207700196u,1721785640u,2279382146u,1922899487u), uvec4(2262529056u,2359049466u,2526694321u,1075544955u),
    uvec4(1977228122u,1659402918u,2169780989u,1274506219u), uvec4(2061005458u,2087412444u,1758886450u,841661179u),
    uvec4(1930717642u,2129128487u,1796573528u,2314040406u), uvec4(1578316014u,2095057514u,2199820453u,2149581824u),
    uvec4(2635593527u,1805808709u,2492884699u,2284578052u), uvec4(2463938166u,1814033755u,3008996882u,3304428265u),
    uvec4(2471855559u,3529077891u,2589168983u,1029126883u), uvec4(2593355010u,2736839856u,2568256664u,1297960357u),
    uvec4(2883206208u,2489091408u,2480337860u,2523224634u), uvec4(3008834419u,1154800138u,2572770052u,2543990106u),
    uvec4(2937594533u,1054962538u,2425539147u,2381929722u), uvec4(2543047159u,2170819403u,2320374159u,2591409250u),
    uvec4(2706831674u,1868544704u,2576574679u,2018362763u), uvec4(2351001765u,2149581824u,2438489817u,1517112120u),
    uvec4(2191150712u,2359645432u,1994081820u,2241469146u), uvec4(2408938948u,1524306932u,2383863133u,1691214502u),
    uvec4(2409139437u,2717551517u,2388061315u,2673933018u), uvec4(2707096612u,1134185315u,2824645580u,2765556791u),
    uvec4(2732145515u,2212920722u,2887588605u,2009877706u), uvec4(2782153394u,2602101954u,2631502414u,2190642521u),
    uvec4(2866063845u,2917383511u,2647818634u,3181325437u), uvec4(2639040807u,1700875385u,2811275462u,937689736u),
    uvec4(2912540840u,2438767159u,2380454053u,2149581824u), uvec4(1943279235u,1452747737u,1754598970u,2564751734u),
    uvec4(1834200516u,1537186853u,2358510965u,2846090158u), uvec4(2450681084u,2733390585u,2417124507u,1721756510u),
    uvec4(2211580981u,1516053557u,2241260500u,1968669691u), uvec4(2434270074u,2087044379u,2509495040u,1945590233u),
    uvec4(2568035009u,1838736468u,2488840777u,2043408565u), uvec4(2379340281u,698391931u,2241229203u,697195225u),
    uvec4(2060572971u,904033467u,2362683585u,2559937442u), uvec4(2295496803u,3428518699u,2015510616u,1641242954u),
    uvec4(2271369381u,2149581824u,1556926086u,2182437245u), uvec4(1489741354u,2955369148u,1385121220u,1645902799u),
    uvec4(1389196635u,1923816461u,1623934207u,2172901982u), uvec4(1464736915u,2400898366u,1267674170u,2423338162u),
    uvec4(1322683358u,2502816640u,1591178102u,1847524414u), uvec4(1444647701u,1605133545u,1670763189u,3018134049u),
    uvec4(1776013896u,1779824067u,1582561766u,2270565151u), uvec4(1590978954u,1291116070u,1448714535u,1666183998u),
    uvec4(1255424198u,2107529775u,1523493001u,2065315382u), uvec4(1922682921u,2299300886u,2090870949u,2149581824u),
    uvec4(1543808747u,2761759416u,1325825690u,1978041495u), uvec4(982228544u,2253941443u,1221369290u,2433890700u),
    uvec4(1426908548u,732358047u,1297059083u,2929284248u), uvec4(1246743735u,1319111393u,1297087558u,2074062415u),
    uvec4(1305762791u,2049168221u,1280744314u,1477792484u), uvec4(1293384466u,2304818416u,1398487736u,1488257793u),
    uvec4(1066955337u,2467877964u,907512299u,921812172u), uvec4(823468412u,800722499u,1259845933u,1213807369u),
    uvec4(923857076u,1466586014u,1783722110u,1044890713u), uvec4(1943861413u,2149581824u,1644824400u,2254195191u),
    uvec4(1841999591u,1299272577u,1615851150u,2350904269u), uvec4(1674470938u,2971562901u,1804455354u,2786728925u),
    uvec4(1636861260u,1528663375u,1838185720u,1906295419u), uvec4(1695777949u,1759732849u,1276376118u,1994142856u),
    uvec4(1595145156u,1504306074u,1242788723u,1667908482u), uvec4(1242919687u,867306433u,1159203503u,882199704u),
    uvec4(1423565384u,1986659448u,991607277u,3566730400u), uvec4(1071319431u,2510210465u,831914285u,2556560499u),
    uvec4(1263780056u,1316654226u,1914294437u,2149581824u), uvec4(2299514726u,3206812835u,1897015088u,2480685786u),
    uvec4(1851135668u,2770176947u,2219855454u,895288596u), uvec4(2412942843u,1507945480u,1679289785u,2401434933u),
    uvec4(1901671764u,1487160268u,1771652322u,2254986195u), uvec4(1604127888u,1745707956u,2077959203u,1844070170u),
    uvec4(1495096267u,1679133489u,1943616368u,2405209429u), uvec4(1855808243u,2669497097u,1637571228u,2225812257u),
    uvec4(1511631406u,1490891428u,1662886354u,2275646140u), uvec4(1327112540u,2011820657u,1641986304u,2740237206u),
    uvec4(2023209125u,2149581824u,2342086563u,2447586335u), uvec4(2270957338u,2695312273u,2702915294u,2003197037u),
    uvec4(2652468823u,2866352982u,2438786564u,1541041473u), uvec4(2187423128u,2598535937u,2342620484u,2112083191u),
    uvec4(2355201236u,1830255557u,2153823350u,1722310048u), uvec4(2283969544u,1384893734u,2275333033u,2836562706u),
    uvec4(2321552199u,1771498664u,2330047218u,1957786802u), uvec4(2711435906u,3185159544u,2337843773u,1654715395u),
    uvec4(2190836189u,2057840103u,2220474732u,2194345435u), uvec4(2279559472u,2229272459u,2207735973u,2149581824u),
    uvec4(2552282919u,2586618952u,2757574361u,2874940561u), uvec4(3193888387u,2762945643u,3378157073u,1876611971u),
    uvec4(3084996031u,2745707183u,2896270689u,1691050914u), uvec4(2691007736u,2359313393u,2632350868u,2430196694u),
    uvec4(2602910766u,1957004410u,3169149919u,1852203993u), uvec4(2510682981u,2124590222u,2858640156u,1742211813u),
    uvec4(2833826474u,2308537646u,2846044736u,2114535896u), uvec4(3046720069u,1205208538u,2866041308u,2505671585u),
    uvec4(2782310765u,2631256831u,2752827686u,1927207986u), uvec4(2354634917u,2149581824u,2895875820u,1864039469u),
    uvec4(3009425010u,1134613494u,2850020893u,2648867840u), uvec4(3294549418u,3013610534u,2942557523u,1490643914u),
    uvec4(2942686444u,1696254933u,3051693190u,2066510458u), uvec4(2946999336u,2057913253u,2733089727u,1775938422u),
    uvec4(2989114197u,1015583912u,2724825849u,1483233903u), uvec4(2821141142u,2803028989u,3265555008u,2908088996u),
    uvec4(3915409935u,1964608417u,3809991146u,1273537501u), uvec4(3562078621u,1813825933u,3537389851u,1814168543u),
    uvec4(3117744351u,2670010914u,2375796901u,2149581824u), uvec4(3327913602u,1507738222u,3114245651u,3265410152u),
    uvec4(3072069048u,1611717784u,3055058259u,1130242988u), uvec4(2694634744u,2056827999u,2841666722u,1541731588u),
    uvec4(2850128950u,2292259949u,3047269344u,2984903657u), uvec4(2820494189u,2690784020u,3382833952u,2819224303u),
    uvec4(3038870203u,1974073998u,3030626905u,916239279u), uvec4(3622029840u,1566588496u,3781091750u,2469229412u),
    uvec4(3725894052u,1323826082u,3373457696u,2838097143u), uvec4(3642050760u,2061998876u,2887465071u,2334432414u),
    uvec4(2266962085u,2149581824u,0u,0u)
);

const vec3 kWarmLow = vec3(-0.5, -0.8, -0.8), kWarmSpan = vec3(6.2, 2.2, 1.8);
const float kWarmSpeed = 24.0;
void warm_node(int index, out vec3 position, out vec3 velocity) {
    uvec4 pair = kWarm[index >> 1];
    uvec2 word = (index & 1) != 0 ? pair.zw : pair.xy;
    vec3 scale = 1.0 / vec3(2047.0, 2047.0, 1023.0);
    position = vec3(uvec3(word.x & 2047u, (word.x >> 11) & 2047u, word.x >> 22)) * scale * kWarmSpan + kWarmLow;
    velocity = (vec3(uvec3(word.y & 2047u, (word.y >> 11) & 2047u, word.y >> 22)) * scale - 0.5) * kWarmSpeed;
}

vec3 cloth_node(int row, int column) { return texelFetch(iChannel0, ivec2(column, row), 0).xyz; }

void step_node(int row, int column, out vec3 node, out vec3 velocity, out float t, out float lag) {
    vec4 held = texelFetch(iChannel0, ivec2(column, 19 + row), 0);
    float steps = frame_steps(iTimeDelta);
    node = cloth_node(row, column);
    velocity = held.xyz;
    t = held.w;
    lag = texelFetch(iChannel0, ivec2(0, 38), 0).w;
    vec3 force = vec3(0.0);
    for (int s = 0; s < 8; ++s) {
        ivec2 n = s == 0 ? ivec2(0, -1) : s == 1 ? ivec2(0, 1) : s == 2 ? ivec2(-1, 0) : s == 3 ? ivec2(1, 0)
                : s == 4 ? ivec2(0, -2) : s == 5 ? ivec2(0, 2) : s == 6 ? ivec2(-2, 0) : ivec2(2, 0);
        ivec2 other = ivec2(row, column) + n;
        if (all(greaterThanEqual(other, ivec2(0))) && all(lessThanEqual(other, ivec2(18)))) {
            vec3 d = cloth_node(other.x, other.y) - node;
            float length_ = max(length(d), 1e-6);
            force += d * ((length_ - kRest * (s < 4 ? 1.0 : 2.0)) * kTension * (s < 4 ? 1.0 : 10.0) / length_);
        }
    }
    vec3 push = hash4(vec2(float(row * 19 + column + 32768), float(iFrame))).xyz * 2.0 - 1.0;
    velocity += steps * force + sqrt(steps) * kPush * push;
    node += velocity * (kStep * steps);
    velocity -= velocity * (kDamping * steps);
    t += kStep * steps;
    if (t > kWrap)
        t = 0.0;
    lag += (t - lag) * (1.0 - pow(0.9, steps));
    if (column == 0)
        velocity.x += kPull * steps;
    if (column == 18) {
        node = driven_edge(row, lag);
        velocity = vec3(0.0);
    }
}

void node_after(int row, int column, bool fresh, bool past, out vec3 node, out vec3 velocity, out float t, out float lag) {
    if (fresh) {
        warm_node(row * 19 + column, node, velocity);
        t = kStartClock;
        lag = kStartLag;
        if (past) {
            node = column == 18 ? driven_edge(row, kStartLag - kStep) : node - velocity * kStep;
            t -= kStep;
        }
    } else {
        step_node(row, column, node, velocity, t, lag);
    }
}

uvec2 birth_vertex(vec4 r, float choice, bool fresh) {
    uvec2 vertex = uvec2(r.xy * 127.0);
    float t = kStartClock;
    if (!fresh) {
        t = texelFetch(iChannel0, ivec2(0, 19), 0).w + kStep * frame_steps(iTimeDelta);
        if (t > kWrap)
            t = 0.0;
    }
    float frame_ = floor(t / kStep);
    float slot = floor(frame_ / 300.0), since = frame_ - slot * 300.0;
    vec4 streak = hash4(vec2(slot, 4242.0));
    float start = floor(streak.z * 127.0), step = floor((since - floor(streak.x * 34.0)) * 0.5);
    float length_ = min(floor(80.0 * (2.0 * streak.w - 1.0)) + 100.0, 128.0 - start);
    if (step >= 0.0 && step < length_ && choice < 0.06)
        vertex = uvec2(uint(start + step), uint(floor(streak.y * 127.0)));
    return vertex;
}

void spawn(vec3 p, vec3 before, float steps, vec4 a, vec4 b, vec4 c, bool settled, out vec4 place, out vec4 motion,
           out vec4 orientation) {
    vec3 drift = (p - before) / (max(steps, 1e-6) * kTick);
    float pace = length(drift);
    float rate = max(0.001, 0.0029 * (1.0 + 0.5 * (2.0 * b.z - 1.0)));
    float r1 = sqrt(1.0 - c.x), r2 = sqrt(c.x);
    orientation = vec4(r1 * sin(2.0 * kPi * c.y), r1 * cos(2.0 * kPi * c.y), r2 * sin(2.0 * kPi * c.z), r2 * cos(2.0 * kPi * c.z));
    if (steps < 1e-3 || pace < 1e-4) {
        place = vec4(p + vec3(0.0, 0.0, 2.0), 1.0);
        motion = vec4(0.0, 0.0, 0.0, rate);
        return;
    }
    vec3 axis = drift / pace * (b.x < 0.17 ? -1.0 : 1.0);
    vec3 s1 = vec3(0.0, axis.z, -axis.y), s2 = vec3(-axis.z, 0.0, axis.x), s3 = vec3(axis.y, -axis.x, 0.0);
    float l1 = dot(s1, s1), l2 = dot(s2, s2), l3 = dot(s3, s3);
    vec3 side = normalize(l1 >= l2 && l1 >= l3 ? s1 : l2 >= l3 ? s2 : s3), third = cross(axis, side);
    float tilt = a.z * radians(52.0), around = a.w * 2.0 * kPi;
    vec3 direction = axis * cos(tilt) + (side * cos(around) + third * sin(around)) * sin(tilt);
    float speed = max(0.15, sqrt(pace * 0.19 * (1.0 + 0.28 * (2.0 * b.y - 1.0))));
    vec3 velocity = vec3(direction.xy * speed, 0.0);
    float age = settled ? b.w : 0.0;
    place = vec4(p + vec3(0.0, 0.0, 2.0) + velocity * (kTick * age / rate), age);
    motion = vec4(velocity, rate);
}

bool flake_moves(float id, inout vec4 place, inout vec4 motion, inout vec4 orientation) {
    float steps = frame_steps(iTimeDelta);
    vec3 kick = hash4(vec2(id, float(iFrame))).xyz * 2.0 - 1.0;
    vec4 r = hash4(vec2(id + 40960.0, 7.0));
    vec2 radius = sqrt(-2.0 * log(max(r.xz, 1e-7)));
    vec3 drift = vec3(radius.x * cos(2.0 * kPi * r.y), radius.x * sin(2.0 * kPi * r.y), radius.y * cos(2.0 * kPi * r.w)) * 0.00052;
    motion.xyz += kTick * (sqrt(steps) * kKick * kick + steps * (vec3(0.0, kGravity, 0.0) - kDrag * motion.xyz)) + steps * drift;
    place.xyz += steps * kTick * motion.xyz;
    place.w += steps * motion.w;
    vec3 spin = vec3(sin(0.74 * kPi * place.w), cos(0.34 * kPi * place.w), cos(0.62 * kPi * place.w));
    float angle = length(spin) * kSpin * steps;
    orientation = normalize(quaternion_product(vec4(normalize(spin) * sin(0.5 * angle), cos(0.5 * angle)), orientation));
    return place.w > 0.99999 || any(lessThan(place.xyz, kBoundsLow)) || any(greaterThan(place.xyz, kBoundsHigh));
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    ivec2 texel = ivec2(fragCoord);
    fragColor = vec4(0.0);
    if (texel.x >= 64 || texel.y >= kFlakeRow + 96)
        return;
    bool fresh = iFrame == 0 || texelFetch(iChannel0, ivec2(0, 0), 0).w == 0.0, flake = texel.y >= kFlakeRow;
    int block = flake ? (texel.y - kFlakeRow) >> 5 : texel.y / 19;
    if (texel.y == kMoodRow) {
        if (texel.x < 6)
            fragColor = mood_texel(mood(iDate), texel.x, iDate);
        return;
    }
    if (!flake && texel.x >= 19)
        return;
    if (!flake && block == 3 && !fresh) {
        fragColor = vec4(texelFetch(iChannel0, ivec2(texel.x, texel.y - 19), 0).xyz, frame_steps(iTimeDelta));
        return;
    }
    ivec2 slot = ivec2(texel.x, (texel.y - kFlakeRow) & 31);
    float id = float(slot.y * 64 + slot.x);
    vec4 place = vec4(0.0), motion = vec4(0.0), orientation = vec4(0.0), a = vec4(0.0), b = vec4(0.0), c = vec4(0.0);
    bool settled = false, born = false;
    vec2 uv = vec2(0.0);
    ivec2 origin = ivec2(texel.x, texel.y - block * 19);
    vec4 bu = vec4(1.0, 0.0, 0.0, 0.0), bv = bu;
    int count = 1;
    bool control = block >= 2;
    if (flake) {
        place = texelFetch(iChannel0, slot + ivec2(0, kFlakeRow), 0);
        motion = texelFetch(iChannel0, slot + ivec2(0, kFlakeRow + 32), 0);
        orientation = texelFetch(iChannel0, slot + ivec2(0, kFlakeRow + 64), 0);
        if (fresh)
            place = motion = orientation = vec4(0.0);
        settled = motion.w == 0.0;
        born = settled;
        if (!settled)
            born = flake_moves(id, place, motion, orientation);
        count = 0;
        if (born) {
            a = hash4(vec2(id + 8192.0, float(iFrame)));
            b = hash4(vec2(id + 16384.0, float(iFrame)));
            c = hash4(vec2(id + 24576.0, float(iFrame)));
            uvec2 vertex = birth_vertex(a, c.w, fresh);
            uv = vec2(vertex >> 3u) + vec2(vertex & 7u) * (16.0 / 127.0);
            origin = min(ivec2(uv), 15);
            bu = bspline(uv.x - float(origin.x));
            bv = bspline(uv.y - float(origin.y));
            count = fresh ? 32 : 16;
            control = true;
        }
    }
    Mood m = mood(iDate);
    vec3 node = vec3(0.0), velocity = vec3(0.0), now = vec3(0.0), before = vec3(0.0), row_ = vec3(0.0);
    float t = 0.0, lag = 0.0;
    for (int i = 0; i < count; ++i) {
        bool past = flake ? i >= 16 : block == 3;
        int across = flake ? (i >> 2) & 3 : 0, along = flake ? i & 3 : 0;
        node_after(origin.y + across, origin.x + along, fresh, past, node, velocity, t, lag);
        if (control)
            row_ += bu[along] * control_point(node, t, m);
        if (along == 3 || !flake) {
            if (past)
                before += bv[across] * row_;
            else
                now += bv[across] * row_;
            row_ = vec3(0.0);
        }
    }
    if (!flake) {
        fragColor = block == 0 ? vec4(node, 1.0) : block == 1 ? vec4(velocity, t) : block == 2 ? vec4(now, lag) : vec4(before, 1.0);
        return;
    }
    if (born) {
        vec3 along_, across_;
        if (!fresh)
            surface(iChannel0, uv, 38, before, along_, across_);
        spawn(now, before, fresh ? 1.0 : frame_steps(iTimeDelta), a, b, c, settled, place, motion, orientation);
    }
    fragColor = block == 0 ? place : block == 1 ? motion : orientation;
}
)GLSL";

const char *kBufferBGlsl = R"GLSL(
vec4 ribbon_vertex(ivec2 grid) {
    vec2 uv = vec2(grid >> 3) + vec2(grid & 7) * (16.0 / 127.0);
    vec3 p, along, across;
    surface(iChannel0, uv, 38, p, along, across);
    vec4 clip = clip_of(p);
    vec3 scale = vec3(kFocalX, kFocalY, -1.0002);
    vec3 normal = cross(across * scale, along * scale);
    float distance_ = length(clip.xyz);
    float facing = abs(dot(clip.xyz, normal)) / distance_;
    Mood m = stored_mood(iChannel0);
    float k = facing / distance_ * m.density;
    float cosine = facing / max(length(normal), 1e-12);
    vec3 pixel = to_pixel(p, iResolution.xy);
    return vec4(pixel.xy, k, cosine * k);
}
vec4 flake_item(int id, int item) {
    ivec2 slot = ivec2(id & 63, id >> 6);
    vec4 place = texelFetch(iChannel0, slot + ivec2(0, kFlakeRow), 0);
    vec4 motion = texelFetch(iChannel0, slot + ivec2(0, kFlakeRow + 32), 0);
    vec4 q = normalize(texelFetch(iChannel0, slot + ivec2(0, kFlakeRow + 64), 0));
    vec3 p = place.xyz, toward = kEye - p;
    float d = length(toward);
    vec3 eye = toward / d;
    float near_ = clamp((d - kFocus.y) / (kFocus.x - kFocus.y), 0.0, 1.0), far_ = clamp((d - kFocus.z) / (kFocus.w - kFocus.z), 0.0, 1.0);
    float near_blur = pow(near_, 2.5), far_blur = pow(far_, 1.8);
    Mood m = stored_mood(iChannel0);
    float size = mix(mix(m.flake, 0.077, near_blur), 0.87, far_blur);
    float angle = 2.0 * atan(size / d) / 0.925;
    float facing_camera = clamp((d - kFocus.z + 0.4) / 0.2, 0.0, 1.0);
    vec4 turned = normalize(mix(q, vec4(0.0, 0.0, 0.0, 1.0), clamp(angle * 13.2 + near_blur * 0.72 + facing_camera, 0.0, 1.0)));
    vec3 face = rotate(q, vec3(0.0, 0.0, 1.0));
    float age = place.w;
    vec3 edge = clamp(5.0 * min(p - kBoundsLow, kBoundsHigh - p), 0.0, 1.0);
    vec3 fade = edge * edge * (3.0 - 2.0 * edge);
    float shell = 1.0 + clamp((d - kFocus.z + 0.2) / 0.2, 0.0, 1.0) - clamp((d - kFocus.z + 0.6) / 0.2, 0.0, 1.0);
    float common_ = min(age, 0.02) * 50.0 * (1.0 - max(age - 0.94, 0.0) / 0.06) * shell
                  * (1.0 - clamp(far_ * angle * 13.9, 0.0, 1.0)) * (1.0 - clamp(near_ * angle * 6.24, 0.0, 1.0)) * fade.x * fade.y * fade.z;
    float sprite_alpha = (1.0 - pow(clamp(1.0 - abs(dot(eye, rotate(turned, vec3(0.0, 0.0, 1.0)))), 0.0, 1.0), 4.0 / 3.0)) * common_;
    float halo_alpha = (1.0 - pow(clamp(1.0 - abs(eye.z), 0.0, 1.0), 4.0 / 3.0)) * common_;
    float highlight = pow(abs(dot(face, normalize(normalize(kLamp - p) + eye))), 35.0);
    float side = size * kFocalY * output_scale(iResolution.xy).y * 0.5 * iResolution.y / max(d, 0.1);
    float grow = max(2.0 / max(side, 1e-4), 1.0);
    float sprite_size = size * grow, sprite_gain = sprite_alpha / (grow * grow) * GLITTER;
    float halo_size = size * 5.4 * highlight;
    vec3 halo = halo_alpha * (1.0 - exp(-0.039 * highlight * 75.0 * film_tint(face))) * 0.16 * GLITTER;
    bool alive = motion.w != 0.0;
    bool sprite_on = alive && sprite_gain > 0.1 / 255.0, halo_on = alive && max(halo.r, max(halo.g, halo.b)) > 0.1 / 255.0;
    if (item == 1) return vec4(p, sprite_size);
    if (item == 2) return turned;
    if (item == 3) return vec4(face, sprite_on ? sprite_gain : 0.0);
    if (item == 4) return vec4(halo, halo_on ? halo_size : 0.0);
    if (item == 5) return vec4(clamp(near_blur + far_blur, 0.0, 1.0), mix(0.85, 3.8, near_blur), 0.0, 0.0);
    vec4 rect = vec4(1e9, 1e9, -1e9, -1e9);
    vec3 x_axis = rotate(turned, vec3(1.0, 0.0, 0.0)), y_axis = rotate(turned, vec3(0.0, 1.0, 0.0));
    for (int corner = 0; corner < 8; ++corner) {
        vec2 c = vec2(corner & 1, (corner >> 1) & 1) - 0.5;
        bool halo_corner = corner >= 4;
        if (halo_corner ? !halo_on : !sprite_on) continue;
        vec3 point = halo_corner ? p + halo_size * vec3(c, 0.0) : p + sprite_size * (c.x * x_axis + c.y * y_axis);
        vec3 pixel = to_pixel(point - kEye, iResolution.xy);
        if (pixel.z < 0.1) return vec4(1e9, 1e9, -1e9, -1e9);
        rect = vec4(min(rect.xy, pixel.xy), max(rect.zw, pixel.xy));
    }
    return rect;
}
void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    ivec2 texel = ivec2(fragCoord);
    fragColor = vec4(0.0);
    if (texel.x < 128 && texel.y < 128) fragColor = ribbon_vertex(texel);
    else if (texel.x >= kFlakeX && texel.x < kFlakeX + 64 && texel.y < 192)
        fragColor = flake_item((texel.x - kFlakeX) + 64 * (texel.y & 31), texel.y >> 5);
}
)GLSL";

const char *kBufferCGlsl = R"GLSL(
vec4 ribbon_vertex(int along, int line) { return texelFetch(iChannel0, ivec2(along, line), 0); }
vec4 crossing(int line, float x, int n) {
    int found = 0;
    vec4 a = ribbon_vertex(0, line);
    for (int i = 0; i < 127; ++i) {
        vec4 b = ribbon_vertex(i + 1, line);
        if ((a.x <= x) != (b.x <= x)) {
            if (found == n) {
                float t = (x - a.x) / (b.x - a.x);
                vec4 c = mix(a, b, t);
                return vec4(c.y, c.z, c.w, float(i) + t);
            }
            ++found;
        }
        a = b;
    }
    return vec4(-1e9, 0.0, 0.0, -1.0);
}
vec4 group_bounds(int g, float x) {
    vec2 bounds = vec2(1e9, -1e9);
    for (int line = 16 * g; line <= min(16 * g + 16, 127); ++line) {
        vec4 a = ribbon_vertex(0, line);
        for (int i = 0; i < 127; ++i) {
            vec4 b = ribbon_vertex(i + 1, line);
            if ((a.x <= x) != (b.x <= x)) {
                float y = mix(a.y, b.y, (x - a.x) / (b.x - a.x));
                bounds = vec2(min(bounds.x, y), max(bounds.y, y));
            }
            a = b;
        }
    }
    return vec4(bounds, 0.0, 0.0);
}
vec4 tile_flakes(ivec2 tile, int k, int size) {
    vec4 ids = vec4(-1.0);
    vec4 box = vec4(vec2(tile * size), vec2(tile * size + size));
    int found = 0;
    for (int id = 0; id < 2048; ++id) {
        vec4 rect = texelFetch(iChannel0, flake_texel(id, 0), 0);
        if (rect.x <= box.z && rect.z >= box.x && rect.y <= box.w && rect.w >= box.y) {
            int n = found - 4 * k;
            if (n >= 0) ids[n] = float(id);
            if (++found >= 4 * k + 4) break;
        }
    }
    return ids;
}
void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    ivec2 texel = ivec2(fragCoord);
    int slots = crossing_slots(iResolution.xy), bins = bin_row(iResolution.xy);
    int size = tile_size(iResolution.xy);
    ivec2 tiles = (ivec2(iResolution.xy) + size - 1) / size;
    fragColor = vec4(0.0);
    if (texel.y < 128 * slots)
        fragColor = crossing(texel.y / slots, fragCoord.x, texel.y % slots);
    else if (texel.y < bins)
        fragColor = group_bounds(texel.y - 128 * slots, fragCoord.x);
    else if (texel.y < bins + tiles.y && texel.x < tiles.x * kBinTexels)
        fragColor = tile_flakes(ivec2(texel.x / kBinTexels, texel.y - bins), texel.x % kBinTexels, size);
}
)GLSL";

const char *kBufferDGlsl = R"GLSL(
vec4 crossing(int line, int slot, int slots, int column) { return texelFetch(iChannel0, ivec2(column, line * slots + slot), 0); }
float strip_light(vec4 a, vec4 b, float y, float strip, Mood m) {
    if (y < min(a.x, b.x) || y >= max(a.x, b.x)) return 0.0;
    float t = (y - a.x) / (b.x - a.x);
    vec4 c = mix(a, b, t);
    return rim(c.w) * rim(strip + t) * (m.brightness * c.y * line_level(c.y) + m.sheen * c.y * sheen_level(c.z));
}
float ribbon_light(vec2 fragCoord, Mood m) {
    if (WAVES <= 0.0) return 0.0;
    int column = int(fragCoord.x), slots = crossing_slots(iResolution.xy);
    float y = iResolution.y - fragCoord.y;
    float light = 0.0;
    for (int g = 0; g < 8; ++g) {
        vec2 bounds = texelFetch(iChannel0, ivec2(column, 128 * slots + g), 0).xy;
        if (y < bounds.x || y > bounds.y) continue;
        for (int strip = 16 * g; strip < min(16 * g + 16, 127); ++strip) {
            vec4 a0 = crossing(strip, 0, slots, column), b0 = crossing(strip + 1, 0, slots, column);
            vec4 a1 = vec4(0.0, 0.0, 0.0, -1.0), b1 = a1;
            if (slots == 2) {
                a1 = crossing(strip, 1, slots, column);
                b1 = crossing(strip + 1, 1, slots, column);
            }
            int na = int(a0.w >= 0.0) + int(a1.w >= 0.0), nb = int(b0.w >= 0.0) + int(b1.w >= 0.0);
            float s = float(strip);
            if (na == nb) {
                if (na >= 1 && abs(a0.w - b0.w) < 16.0) light += strip_light(a0, b0, y, s, m);
                if (na == 2 && abs(a1.w - b1.w) < 16.0) light += strip_light(a1, b1, y, s, m);
            } else if (na == 1 && nb == 2) {
                vec4 b = abs(a0.w - b0.w) <= abs(a0.w - b1.w) ? b0 : b1;
                if (abs(a0.w - b.w) < 16.0) light += strip_light(a0, b, y, s, m);
            } else if (na == 2 && nb == 1) {
                vec4 a = abs(a0.w - b0.w) <= abs(a1.w - b0.w) ? a0 : a1;
                if (abs(a.w - b0.w) < 16.0) light += strip_light(a, b0, y, s, m);
            }
        }
    }
    return light * mix(0.847, 0.925, fragCoord.x / iResolution.x) * WAVES;
}
vec3 glare(vec2 fragCoord, ivec2 size, Mood m) {
    vec2 uv = vec2(fragCoord.x, float(size.y) - fragCoord.y) / vec2(size);
    vec2 texel = 1.0 / iResolution.xy;
    vec3 base = sky(frame_uv(uv, iResolution.xy), m);
    vec3 sum = vec3(0.0);
    for (int y = -2; y <= 1; ++y)
        for (int x = -2; x <= 1; ++x) {
            vec2 tap = uv + (vec2(x, y) * 2.0 + 1.0) * texel;
            float light = texture(iChannel1, vec2(tap.x, 1.0 - tap.y)).x;
            sum += max(tone(base + light, m) - 1.0, 0.0);
        }
    return sum / 16.0;
}
void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    Mood m = stored_mood(iChannel2);
    ivec2 size = max((ivec2(iResolution.xy) * 25 + 50) / 100, ivec2(1));
    fragColor = vec4(ribbon_light(fragCoord, m), 0.0, 0.0, 0.0);
    if (int(fragCoord.x) < size.x && int(fragCoord.y) < size.y)
        fragColor.yzw = glare(fragCoord, size, m);
}
)GLSL";

const char *kImageGlsl = R"GLSL(
vec3 glow(vec2 uv, ivec2 size) {
    vec2 texel = 1.0 / vec2(size), region = vec2(size) / iResolution.xy;
    vec3 near = vec3(0.0), far = vec3(0.0);
    for (int i = 0; i < 9; ++i) {
        vec2 offset = i == 0 ? vec2(0.0)
                    : i < 5 ? vec2((i & 1) != 0 ? 1.06 : -1.06, (i & 2) != 0 ? 1.06 : -1.06)
                    : vec2(i == 5 ? 4.0 : i == 6 ? -4.0 : 0.0, i == 7 ? 4.0 : i == 8 ? -4.0 : 0.0);
        vec2 tap = clamp(uv + offset * texel, 0.5 * texel, 1.0 - 0.5 * texel);
        vec3 v = texture(iChannel3, vec2(tap.x, 1.0 - tap.y) * region).yzw;
        if (i < 5) near += v; else far += v;
    }
    return near * 0.25 + far * 0.1;
}
vec3 flake(int id, vec3 ray) {
    vec4 place = texelFetch(iChannel1, flake_texel(id, 1), 0);
    vec4 normal = texelFetch(iChannel1, flake_texel(id, 3), 0);
    vec4 halo = texelFetch(iChannel1, flake_texel(id, 4), 0);
    vec3 p = place.xyz, colour = vec3(0.0);
    if (normal.w > 0.0) {
        vec4 turned = texelFetch(iChannel1, flake_texel(id, 2), 0);
        vec3 n = rotate(turned, vec3(0.0, 0.0, 1.0));
        float facing = dot(ray, n);
        if (abs(facing) > 1e-9) {
            vec3 hit = kEye + ray * (dot(p - kEye, n) / facing) - p;
            vec2 uv = vec2(dot(hit, rotate(turned, vec3(1.0, 0.0, 0.0))), dot(hit, rotate(turned, vec3(0.0, 1.0, 0.0)))) / place.w + 0.5;
            if (all(greaterThanEqual(uv, vec2(0.0))) && all(lessThan(uv, vec2(1.0)))) {
                vec2 disc_ = texelFetch(iChannel1, flake_texel(id, 5), 0).xy;
                float r = length(uv * 2.0 - 1.0);
                float width = 0.05 + 0.63 * disc_.x;
                float t = clamp((r - 0.5 + width) / (2.0 * width), 0.0, 1.0);
                float disc = 1.0 - t * t * (3.0 - 2.0 * t);
                float profile = mix(disc, 1.0 - exp(-disc_.y * disc), disc_.x);
                vec3 point = hit + p, face = normalize(normal.xyz), lamp = normalize(kLamp - point);
                float highlight = pow(abs(dot(face, normalize(lamp + normalize(kEye - point)))), 35.0);
                vec3 light = abs(dot(face, lamp)) * 8.0 + highlight * 75.0 * film_tint(face);
                colour += profile * normal.w * (1.0 - exp(-0.039 * light));
            }
        }
    }
    if (halo.w > 0.0) {
        vec2 uv = ((kEye + ray * ((p.z - kEye.z) / ray.z)).xy - p.xy) / halo.w + 0.5;
        if (all(greaterThanEqual(uv, vec2(0.0))) && all(lessThan(uv, vec2(1.0))))
            colour += halo.rgb * exp(-4.4 * min(length(uv * 2.0 - 1.0), 1.0));
    }
    return colour;
}
void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 pixel = vec2(fragCoord.x, iResolution.y - fragCoord.y), uv = pixel / iResolution.xy;
    vec3 colour = vec3(0.0);
    if (WAVES > 0.0) {
        Mood m = stored_mood(iChannel0);
        ivec2 size = max((ivec2(iResolution.xy) * 25 + 50) / 100, ivec2(1));
        vec3 radiance = vec3(texelFetch(iChannel3, ivec2(fragCoord), 0).x);
        colour = clamp(tone(radiance, m), 0.0, 1.0) + glow(uv, size) * GLARE;
    }
    if (GLITTER > 0.0) {
        ivec2 tile = ivec2(pixel) / tile_size(iResolution.xy);
        int bins = bin_row(iResolution.xy);
        vec3 ray = pixel_ray(pixel, iResolution.xy);
        for (int k = 0; k < kBinTexels; ++k) {
            vec4 ids = texelFetch(iChannel2, ivec2(tile.x * kBinTexels + k, bins + tile.y), 0);
            if (ids.x < 0.0) break;
            for (int j = 0; j < 4; ++j)
                if (ids[j] >= 0.0)
                    colour += flake(int(ids[j]), ray);
        }
    }
    fragColor = vec4(colour, 1.0);
}
)GLSL";

const char *kRegularEnding = R"GLSL(
void main() {
    mainImage(_outColor, gl_FragCoord.xy);
}
)GLSL";

// Flip Y for the final Image pass so row 0 of the output texture corresponds
// to the top of the screen when sampled by Hyprland's renderTexture.
const char *kImageEnding = R"GLSL(
void main() {
    mainImage(_outColor, vec2(gl_FragCoord.x, iResolution.y - gl_FragCoord.y));
}
)GLSL";

// ---------------------------------------------------------------------------
// Palette generation
// ---------------------------------------------------------------------------

struct Vec3 {
    float r, g, b;
};

struct Palette {
    Vec3 top;
    Vec3 bottom;
    Vec3 glow;
    float hour; // 0..24
};

Vec3 hsv_to_rgb(float h, float s, float v) {
    TRACY_ZONE;
    h = h - std::floor(h);
    float h6 = h * 6.0f;
    float r = std::clamp(std::fabs(h6 - 3.0f) - 1.0f, 0.0f, 1.0f);
    float g = std::clamp(2.0f - std::fabs(h6 - 2.0f), 0.0f, 1.0f);
    float b = std::clamp(2.0f - std::fabs(h6 - 4.0f), 0.0f, 1.0f);
    return {
        v * (1.0f + s * (r - 1.0f)),
        v * (1.0f + s * (g - 1.0f)),
        v * (1.0f + s * (b - 1.0f)),
    };
}

Palette generate_random_palette() {
    TRACY_ZONE;
    std::random_device rd;
    auto seed = rd() ^ static_cast<unsigned int>(
        std::chrono::steady_clock::now().time_since_epoch().count());
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> dist01(0.0f, 1.0f);
    auto range = [&](float lo, float hi) { return lo + (hi - lo) * dist01(rng); };

    float h1 = dist01(rng);
    float dh = range(-0.08f, 0.08f);
    float h2 = h1 + dh;

    Palette p;
    //p.top = hsv_to_rgb(h1, range(0.42f, 0.72f), range(0.76f, 0.94f));
    //p.bottom = hsv_to_rgb(h2, range(0.62f, 0.92f), range(0.45f, 0.74f));
    p.top = {0.0, 0.0, 0.0};
    p.bottom = {0.0, 0.0, 0.0};
    p.glow = {0.0, 0.0, 0.0};
    // Full 24-hour cycle so midnight/night, dawn, day, and dusk lighting are all selected
    p.hour = 21.0f;
    //p.hour = range(0.0f, 24.0f);
    return p;
}

// ---------------------------------------------------------------------------
// GL state & programs
// ---------------------------------------------------------------------------

struct Program {
    GLuint id = 0;
    GLint iResolution = -1;
    GLint iTime = -1;
    GLint iTimeDelta = -1;
    GLint iFrame = -1;
    GLint iDate = -1;
    GLint iMouse = -1;
    GLint iChannel[4] = {-1, -1, -1, -1};
    GLint uWaves = -1;
    GLint uGlitter = -1;
    GLint uColorTop = -1;
    GLint uColorBottom = -1;
    GLint uColorGlow = -1;
};

enum PassIdx {
    PASS_A = 0,
    PASS_B = 1,
    PASS_C = 2,
    PASS_D = 3,
    PASS_IMAGE = 4,
    PASS_COUNT = 5
};

struct MonitorBuffers {
    int width = 0;
    int height = 0;
    int c_height = 0;
    GLuint texA[2] = {0, 0};
    GLuint texB = 0;
    GLuint texC = 0;
    GLuint texD[2] = {0, 0};
    int indexA = 0;
    int indexD = 0;
    int sim_frame = 0;
    float sim_time = 0.0f;
    double last_time_sec = -1.0;
    bool needs_clear = true;
};

struct RendererState {
    bool initialized = false;
    bool failed = false;
    bool palette_initialized = false;
    Palette palette = {};
    Program programs[PASS_COUNT];
    GLuint vao = 0;
    GLuint fbo = 0;
    std::unordered_map<int, MonitorBuffers> monitors;
};

RendererState g_state;

double now_seconds() {
    using clock = std::chrono::steady_clock;
    return std::chrono::duration<double>(clock::now().time_since_epoch()).count();
}

GLuint compile_shader(GLenum type, const std::string &src, const char *label) {
    TRACY_ZONE;
    GLuint s = glCreateShader(type);
    const char *cstr = src.c_str();
    glShaderSource(s, 1, &cstr, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048] = {};
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        std::fprintf(stderr, "Mylar silk_waves: shader compile failed (%s): %s\n", label, log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

bool build_program(Program &out, GLuint vs, const char *body, const char *ending, const char *label) {
    TRACY_ZONE;
    std::string fs_src;
    fs_src.reserve(40000);
    fs_src += kFragmentPrelude;
    fs_src += "\n";
    fs_src += kCommonGlsl;
    fs_src += "\n";
    fs_src += body;
    fs_src += "\n";
    fs_src += ending;

    GLuint fs = compile_shader(GL_FRAGMENT_SHADER, fs_src, label);
    if (!fs)
        return false;

    GLuint p = glCreateProgram();
    glAttachShader(p, vs);
    glAttachShader(p, fs);
    glLinkProgram(p);
    glDeleteShader(fs);

    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048] = {};
        glGetProgramInfoLog(p, sizeof(log), nullptr, log);
        std::fprintf(stderr, "Mylar silk_waves: program link failed (%s): %s\n", label, log);
        glDeleteProgram(p);
        return false;
    }

    out.id = p;
    out.iResolution = glGetUniformLocation(p, "iResolution");
    out.iTime = glGetUniformLocation(p, "iTime");
    out.iTimeDelta = glGetUniformLocation(p, "iTimeDelta");
    out.iFrame = glGetUniformLocation(p, "iFrame");
    out.iDate = glGetUniformLocation(p, "iDate");
    out.iMouse = glGetUniformLocation(p, "iMouse");
    out.iChannel[0] = glGetUniformLocation(p, "iChannel0");
    out.iChannel[1] = glGetUniformLocation(p, "iChannel1");
    out.iChannel[2] = glGetUniformLocation(p, "iChannel2");
    out.iChannel[3] = glGetUniformLocation(p, "iChannel3");
    out.uWaves = glGetUniformLocation(p, "uWaves");
    out.uGlitter = glGetUniformLocation(p, "uGlitter");
    out.uColorTop = glGetUniformLocation(p, "uColorTop");
    out.uColorBottom = glGetUniformLocation(p, "uColorBottom");
    out.uColorGlow = glGetUniformLocation(p, "uColorGlow");
    return true;
}

bool ensure_initialized() {
    TRACY_ZONE;
    if (g_state.initialized)
        return true;
    if (g_state.failed)
        return false;

    GLuint vs = compile_shader(GL_VERTEX_SHADER, kVertexShader, "Vertex");
    if (!vs) {
        g_state.failed = true;
        return false;
    }

    bool ok = build_program(g_state.programs[PASS_A], vs, kBufferAGlsl, kRegularEnding, "BufferA")
           && build_program(g_state.programs[PASS_B], vs, kBufferBGlsl, kRegularEnding, "BufferB")
           && build_program(g_state.programs[PASS_C], vs, kBufferCGlsl, kRegularEnding, "BufferC")
           && build_program(g_state.programs[PASS_D], vs, kBufferDGlsl, kRegularEnding, "BufferD")
           && build_program(g_state.programs[PASS_IMAGE], vs, kImageGlsl, kImageEnding, "Image");

    glDeleteShader(vs);

    if (!ok) {
        for (int i = 0; i < PASS_COUNT; ++i) {
            if (g_state.programs[i].id) {
                glDeleteProgram(g_state.programs[i].id);
                g_state.programs[i].id = 0;
            }
        }
        g_state.failed = true;
        return false;
    }

    glGenVertexArrays(1, &g_state.vao);
    glGenFramebuffers(1, &g_state.fbo);
    g_state.initialized = true;
    return true;
}

GLuint create_float_texture(int w, int h, bool linear) {
    TRACY_ZONE;
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, linear ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, linear ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, linear ? GL_RGBA16F : GL_RGBA32F,
                 w, h, 0, GL_RGBA, linear ? GL_HALF_FLOAT : GL_FLOAT, nullptr);
    return tex;
}

bool clear_texture(GLuint tex, int w, int h) {
    TRACY_ZONE;
    glBindFramebuffer(GL_FRAMEBUFFER, g_state.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        std::fprintf(stderr, "Mylar silk_waves: FBO incomplete (0x%x) for %dx%d\n", status, w, h);
        return false;
    }
    glViewport(0, 0, w, h);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    return true;
}

void destroy_monitor_buffers(MonitorBuffers &mb) {
    TRACY_ZONE;
    if (mb.texA[0]) glDeleteTextures(1, &mb.texA[0]);
    if (mb.texA[1]) glDeleteTextures(1, &mb.texA[1]);
    if (mb.texB) glDeleteTextures(1, &mb.texB);
    if (mb.texC) glDeleteTextures(1, &mb.texC);
    if (mb.texD[0]) glDeleteTextures(1, &mb.texD[0]);
    if (mb.texD[1]) glDeleteTextures(1, &mb.texD[1]);
    mb = MonitorBuffers{};
}

bool ensure_monitor_buffers(MonitorBuffers &mb, int w, int h) {
    TRACY_ZONE;
    if (mb.width == w && mb.height == h && mb.texA[0] != 0) {
        if (mb.needs_clear) {
            bool ok = clear_texture(mb.texA[0], 64, 173)
                   && clear_texture(mb.texA[1], 64, 173)
                   && clear_texture(mb.texB, 192, 192)
                   && clear_texture(mb.texC, w, mb.c_height)
                   && clear_texture(mb.texD[0], w, h)
                   && clear_texture(mb.texD[1], w, h);
            mb.indexA = 0;
            mb.indexD = 0;
            mb.sim_frame = 0;
            mb.sim_time = 0.0f;
            mb.last_time_sec = -1.0;
            mb.needs_clear = false;
            return ok;
        }
        return true;
    }

    GLint max_tex = 0;
    GLint max_vp[2] = {0, 0};
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &max_tex);
    glGetIntegerv(GL_MAX_VIEWPORT_DIMS, max_vp);
    if (w <= 0 || h <= 0 || w > max_tex || h > max_tex || w > max_vp[0] || h > max_vp[1]) {
        std::fprintf(stderr, "Mylar silk_waves: resolution %dx%d exceeds GL limits (%d, %dx%d)\n",
                     w, h, max_tex, max_vp[0], max_vp[1]);
        return false;
    }

    destroy_monitor_buffers(mb);

    int tile_sz = std::max(12, static_cast<int>(std::floor(static_cast<double>(h) / 34.0 + 0.5)));
    int c_height = 128 * (h >= 300 ? 2 : 1) + 8 + (h + tile_sz - 1) / tile_sz;

    mb.width = w;
    mb.height = h;
    mb.c_height = c_height;
    mb.texA[0] = create_float_texture(64, 173, false);
    mb.texA[1] = create_float_texture(64, 173, false);
    mb.texB = create_float_texture(192, 192, false);
    mb.texC = create_float_texture(w, c_height, false);
    mb.texD[0] = create_float_texture(w, h, true);
    mb.texD[1] = create_float_texture(w, h, true);

    bool ok = clear_texture(mb.texA[0], 64, 173)
           && clear_texture(mb.texA[1], 64, 173)
           && clear_texture(mb.texB, 192, 192)
           && clear_texture(mb.texC, w, c_height)
           && clear_texture(mb.texD[0], w, h)
           && clear_texture(mb.texD[1], w, h);
    if (!ok) {
        destroy_monitor_buffers(mb);
        return false;
    }

    mb.indexA = 0;
    mb.indexD = 0;
    mb.sim_frame = 0;
    mb.sim_time = 0.0f;
    mb.last_time_sec = -1.0;
    mb.needs_clear = false;
    return true;
}

void run_pass(const Program &pr, GLuint dest_tex, int target_w, int target_h,
              int res_w, int res_h, float sim_time, float dt, int sim_frame,
              const float date[4], const Palette &pal,
              float waves, float glitter,
              const GLuint sources[4]) {
    TRACY_ZONE;
    glUseProgram(pr.id);
    glBindFramebuffer(GL_FRAMEBUFFER, g_state.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, dest_tex, 0);
    glViewport(0, 0, target_w, target_h);

    if (pr.iResolution >= 0) glUniform3f(pr.iResolution, static_cast<float>(res_w), static_cast<float>(res_h), 1.0f);
    if (pr.iTime >= 0) glUniform1f(pr.iTime, sim_time);
    if (pr.iTimeDelta >= 0) glUniform1f(pr.iTimeDelta, dt);
    if (pr.iFrame >= 0) glUniform1i(pr.iFrame, sim_frame);
    if (pr.iDate >= 0) glUniform4fv(pr.iDate, 1, date);
    if (pr.iMouse >= 0) glUniform4f(pr.iMouse, 0.0f, 0.0f, 0.0f, 0.0f);
    if (pr.uWaves >= 0) glUniform1f(pr.uWaves, waves);
    if (pr.uGlitter >= 0) glUniform1f(pr.uGlitter, glitter);
    if (pr.uColorTop >= 0) glUniform3f(pr.uColorTop, pal.top.r, pal.top.g, pal.top.b);
    if (pr.uColorBottom >= 0) glUniform3f(pr.uColorBottom, pal.bottom.r, pal.bottom.g, pal.bottom.b);
    if (pr.uColorGlow >= 0) glUniform3f(pr.uColorGlow, pal.glow.r, pal.glow.g, pal.glow.b);

    for (int i = 0; i < 4; ++i) {
        glActiveTexture(GL_TEXTURE0 + i);
        glBindTexture(GL_TEXTURE_2D, sources[i]);
        if (pr.iChannel[i] >= 0)
            glUniform1i(pr.iChannel[i], i);
    }

    glDrawArrays(GL_TRIANGLES, 0, 3);
}

struct SavedGLState {
    GLint draw_fbo = 0;
    GLint read_fbo = 0;
    GLint viewport[4] = {};
    GLint program = 0;
    GLint vao = 0;
    GLint active_tex = 0;
    GLint tex2d[4] = {};
    GLfloat clear_color[4] = {};
    GLboolean scissor_enabled = GL_FALSE;
    GLboolean blend_enabled = GL_FALSE;
    GLboolean depth_enabled = GL_FALSE;
    GLboolean cull_enabled = GL_FALSE;

    void save() {
    TRACY_ZONE;
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw_fbo);
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read_fbo);
        glGetIntegerv(GL_VIEWPORT, viewport);
        glGetIntegerv(GL_CURRENT_PROGRAM, &program);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
        glGetIntegerv(GL_ACTIVE_TEXTURE, &active_tex);
        for (int i = 0; i < 4; ++i) {
            glActiveTexture(GL_TEXTURE0 + i);
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex2d[i]);
        }
        glGetFloatv(GL_COLOR_CLEAR_VALUE, clear_color);
        scissor_enabled = glIsEnabled(GL_SCISSOR_TEST);
        blend_enabled = glIsEnabled(GL_BLEND);
        depth_enabled = glIsEnabled(GL_DEPTH_TEST);
        cull_enabled = glIsEnabled(GL_CULL_FACE);
    }

    void restore() const {
    TRACY_ZONE;
        for (int i = 0; i < 4; ++i) {
            glActiveTexture(GL_TEXTURE0 + i);
            glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(tex2d[i]));
        }
        glActiveTexture(static_cast<GLenum>(active_tex));
        glBindVertexArray(static_cast<GLuint>(vao));
        glUseProgram(static_cast<GLuint>(program));
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(draw_fbo));
        glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(read_fbo));
        glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
        glClearColor(clear_color[0], clear_color[1], clear_color[2], clear_color[3]);
        if (scissor_enabled) glEnable(GL_SCISSOR_TEST); else glDisable(GL_SCISSOR_TEST);
        if (blend_enabled) glEnable(GL_BLEND); else glDisable(GL_BLEND);
        if (depth_enabled) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
        if (cull_enabled) glEnable(GL_CULL_FACE); else glDisable(GL_CULL_FACE);
    }
};

} // namespace

void reset() {
    TRACY_ZONE;
    g_state.palette = generate_random_palette();
    g_state.palette_initialized = true;
    for (auto &[id, mb] : g_state.monitors)
        mb.needs_clear = true;
}

bool render_to_texture(int monitor_id, GLuint output_tex, int width, int height,
                       float glitter_amount, bool show_wave_spline) {
    TRACY_ZONE;
    if (!output_tex || width <= 0 || height <= 0)
        return false;

    if (!g_state.palette_initialized) {
        g_state.palette = generate_random_palette();
        g_state.palette_initialized = true;
    }

    SavedGLState saved;
    saved.save();

    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);

    if (!ensure_initialized()) {
        saved.restore();
        return false;
    }

    MonitorBuffers &mb = g_state.monitors[monitor_id];
    if (!ensure_monitor_buffers(mb, width, height)) {
        saved.restore();
        return false;
    }

    double now = now_seconds();
    float dt = mb.last_time_sec >= 0.0
        ? static_cast<float>(std::min(std::max(now - mb.last_time_sec, 0.0), 0.133))
        : (1.0f / 60.0f);
    mb.last_time_sec = now;
    mb.sim_time += dt;

    const float date[4] = {2026.0f, 0.0f, 1.0f, g_state.palette.hour * 3600.0f};
    const float waves = show_wave_spline ? 1.0f : 0.0f;
    const float glitter = std::clamp(glitter_amount, 0.0f, 1.0f);

    glBindVertexArray(g_state.vao);

    const int nextA = 1 - mb.indexA;
    {
        GLuint src[4] = {mb.texA[mb.indexA], 0, 0, 0};
        run_pass(g_state.programs[PASS_A], mb.texA[nextA], 64, 173,
                 width, height, mb.sim_time, dt, mb.sim_frame, date,
                 g_state.palette, waves, glitter, src);
        mb.indexA = nextA;
    }
    {
        GLuint src[4] = {mb.texA[mb.indexA], 0, 0, 0};
        run_pass(g_state.programs[PASS_B], mb.texB, 192, 192,
                 width, height, mb.sim_time, dt, mb.sim_frame, date,
                 g_state.palette, waves, glitter, src);
    }
    {
        GLuint src[4] = {mb.texB, 0, 0, 0};
        run_pass(g_state.programs[PASS_C], mb.texC, width, mb.c_height,
                 width, height, mb.sim_time, dt, mb.sim_frame, date,
                 g_state.palette, waves, glitter, src);
    }
    const int nextD = 1 - mb.indexD;
    {
        GLuint src[4] = {mb.texC, mb.texD[mb.indexD], mb.texA[mb.indexA], 0};
        run_pass(g_state.programs[PASS_D], mb.texD[nextD], width, height,
                 width, height, mb.sim_time, dt, mb.sim_frame, date,
                 g_state.palette, waves, glitter, src);
        mb.indexD = nextD;
    }
    mb.sim_frame++;

    {
        GLuint src[4] = {mb.texA[mb.indexA], mb.texB, mb.texC, mb.texD[mb.indexD]};
        run_pass(g_state.programs[PASS_IMAGE], output_tex, width, height,
                 width, height, mb.sim_time, 0.0f, mb.sim_frame, date,
                 g_state.palette, waves, glitter, src);
    }

    saved.restore();
    return true;
}

void cleanup_gl() {
    TRACY_ZONE;
    for (auto &[id, mb] : g_state.monitors)
        destroy_monitor_buffers(mb);
    g_state.monitors.clear();

    if (g_state.fbo) {
        glDeleteFramebuffers(1, &g_state.fbo);
        g_state.fbo = 0;
    }
    if (g_state.vao) {
        glDeleteVertexArrays(1, &g_state.vao);
        g_state.vao = 0;
    }
    for (int i = 0; i < PASS_COUNT; ++i) {
        if (g_state.programs[i].id) {
            glDeleteProgram(g_state.programs[i].id);
            g_state.programs[i] = Program{};
        }
    }
    g_state.initialized = false;
    g_state.failed = false;
}

} // namespace silk_waves
