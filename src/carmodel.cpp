// Automodell: geloftete Karosserie, Raeder mit Felgen, Innenraum und analoges 3D-Armaturenbrett
#include "game.h"
#include "audio.h"
#include "glbmodel.h"
#include "stb_image.h"
#include <nlohmann/json.hpp>
#include <cstring>
#include <filesystem>
#include <unordered_map>

Vec3 EYE{-0.36f, 0.60f, 0.22f};
const Vec3 MIRROR_POS[3] = {{-1.0f, 0.36f, -0.78f}, {0.0f, 0.745f, -0.20f}, {1.0f, 0.36f, -0.78f}};
const float MIRROR_HW[3] = {0.105f, 0.12f, 0.105f}, MIRROR_HH[3] = {0.065f, 0.034f, 0.065f};

static Mesh mBody, mTrim, mGlass, mInterior, mWheel, mSteer, mDashGeo, mDashText;
static Batch dynGeo, dynText, dynLit, dynGlow, shadow;
// Weicher Bodenschatten: abgerundetes Rechteck, innen am dunkelsten, zum Rand hin auslaufend
// (frueher ein gleichmaessig halbtransparentes schwarzes Viereck mit harter Kante).
static void softShadow(Batch& b, float x0, float x1, float z0, float z1, float y, int alpha) {
    const int N = 28;
    float cx = (x0 + x1) * 0.5f, cz = (z0 + z1) * 0.5f, hx = (x1 - x0) * 0.5f, hz = (z1 - z0) * 0.5f;
    static const float rr[4] = {0.0f, 0.62f, 0.95f, 1.22f};       // Ringe relativ zur halben Ausdehnung
    const float aa[4] = {1.0f, 0.9f, 0.45f, 0.0f};                 // Deckkraft je Ring
    auto P = [&](int ring, int k) {
        float a = 6.2831853f * k / N, c = std::cos(a), sn = std::sin(a);
        float ex = std::copysign(std::pow(std::fabs(c), 0.5f), c), ez = std::copysign(std::pow(std::fabs(sn), 0.5f), sn);   // Superellipse (Rechteck mit runden Ecken)
        float ox = ring == 3 ? 0.35f : 0.0f;                         // Aussenrand: fester Saum statt nur Skalierung
        return Vec3{cx + ex * (hx * rr[ring] + ox * (ring == 3)), y, cz + ez * (hz * rr[ring] + ox * (ring == 3))};
    };
    auto C = [&](int ring) { return Color{0, 0, 0, (uint8_t)std::lround(alpha * aa[ring])}; };
    for (int ring = 0; ring < 3; ring++)
        for (int k = 0; k < N; k++) {
            Vec3 a0 = P(ring, k), a1 = P(ring, k + 1), b0 = P(ring + 1, k), b1 = P(ring + 1, k + 1);
            if (ring == 0) { b.vert(a0, {0, 1, 0}, 0, 0, C(0)); b.vert(b1, {0, 1, 0}, 0, 0, C(1)); b.vert(b0, {0, 1, 0}, 0, 0, C(1)); continue; }
            b.vert(a0, {0, 1, 0}, 0, 0, C(ring)); b.vert(a1, {0, 1, 0}, 0, 0, C(ring)); b.vert(b1, {0, 1, 0}, 0, 0, C(ring + 1));
            b.vert(a0, {0, 1, 0}, 0, 0, C(ring)); b.vert(b1, {0, 1, 0}, 0, 0, C(ring + 1)); b.vert(b0, {0, 1, 0}, 0, 0, C(ring + 1));
        }
}
static Mat4 gaugeM, screenM;
static const Mat4 I4 = identity();

static Mat4 rX(float a) { return fromQuatPos(qaxis({1, 0, 0}, a), {}); }
static Mat4 rY(float a) { return fromQuatPos(qaxis({0, 1, 0}, a), {}); }
static Mat4 rZ(float a) { return fromQuatPos(qaxis({0, 0, 1}, a), {}); }

// Querschnitte von vorn nach hinten: z, halbe Breite, Unterkante, Guertellinie, Dach, halbe Dachbreite, Typ (H Haube, C Kabine, T Heck)
struct Station { float z, w, bot, belt, roof, rw; char t; };
static const Station ST[] = {
    {-1.98f, 0.58f, -0.20f, 0.00f, 0.03f, 0.44f, 'H'}, {-1.82f, 0.80f, -0.34f, 0.10f, 0.13f, 0.66f, 'H'},
    {-1.10f, 0.87f, -0.36f, 0.22f, 0.25f, 0.73f, 'H'}, {-0.95f, 0.88f, -0.36f, 0.28f, 0.31f, 0.74f, 'H'},
    {-0.25f, 0.88f, -0.36f, 0.31f, 0.88f, 0.62f, 'C'}, {1.00f, 0.88f, -0.36f, 0.33f, 0.90f, 0.62f, 'C'},
    {1.75f, 0.87f, -0.36f, 0.37f, 0.84f, 0.60f, 'C'},  {2.15f, 0.84f, -0.34f, 0.40f, 0.43f, 0.70f, 'T'},
    {2.26f, 0.74f, -0.22f, 0.30f, 0.33f, 0.60f, 'T'}};
static const int NS = sizeof ST / sizeof ST[0];

static void ringOf(const Station& s, Vec3* o) {
    float r4y = std::max(s.roof - 0.05f, s.belt + 0.005f);
    Vec3 r[7] = {{0, s.bot, s.z}, {s.w - 0.10f, s.bot, s.z}, {s.w, s.bot + 0.10f, s.z}, {s.w * 0.985f, s.belt, s.z},
                 {s.rw + 0.02f, r4y, s.z}, {s.rw - 0.10f, s.roof, s.z}, {0, s.roof + 0.012f, s.z}};
    for (int i = 0; i < 7; i++) o[i] = r[i];
    for (int i = 1; i <= 5; i++) o[6 + i] = {-r[6 - i].x, r[6 - i].y, r[6 - i].z};
}

static void buildBody() {
    Batch body, glass, trim;
    Vec3 P[NS][12], N[NS][12];
    for (int i = 0; i < NS; i++) { ringOf(ST[i], P[i]); for (int e = 0; e < 12; e++) N[i][e] = {0, 0, 0}; }
    auto faceN = [&](int i, int e) {
        int f = (e + 1) % 12;
        Vec3 a = P[i][e], b = P[i][f], c = P[i + 1][f], d = P[i + 1][e];
        Vec3 n = normalize(cross(c - a, d - b)), ctr = (a + b + c + d) * 0.25f;
        Vec3 ax{0, (ST[i].bot + ST[i].belt) * 0.5f, ctr.z};
        return dot(n, ctr - ax) < 0 ? -n : n;
    };
    for (int i = 0; i + 1 < NS; i++)
        for (int e = 0; e < 12; e++) {
            Vec3 n = faceN(i, e);
            int f = (e + 1) % 12;
            N[i][e] += n; N[i][f] += n; N[i + 1][e] += n; N[i + 1][f] += n;
        }
    Color white{255, 255, 255, 255}, gl{20, 28, 36, 218};
    for (int i = 0; i + 1 < NS; i++)
        for (int e = 0; e < 12; e++) {
            int f = (e + 1) % 12;
            char a = ST[i].t, b = ST[i + 1].t;
            bool upper = e >= 3 && e <= 8, side = e == 3 || e == 8;
            bool isGlass = (a == 'H' && b == 'C' && upper) || (a == 'C' && b == 'C' && side) || (a == 'C' && b == 'T' && upper);
            Batch& t = isGlass ? glass : body;
            Color c = isGlass ? gl : white;
            int ii[6] = {i, i, i + 1, i, i + 1, i + 1}, ee[6] = {e, f, f, e, f, e};
            for (int k = 0; k < 6; k++) t.vert(P[ii[k]][ee[k]], normalize(N[ii[k]][ee[k]]), 0, 0, c);
        }
    for (int e = 1; e < 11; e++) { // Front- und Heckabschluss
        body.tri(P[0][0], P[0][e], P[0][e + 1], {0, 0, -1}, white);
        body.tri(P[NS - 1][0], P[NS - 1][e], P[NS - 1][e + 1], {0, 0, 1}, white);
    }
    mBody.create(body.v.data(), (int)body.v.size());
    mGlass.create(glass.v.data(), (int)glass.v.size());

    // Anbauteile: Saeulen, Stossfaenger, Grill, Radhaeuser, Spiegelgehaeuse, Kennzeichen
    Color black{18, 18, 20, 255}, darkGray{34, 35, 38, 255};
    for (float s : {-1.0f, 1.0f}) {
        trim.beam(I4, {s * 0.865f, 0.29f, -0.95f}, {s * 0.63f, 0.875f, -0.25f}, 0.032f, black);
        trim.beam(I4, {s * 0.87f, 0.32f, 0.55f}, {s * 0.63f, 0.89f, 0.55f}, 0.035f, black);
        trim.beam(I4, {s * 0.86f, 0.37f, 1.75f}, {s * 0.61f, 0.835f, 1.75f}, 0.04f, black);
        trim.beam(I4, {s * 0.63f, 0.885f, -0.25f}, {s * 0.63f, 0.895f, 1.00f}, 0.02f, black);
        for (float z : {-1.10f, 1.52f}) // Radhaus als dunkle Scheibe hinter dem Rad
            for (int k = 0; k < 20; k++) {
                float a0 = k * 2 * PI / 20, a1 = (k + 1) * 2 * PI / 20, r = 0.385f, x = s * 0.884f, y = -0.223f;
                trim.tri({x, y, z}, {x, y + std::cos(a0) * r, z + std::sin(a0) * r}, {x, y + std::cos(a1) * r, z + std::sin(a1) * r}, {s, 0, 0}, black);
            }
        trim.box(I4, {s * 1.0f, 0.36f, -0.80f}, {0.115f, 0.075f, 0.02f}, black);
        trim.beam(I4, {s * 0.86f, 0.30f, -0.80f}, {s * 0.93f, 0.33f, -0.80f}, 0.02f, black);
    }
    trim.box(I4, {0, -0.30f, -1.84f}, {0.76f, 0.05f, 0.12f}, darkGray);
    trim.box(I4, {0, -0.11f, -1.95f}, {0.38f, 0.06f, 0.04f}, black);
    trim.box(I4, {0, -0.29f, 2.20f}, {0.79f, 0.06f, 0.07f}, darkGray);
    trim.box(I4, {0, 0.06f, 2.262f}, {0.26f, 0.055f, 0.006f}, Color{235, 235, 235, 255});
    trim.box(I4, {0, 0.745f, -0.225f}, {0.13f, 0.044f, 0.012f}, black);
    trim.beam(I4, {0, 0.79f, -0.23f}, {0, 0.87f, -0.26f}, 0.012f, black);
    mTrim.create(trim.v.data(), (int)trim.v.size());
}

static void buildWheel() {
    Batch b;
    Color tire{20, 20, 22, 255}, barrel{40, 41, 44, 255}, alloy{178, 182, 190, 255};
    const int N = 28;
    const float R = Vehicle::wheelRadius();
    auto band = [&](float x0, float r0, float x1, float r1, Color c, bool axial) {
        for (int i = 0; i < N; i++) {
            float a0 = i * 2 * PI / N, a1 = (i + 1) * 2 * PI / N, am = (a0 + a1) * 0.5f;
            Vec3 n = axial ? Vec3{x0 > 0 ? 1.0f : -1.0f, 0, 0} : Vec3{0, std::cos(am), std::sin(am)};
            b.quad({x0, std::cos(a0) * r0, std::sin(a0) * r0}, {x0, std::cos(a1) * r0, std::sin(a1) * r0}, {x1, std::cos(a1) * r1, std::sin(a1) * r1},
                   {x1, std::cos(a0) * r1, std::sin(a0) * r1}, n, c);
        }
    };
    band(-0.105f, R, 0.105f, R, tire, false);
    band(0.105f, R, 0.115f, R - 0.03f, tire, true);
    band(-0.105f, R, -0.115f, R - 0.03f, tire, true);
    band(0.115f, R - 0.03f, 0.115f, 0.205f, tire, true);
    band(-0.115f, R - 0.03f, -0.115f, 0.10f, tire, true);
    band(0.115f, 0.205f, 0.06f, 0.195f, barrel, false);
    band(0.06f, 0.195f, 0.06f, 0.0f, barrel, true);
    for (int i = 0; i < 5; i++) b.box(rX(i * 2 * PI / 5), {0.098f, 0.105f, 0}, {0.012f, 0.095f, 0.024f}, alloy);
    band(0.112f, 0.055f, 0.112f, 0.0f, alloy, true);
    band(0.112f, 0.055f, 0.06f, 0.06f, alloy, false);
    mWheel.create(b.v.data(), (int)b.v.size());
}

static float gaugeAngle(float frac) { return (135.0f + 270.0f * clampv(frac, 0.0f, 1.0f)) * PI / 180.0f; }

static void buildInterior() {
    Batch b;
    Color dash{30, 31, 34, 255}, dash2{44, 45, 50, 255}, seat{52, 54, 60, 255}, seat2{70, 72, 80, 255}, floorC{24, 24, 26, 255}, black{8, 8, 10, 255}, chrome{150, 152, 158, 255};
    b.box(I4, {0, 0.17f, -0.72f}, {0.845f, 0.13f, 0.24f}, dash);
    b.box(I4, {0, 0.305f, -0.78f}, {0.84f, 0.012f, 0.18f}, dash2);
    b.box(I4, {-0.36f, 0.345f, -0.555f}, {0.21f, 0.012f, 0.10f}, dash);       // Hutze ueber den Instrumenten
    b.box(I4, {-0.565f, 0.28f, -0.52f}, {0.012f, 0.07f, 0.06f}, dash);
    b.box(I4, {-0.155f, 0.28f, -0.52f}, {0.012f, 0.07f, 0.06f}, dash);
    b.box(mul(translate({-0.36f, 0.265f, -0.4775f}), rX(-0.26f)), {0, 0, -0.004f}, {0.195f, 0.072f, 0.003f}, black);
    b.box(I4, {0.05f, 0.24f, -0.476f}, {0.14f, 0.08f, 0.006f}, dash2);        // Rahmen Mitteldisplay
    b.box(I4, {0.05f, 0.24f, -0.4715f}, {0.13f, 0.07f, 0.003f}, black);
    for (float x : {-0.72f, 0.34f, 0.72f}) b.box(I4, {x, 0.24f, -0.478f}, {0.07f, 0.035f, 0.004f}, black); // Luftduesen
    b.box(I4, {0.05f, 0.10f, -0.475f}, {0.13f, 0.045f, 0.006f}, dash2);
    for (int i = 0; i < 3; i++) b.cylinderX(mul(translate({-0.03f + i * 0.08f, 0.10f, -0.462f}), rY(PI / 2)), {0, 0, 0}, 0.022f, 0.008f, 0, chrome, dash);
    b.box(I4, {0, -0.10f, 0.05f}, {0.115f, 0.13f, 0.62f}, dash);              // Mitteltunnel
    b.box(I4, {0, 0.045f, -0.12f}, {0.07f, 0.012f, 0.09f}, dash2);
    b.beam(I4, {-0.36f, 0.20f, -0.30f}, {-0.36f, 0.12f, -0.52f}, 0.035f, dash); // Lenksaeule
    b.beam(I4, {-0.36f, 0.19f, -0.36f}, {-0.60f, 0.21f, -0.36f}, 0.011f, black); // Blinkerhebel
    for (float sx : {-0.36f, 0.36f}) {
        b.box(I4, {sx, -0.10f, 0.42f}, {0.235f, 0.06f, 0.25f}, seat);
        b.box(I4, {sx, -0.045f, 0.42f}, {0.17f, 0.012f, 0.22f}, seat2);
        b.box(mul(translate({sx, 0.20f, 0.70f}), rX(-0.17f)), {0, 0, 0}, {0.225f, 0.31f, 0.055f}, seat);
        b.box(mul(translate({sx, 0.20f, 0.665f}), rX(-0.17f)), {0, 0, 0}, {0.15f, 0.27f, 0.025f}, seat2);
        b.box(I4, {sx, 0.61f, 0.77f}, {0.12f, 0.085f, 0.045f}, seat);
    }
    b.box(I4, {0, -0.08f, 1.32f}, {0.66f, 0.07f, 0.25f}, seat);
    b.box(mul(translate({0, 0.20f, 1.60f}), rX(-0.2f)), {0, 0, 0}, {0.66f, 0.28f, 0.055f}, seat);
    for (float s : {-1.0f, 1.0f}) {
        b.box(I4, {s * 0.85f, 0.0f, 0.25f}, {0.018f, 0.30f, 1.18f}, dash);
        b.box(I4, {s * 0.80f, 0.09f, 0.20f}, {0.035f, 0.02f, 0.30f}, dash2); // Armlehne
    }
    b.box(I4, {0, -0.32f, 0.3f}, {0.85f, 0.02f, 1.65f}, floorC);
    b.box(I4, {0, 0.862f, 0.75f}, {0.59f, 0.008f, 0.97f}, Color{92, 92, 96, 255}); // Dachhimmel
    b.box(I4, {0, 0.36f, 1.85f}, {0.80f, 0.01f, 0.28f}, dash);                    // Hutablage
    for (int i = 0; i < 3; i++) // Pedale: Kupplung, Bremse, Gas
        b.box(mul(translate({-0.52f + i * 0.13f, -0.14f, -0.60f}), rX(0.5f)), {0, 0, 0}, {i == 2 ? 0.03f : 0.04f, i == 2 ? 0.08f : 0.035f, 0.008f}, chrome);
    mInterior.create(b.v.data(), (int)b.v.size());

    Batch s;
    const float r = 0.185f;
    for (int i = 0; i < 32; i++) {
        float a0 = i * 2 * PI / 32, a1 = (i + 1) * 2 * PI / 32;
        s.beam(I4, {std::cos(a0) * r, std::sin(a0) * r, 0}, {std::cos(a1) * r, std::sin(a1) * r, 0}, 0.0165f, (i == 7 || i == 8) ? Color{210, 60, 50, 255} : Color{26, 26, 29, 255});
    }
    s.beam(I4, {-r, -0.01f, 0}, {-0.05f, -0.02f, -0.02f}, 0.016f, dash2);
    s.beam(I4, {r, -0.01f, 0}, {0.05f, -0.02f, -0.02f}, 0.016f, dash2);
    s.beam(I4, {0, -r, 0}, {0, -0.05f, -0.02f}, 0.016f, dash2);
    s.box(I4, {0, -0.02f, -0.02f}, {0.07f, 0.05f, 0.025f}, dash);
    s.box(I4, {0, -0.02f, 0.006f}, {0.02f, 0.02f, 0.002f}, chrome);
    mSteer.create(s.v.data(), (int)s.v.size());

    // Instrumente: Zifferblaetter in Millimetern, danach auf die geneigte Instrumententafel gelegt
    gaugeM = mul(translate({-0.36f, 0.265f, -0.4775f}), mul(rX(-0.26f), scaleM(0.001f, -0.001f, 0.001f)));
    screenM = mul(translate({0.05f, 0.24f, -0.468f}), scaleM(0.001f, -0.001f, 0.001f));
    Batch g, t;
    Color tick{225, 228, 235, 255}, redT{235, 60, 50, 255}, dim{120, 125, 135, 255};
    auto dial = [&](float cx, int steps, int majorEvery, float maxVal, int redFrom, float labelDiv) {
        g.disc(cx, 0, 58, Color{20, 21, 25, 255});
        g.disc(cx, 0, 55, Color{6, 6, 8, 255});
        for (size_t i = g.v.size() - 84; i < g.v.size(); i++) g.v[i].p[2] = 0.25f;
        for (int i = 0; i <= steps; i++) {
            float a = gaugeAngle((float)i / steps);
            bool major = i % majorEvery == 0;
            Vec3 d{std::cos(a), std::sin(a), 0}, p{-std::sin(a), std::cos(a), 0}, c{cx, 0, 0.5f};
            float r0 = major ? 43.0f : 48.0f, w = major ? 0.9f : 0.45f;
            g.quad(c + d * r0 - p * w, c + d * r0 + p * w, c + d * 53 + p * w, c + d * 53 - p * w, {0, 0, 1}, i >= redFrom ? redT : tick);
            if (major) {
                char buf[8];
                snprintf(buf, sizeof buf, "%d", (int)std::lround(maxVal * i / steps / labelDiv));
                float px = 9.5f, tw = font.width(buf, px);
                font.draw(t, cx + d.x * 33 - tw * 0.5f, d.y * 33 + px * 0.36f, px, i >= redFrom ? redT : tick, buf);
            }
        }
    };
    dial(-85, 44, 4, 220, 999, 1);    // Tacho 0..220 km/h
    dial(85, 28, 4, 7000, 24, 1000);  // Drehzahl 0..7 (x1000)
    font.draw(t, -85 - font.width("km/h", 7) * 0.5f, 30, 7, dim, "km/h");
    font.draw(t, 85 - font.width("x1000/min", 6) * 0.5f, 30, 6, dim, "x1000/min");
    g.xform(0, gaugeM);
    t.xform(0, mul(gaugeM, translate({0, 0, 0.8f})));
    mDashGeo.create(g.v.data(), (int)g.v.size());
    mDashText.create(t.v.data(), (int)t.v.size());
}

// ---------- .obj-Autos (assets/cars) ----------
namespace {
struct LampTri { Vec3 p[3]; Vec3 n; int kind; float x, z; };
// Leuchtpunkt fuer den Lichtschein: zusammengefasste Leuchtflaechen gleicher Art und Seite (kind wie LampTri: 1 Brems/Rueck, 2 Blinker, 3 weiss, 4 Scheinwerfer)
struct LampSpot { Vec3 c, n; float size; int kind; bool rear; float x; };
std::vector<LampSpot> spotsOf(const std::vector<LampTri>& tris, float zmid) {
    struct Acc { Vec3 c{}, n{}; float area = 0; int kind; bool rear; bool left; };
    std::vector<Acc> acc;
    for (const LampTri& t : tris) {
        Vec3 cr = cross(t.p[1] - t.p[0], t.p[2] - t.p[0]);
        float a = length(cr) * 0.5f + 1e-7f;
        Vec3 c = (t.p[0] + t.p[1] + t.p[2]) * (1.0f / 3);
        bool rear = c.z > zmid, left = c.x < 0;
        size_t i = 0;
        while (i < acc.size() && !(acc[i].kind == t.kind && acc[i].rear == rear && acc[i].left == left)) i++;
        if (i == acc.size()) { Acc n; n.kind = t.kind; n.rear = rear; n.left = left; acc.push_back(n); }
        acc[i].c += c * a; acc[i].n += t.n * a; acc[i].area += a;
    }
    std::vector<LampSpot> out;
    for (const Acc& a : acc) {
        LampSpot s;
        s.c = a.c * (1.0f / a.area);
        s.n = length(a.n) > 1e-6f ? normalize(a.n) : Vec3{0, 0, a.rear ? 1.0f : -1.0f};
        if (std::fabs(s.n.z) < 0.25f) s.n = normalize(Vec3{s.n.x, s.n.y, a.rear ? 0.6f : -0.6f});   // seitlich zeigende Flaechen: Schein trotzdem nach vorn/hinten
        s.size = std::sqrt(a.area);
        s.kind = a.kind; s.rear = a.rear; s.x = s.c.x;
        out.push_back(s);
    }
    return out;
}
struct ObjCar {
    std::string name;
    bool tried = false, ok = false, hasWheels = false, hasPaint = false, hasLamps = false;
    int tris = 0;
    std::vector<Vec3> surf;       // Dreiecke von Lack und Karosserie (zum Aufsetzen der Lampen)
    struct Pad { Vec3 c; Vec3 h; int kind; float side; bool rear; };
    std::vector<Pad> pads; bool padsInit = false;
    std::vector<LampTri> lamps;   // Leuchtflaechen (Brems-, Blink-, Rueckfahr-, Scheinwerferlicht)
    Mesh paint, body, wheel[4], glass;   // Karosserie-Lack (einfaerbbar), Rest, Raeder (VL, VR, HL, HR), Fensterglas (durchsichtig)
    Vec3 wc[4];                   // Radmittelpunkte
    Vec3 lo, hi;                  // Abmessungen im Autokoordinatensystem (Vorwaerts = -z, Boden = -0.525)
    Color ref{176, 28, 34, 255};  // Originalfarbe des Lacks
    // glTF-Modelle (.glb/.gltf): Teile mit eigener Textur statt paint/body/glass/wheel
    struct TexPart { Mesh mesh, lod[2]; GLuint tex = 0; int cls = 0; int wheel = -1; bool atest = false; float mat[3] = {0, 0.5f, 0}; };   // cls: 0 Karosserie, 1 Lack, 2 Glas; lod: vereinfacht fuer 30 m / 80 m
    std::vector<TexPart> parts;
    std::string file;             // Pfad der Modelldatei
    std::vector<LampSpot> spots;  // Lichtschein (aus lamps oder pads)
    bool spotsInit = false;
    float occBase = -0.09f, occScale = 1.0f;   // Insassen senkrecht stauchen, damit der Kopf unter dem Dach bleibt
};
std::vector<ObjCar> objCars;

void rgbToHsv(Color c, float& h, float& s, float& v) {
    float r = c.r / 255.0f, g = c.g / 255.0f, b = c.b / 255.0f, mx = std::max(r, std::max(g, b)), mn = std::min(r, std::min(g, b)), d = mx - mn;
    v = mx; s = mx > 1e-4f ? d / mx : 0; h = 0;
    if (d < 1e-4f) return;
    if (mx == r) h = std::fmod((g - b) / d + 6.0f, 6.0f); else if (mx == g) h = (b - r) / d + 2; else h = (r - g) / d + 4;
    h *= 60.0f;
}

float targetLength(const std::string& n) {
    if (n.find("delivery") != std::string::npos) return 5.6f;
    if (n.find("suv-luxury") != std::string::npos) return 4.9f;
    if (n.find("suv") != std::string::npos) return 4.6f;
    if (n.find("hatchback") != std::string::npos) return 4.0f;
    return 4.5f;
}

struct FaceV { int v = 0, t = 0, n = 0; };
struct Face { int g, mat; FaceV a[3]; };
struct MatInfo { std::string name; bool hasKd = false, useTex = false; Color kd{200, 200, 200, 255}; };

std::string lower(std::string s) { for (char& c : s) c = (char)tolower((unsigned char)c); return s; }
bool has(const std::string& s, const char* w) { return s.find(w) != std::string::npos; }

// Farbe eines Materials ohne .mtl-Datei: aus dem Namen abgeleitet (crimson_paint, dark_grey, tire_black ...)
Color colorFromName(const std::string& nameIn) {
    std::string n = lower(nameIn);
    if (has(n, "paint") || has(n, "body")) {
        if (has(n, "blue") || has(n, "navy")) return {40, 90, 190, 255};
        if (has(n, "green")) return {40, 140, 80, 255};
        if (has(n, "yellow")) return {235, 190, 30, 255};
        if (has(n, "orange")) return {230, 110, 30, 255};
        if (has(n, "white")) return {235, 235, 238, 255};
        if (has(n, "black")) return {28, 30, 34, 255};
        if (has(n, "silver") || has(n, "grey") || has(n, "gray")) return {160, 164, 172, 255};
        return {190, 30, 40, 255}; // crimson, red, ...
    }
    if (has(n, "emissive") || has(n, "lamp") || has(n, "light")) {
        if (has(n, "ruby") || has(n, "red")) return {200, 24, 22, 255};
        if (has(n, "amber") || has(n, "orange") || has(n, "indicator")) return {255, 170, 30, 255};
        return {240, 242, 246, 255};
    }
    if (has(n, "lens") || has(n, "headlight")) return {235, 240, 246, 255};
    if (has(n, "glass") || has(n, "window")) return {52, 72, 92, 255};
    if (has(n, "tire") || has(n, "tyre") || has(n, "rubber")) return {22, 22, 24, 255};
    if (has(n, "rim") || has(n, "alloy") || has(n, "chrome") || has(n, "hub") || has(n, "spoke") || has(n, "metal")) return {176, 180, 188, 255};
    if (has(n, "caliper") || has(n, "gold") || has(n, "brass")) return {212, 170, 56, 255};
    if (has(n, "plate") || has(n, "white")) return {236, 236, 238, 255};
    if (has(n, "dark") || has(n, "black") || has(n, "trim") || has(n, "plastic")) return {38, 39, 42, 255};
    if (has(n, "grey") || has(n, "gray")) return {110, 112, 118, 255};
    return {190, 190, 190, 255};
}
// 1 Rueck-/Bremslicht, 2 Blinker, 3 weisses Licht (Rueckfahr-/Tagfahrlicht), 4 Scheinwerfer
int lampKind(const std::string& nameIn) {
    std::string n = lower(nameIn);
    if (has(n, "emissive") || has(n, "lamp")) {
        if (has(n, "ruby") || has(n, "red") || has(n, "brake") || has(n, "tail")) return 1;
        if (has(n, "amber") || has(n, "orange") || has(n, "indicator") || has(n, "blink")) return 2;
        return 3;
    }
    if (has(n, "headlight") && has(n, "lens")) return 4;
    return 0;
}
// Zu welchem Rad gehoert eine Gruppe? 0 VL, 1 VR, 2 HL, 3 HR, -1 keins. Teile wie tire_FL, rim_FL, spoke0_FL oder wheel-front-left.
int wheelCorner(const std::string& nameIn) {
    std::string n = lower(nameIn);
    if (!(has(n, "tire") || has(n, "tyre") || has(n, "rim") || has(n, "hub") || has(n, "spoke") || has(n, "caliper") || has(n, "wheel") || has(n, "brake_disc"))) return -1;
    bool fr = false, bk = false, lf = false, rt = false;
    if (has(n, "front")) fr = true;
    if (has(n, "back") || has(n, "rear")) bk = true;
    if (has(n, "left")) lf = true;
    if (has(n, "right")) rt = true;
    size_t us = n.find_last_of("_-. ");
    std::string suf = us == std::string::npos ? "" : n.substr(us + 1);
    if (suf.size() == 2 && (suf[0] == 'f' || suf[0] == 'r' || suf[0] == 'b') && (suf[1] == 'l' || suf[1] == 'r')) {
        fr = suf[0] == 'f'; bk = !fr; lf = suf[1] == 'l'; rt = !lf;
    }
    if ((fr == bk) || (lf == rt)) return -1;
    return (fr ? 0 : 2) + (lf ? 0 : 1);
}

bool loadObjCar(ObjCar& m) {
    std::string path = "assets/cars/" + m.name + ".obj";
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    std::string text;
    char buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) text.append(buf, n);
    fclose(f);

    std::vector<Vec3> P, N, VC;
    std::vector<float> U, V;
    std::vector<std::string> groups;
    std::vector<MatInfo> mats;
    std::vector<Face> faces;
    std::string mtl;
    int cur = -1, curMat = -1;
    auto matIndex = [&](const std::string& nm) {
        for (size_t i = 0; i < mats.size(); i++) if (mats[i].name == nm) return (int)i;
        MatInfo mi;
        mi.name = nm;
        mats.push_back(mi);
        return (int)mats.size() - 1;
    };
    size_t pos = 0;
    while (pos < text.size()) {
        size_t e = text.find('\n', pos);
        if (e == std::string::npos) e = text.size();
        std::string line = text.substr(pos, e - pos);
        pos = e + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.size() < 2) continue;
        const char* s = line.c_str();
        if (!strncmp(s, "v ", 2)) {
            float x, y, z, r = 1, g = 1, b = 1;
            int k = sscanf(s + 2, "%f %f %f %f %f %f", &x, &y, &z, &r, &g, &b);
            if (k >= 3) { P.push_back({x, y, z}); VC.push_back(k >= 6 ? Vec3{r, g, b} : Vec3{1, 1, 1}); }
        } else if (!strncmp(s, "vn ", 3)) { float x, y, z; if (sscanf(s + 3, "%f %f %f", &x, &y, &z) == 3) N.push_back({x, y, z}); }
        else if (!strncmp(s, "vt ", 3)) { float u, v; if (sscanf(s + 3, "%f %f", &u, &v) == 2) { U.push_back(u); V.push_back(v); } }
        else if (!strncmp(s, "mtllib ", 7)) mtl = s + 7;
        else if (!strncmp(s, "usemtl ", 7)) curMat = matIndex(s + 7);
        else if (!strncmp(s, "g ", 2) || !strncmp(s, "o ", 2)) { groups.push_back(s + 2); cur = (int)groups.size() - 1; }
        else if (!strncmp(s, "f ", 2)) {
            std::vector<FaceV> fv;
            const char* p = s + 2;
            while (*p) {
                while (*p == ' ') p++;
                if (!*p) break;
                FaceV q;
                char* end;
                q.v = (int)strtol(p, &end, 10); p = end;
                if (*p == '/') { p++; if (*p != '/') { q.t = (int)strtol(p, &end, 10); p = end; } if (*p == '/') { p++; q.n = (int)strtol(p, &end, 10); p = end; } }
                if (q.v < 0) q.v = (int)P.size() + q.v + 1;
                if (q.t < 0) q.t = (int)U.size() + q.t + 1;
                if (q.n < 0) q.n = (int)N.size() + q.n + 1;
                if (q.v >= 1 && q.v <= (int)P.size()) fv.push_back(q);
                while (*p && *p != ' ') p++;
            }
            if (cur < 0) { groups.push_back("body"); cur = 0; }
            for (size_t k = 1; k + 1 < fv.size(); k++) faces.push_back({cur, curMat, {fv[0], fv[k], fv[k + 1]}});
        }
    }
    if (faces.empty()) return false;

    // .mtl (falls vorhanden): Kd-Farben und eine Farbtextur
    std::vector<uint8_t> tex;
    int tw = 0, th = 0;
    if (!mtl.empty()) {
        FILE* mf = fopen(("assets/cars/" + mtl).c_str(), "rb");
        if (mf) {
            std::string mt;
            while ((n = fread(buf, 1, sizeof buf, mf)) > 0) mt.append(buf, n);
            fclose(mf);
            size_t mp = 0;
            int mc = -1;
            while (mp < mt.size()) {
                size_t e = mt.find('\n', mp);
                if (e == std::string::npos) e = mt.size();
                std::string l = mt.substr(mp, e - mp);
                mp = e + 1;
                while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
                if (!strncmp(l.c_str(), "newmtl ", 7)) mc = matIndex(l.substr(7));
                else if (mc >= 0 && !strncmp(l.c_str(), "Kd ", 3)) {
                    float r, g, b;
                    if (sscanf(l.c_str() + 3, "%f %f %f", &r, &g, &b) == 3) { mats[mc].hasKd = true; mats[mc].kd = Color{(uint8_t)clampv(r * 255, 0.0f, 255.0f), (uint8_t)clampv(g * 255, 0.0f, 255.0f), (uint8_t)clampv(b * 255, 0.0f, 255.0f), 255}; }
                } else if (mc >= 0 && !strncmp(l.c_str(), "map_Kd ", 7) && tex.empty()) {
                    int c;
                    uint8_t* px = stbi_load(("assets/cars/" + l.substr(7)).c_str(), &tw, &th, &c, 3);
                    if (px) { tex.assign(px, px + (size_t)tw * th * 3); stbi_image_free(px); mats[mc].useTex = true; }
                } else if (mc >= 0 && !strncmp(l.c_str(), "map_Kd ", 7)) mats[mc].useTex = !tex.empty();
            }
        }
    }

    // Raeder: Gruppen, die zu einer Radecke gehoeren (mehrere Teile pro Rad moeglich)
    std::vector<int> corner(groups.size(), -1);
    std::vector<Vec3> gsum(groups.size());
    std::vector<int> gcnt(groups.size());
    for (size_t g = 0; g < groups.size(); g++) corner[g] = wheelCorner(groups[g]);
    for (const Face& fc : faces)
        for (const FaceV& q : fc.a) { gsum[fc.g] += P[q.v - 1]; gcnt[fc.g]++; }
    Vec3 F{0, 0, -1};
    {
        Vec3 fr{}, bk{};
        int nf = 0, nb = 0;
        for (size_t g = 0; g < groups.size(); g++) {
            if (corner[g] < 0 || !gcnt[g]) continue;
            Vec3 c = gsum[g] * (1.0f / gcnt[g]);
            if (corner[g] < 2) { fr += c; nf++; } else { bk += c; nb++; }
        }
        if (nf && nb) {
            Vec3 d = fr * (1.0f / nf) - bk * (1.0f / nb);
            d.y = 0;
            if (length(d) > 1e-4f) F = normalize(d);
        }
    }
    Vec3 R = cross(F, Vec3{0, 1, 0});
    auto toCar = [&](Vec3 p) { return Vec3{dot(p, R), p.y, -dot(p, F)}; };
    auto toCarN = [&](Vec3 p) { return normalize(Vec3{dot(p, R), p.y, -dot(p, F)}); };

    Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
    for (const Vec3& p : P) {
        Vec3 c = toCar(p);
        lo = {std::min(lo.x, c.x), std::min(lo.y, c.y), std::min(lo.z, c.z)};
        hi = {std::max(hi.x, c.x), std::max(hi.y, c.y), std::max(hi.z, c.z)};
    }
    float s = targetLength(m.name) / std::max(0.01f, hi.z - lo.z);
    // Spielzeugproportionen (breit/hoch im Verhaeltnis zur Laenge) werden gestaucht, realistische Modelle bleiben unveraendert
    float aspect = (hi.x - lo.x) / std::max(0.01f, hi.z - lo.z), hasp = (hi.y - lo.y) / std::max(0.01f, hi.z - lo.z);
    const float sx = s * clampv(0.42f / std::max(0.01f, aspect), 0.65f, 1.0f), sy = s * clampv(0.34f / std::max(0.01f, hasp), 0.65f, 1.0f);
    float zc = (lo.z + hi.z) * 0.5f, xc = (lo.x + hi.x) * 0.5f;
    auto place = [&](Vec3 c) { return Vec3{(c.x - xc) * sx, (c.y - lo.y) * sy - 0.525f, (c.z - zc) * s + 0.14f}; };

    // Radmittelpunkte: Mitte des Begrenzungsquaders aller Teile eines Rades (im Autokoordinatensystem)
    Vec3 wlo[4], whi[4];
    bool wany[4] = {false, false, false, false};
    for (int i = 0; i < 4; i++) { wlo[i] = {1e9f, 1e9f, 1e9f}; whi[i] = {-1e9f, -1e9f, -1e9f}; }
    for (const Face& fc : faces) {
        int k = corner[fc.g];
        if (k < 0) continue;
        wany[k] = true;
        for (const FaceV& q : fc.a) {
            Vec3 c = toCar(P[q.v - 1]);
            wlo[k] = {std::min(wlo[k].x, c.x), std::min(wlo[k].y, c.y), std::min(wlo[k].z, c.z)};
            whi[k] = {std::max(whi[k].x, c.x), std::max(whi[k].y, c.y), std::max(whi[k].z, c.z)};
        }
    }
    bool wheelsOk = wany[0] && wany[1] && wany[2] && wany[3];
    Vec3 wctr[4];
    for (int i = 0; i < 4; i++) { wctr[i] = (wlo[i] + whi[i]) * 0.5f; if (wheelsOk) m.wc[i] = place(wctr[i]); }

    // Farben je Dreieck: Textur, Kd oder Materialname
    auto sampleColor = [&](const Face& fc) {
        const MatInfo* mi = fc.mat >= 0 ? &mats[fc.mat] : nullptr;
        if (mi && mi->useTex && !tex.empty()) {
            float u = 0, v = 0; int k = 0;
            for (const FaceV& q : fc.a) if (q.t >= 1 && q.t <= (int)U.size()) { u += U[q.t - 1]; v += V[q.t - 1]; k++; }
            if (k) {
                u /= k; v /= k;
                int px = clampv((int)std::floor((u - std::floor(u)) * tw), 0, tw - 1), py = clampv((int)std::floor((1.0f - (v - std::floor(v))) * th), 0, th - 1);
                const uint8_t* t = &tex[((size_t)py * tw + px) * 3];
                return Color{t[0], t[1], t[2], 255};
            }
        }
        if (mi && mi->hasKd) return mi->kd;
        Vec3 vc{};
        for (const FaceV& q : fc.a) vc += VC[q.v - 1];
        vc = vc * (1.0f / 3);
        if (mi && vc.x > 0.97f && vc.y > 0.97f && vc.z > 0.97f) return colorFromName(mi->name); // keine Farbinformation: nach dem Namen
        if (!mi) return Color{200, 200, 200, 255};
        return Color{(uint8_t)(vc.x * 255), (uint8_t)(vc.y * 255), (uint8_t)(vc.z * 255), 255};
    };
    std::vector<Color> fcol(faces.size());
    std::vector<char> isPaint(faces.size(), 0);
    bool namedPaint = false;
    for (size_t i = 0; i < faces.size(); i++) {
        fcol[i] = sampleColor(faces[i]);
        if (faces[i].mat >= 0 && has(lower(mats[faces[i].mat].name), "paint")) { isPaint[i] = 1; namedPaint = true; }
    }
    if (namedPaint) { // Material heisst "...paint": das ist der einfaerbbare Lack
        float sr = 0, sg = 0, sb = 0, sw = 0;
        for (size_t i = 0; i < faces.size(); i++) {
            if (!isPaint[i]) continue;
            Vec3 a = P[faces[i].a[0].v - 1], b = P[faces[i].a[1].v - 1], c = P[faces[i].a[2].v - 1];
            float area = length(cross(b - a, c - a)) * 0.5f + 1e-6f;
            sr += fcol[i].r * area; sg += fcol[i].g * area; sb += fcol[i].b * area; sw += area;
        }
        if (sw > 0) { m.ref = Color{(uint8_t)(sr / sw), (uint8_t)(sg / sw), (uint8_t)(sb / sw), 255}; m.hasPaint = true; }
    } else { // sonst: haeufigster gesaettigter Farbton der Karosserie
        float hueW[24] = {}, total = 0;
        for (size_t i = 0; i < faces.size(); i++) {
            const Face& fc = faces[i];
            if (corner[fc.g] >= 0) continue;
            Vec3 a = P[fc.a[0].v - 1], b = P[fc.a[1].v - 1], c = P[fc.a[2].v - 1];
            float area = length(cross(b - a, c - a)) * 0.5f, h, sa, va;
            rgbToHsv(fcol[i], h, sa, va);
            total += area;
            if (sa > 0.35f && va > 0.25f) hueW[(int)(h / 15.0f) % 24] += area;
        }
        int best = 0;
        for (int i = 1; i < 24; i++) if (hueW[i] > hueW[best]) best = i;
        float bestH = best * 15.0f + 7.5f;
        if (total > 0 && hueW[best] > total * 0.08f) {
            float sr = 0, sg = 0, sb = 0, sw = 0;
            for (size_t i = 0; i < faces.size(); i++) {
                const Face& fc = faces[i];
                if (corner[fc.g] >= 0) continue;
                float h, sa, va;
                rgbToHsv(fcol[i], h, sa, va);
                float dh = std::fabs(h - bestH);
                if (dh > 180) dh = 360 - dh;
                if (sa > 0.3f && va > 0.25f && dh < 22) {
                    isPaint[i] = 1;
                    Vec3 a = P[fc.a[0].v - 1], b = P[fc.a[1].v - 1], c = P[fc.a[2].v - 1];
                    float area = length(cross(b - a, c - a)) * 0.5f;
                    sr += fcol[i].r * area; sg += fcol[i].g * area; sb += fcol[i].b * area; sw += area;
                }
            }
            if (sw > 0) { m.ref = Color{(uint8_t)(sr / sw), (uint8_t)(sg / sw), (uint8_t)(sb / sw), 255}; m.hasPaint = true; }
        }
    }

    Batch paint, body, wheel[4], glassB;
    m.lamps.clear();
    for (size_t i = 0; i < faces.size(); i++) {
        const Face& fc = faces[i];
        int k = corner[fc.g];
        Batch* dst = &body;
        bool inWheel = k >= 0 && wheelsOk;
        if (inWheel) dst = &wheel[k];
        else if (isPaint[i] && m.hasPaint) dst = &paint;
        {   // Fensterglas: Materialname oder helles, kaum gesaettigtes Blau der Farbtextur; wird durchsichtig gezeichnet
            float gh, gs, gv;
            rgbToHsv(fcol[i], gh, gs, gv);
            bool nameGlass = fc.mat >= 0 && (has(lower(mats[fc.mat].name), "glass") || has(lower(mats[fc.mat].name), "window"));
            bool colGlass = gv > 0.8f && gs > 0.06f && gs < 0.4f && gh > 195 && gh < 240;
            if (!inWheel && (nameGlass || colGlass)) dst = &glassB;
        }
        Color c = fcol[i];
        if (dst == &glassB) c = Color{58, 78, 98, 120};
        if (dst == &paint) {
            c = Color{(uint8_t)std::min(255.0f, c.r / (m.ref.r * 1.4f + 1.0f) * 255.0f), (uint8_t)std::min(255.0f, c.g / (m.ref.g * 1.4f + 1.0f) * 255.0f),
                      (uint8_t)std::min(255.0f, c.b / (m.ref.b * 1.4f + 1.0f) * 255.0f), 255};
        }
        Vec3 pp[3];
        for (int q = 0; q < 3; q++) {
            Vec3 cc = toCar(P[fc.a[q].v - 1]);
            if (inWheel) { // Rad: um den eigenen Mittelpunkt skalieren, damit es sich sauber dreht
                Vec3 d = cc - wctr[k];
                pp[q] = place(wctr[k]) + Vec3{d.x * sx, d.y * sy, d.z * sy};
            } else pp[q] = place(cc);
        }
        Vec3 flat = normalize(cross(pp[1] - pp[0], pp[2] - pp[0]));
        int lk = fc.mat >= 0 && !inWheel ? lampKind(mats[fc.mat].name) : 0;
        if (lk > 0) { // Leuchten werden zur Laufzeit je nach Zustand eingefaerbt
            LampTri lt;
            for (int q = 0; q < 3; q++) lt.p[q] = pp[q];
            lt.n = flat; lt.kind = lk;
            lt.x = (pp[0].x + pp[1].x + pp[2].x) / 3; lt.z = (pp[0].z + pp[1].z + pp[2].z) / 3;
            m.lamps.push_back(lt);
            continue;
        }
        for (int q = 0; q < 3; q++) {
            Vec3 nn = fc.a[q].n >= 1 && fc.a[q].n <= (int)N.size() ? toCarN(N[fc.a[q].n - 1]) : flat;
            dst->vert(pp[q], nn, 0, 0, c);
        }
    }
    for (const Batch* bt : {&paint, &body})
        for (const auto& q : bt->v) m.surf.push_back({q.p[0], q.p[1], q.p[2]});
    m.paint.create(paint.v.data(), (int)paint.v.size());
    m.body.create(body.v.data(), (int)body.v.size());
    m.glass.create(glassB.v.data(), (int)glassB.v.size());
    for (int i = 0; i < 4; i++) m.wheel[i].create(wheel[i].v.data(), (int)wheel[i].v.size());
    m.hasWheels = wheelsOk;
    m.hasLamps = !m.lamps.empty();
    m.tris = (int)faces.size();
    m.lo = place(lo); m.hi = place(hi);
    float x0 = (lo.x - xc) * sx, x1 = (hi.x - xc) * sx;
    m.lo.x = x0; m.hi.x = x1;
    logMsg("Auto-Modell %s: %d Dreiecke, %.2f x %.2f x %.2f m, Raeder: %s, Lack: %s, Leuchten: %d", m.name.c_str(), (int)faces.size(), x1 - x0, m.hi.y - m.lo.y, m.hi.z - m.lo.z,
           m.hasWheels ? "ja" : "nein", m.hasPaint ? "ja" : "nein", (int)m.lamps.size());
    return true;
}

// ---------- glTF-Fahrzeuge (assets/cars/*.glb|.gltf, assets/bikes/*.glb|.gltf) ----------
// Teile werden ueber Knoten-, Mesh- und Materialnamen erkannt (Rad vorn links, Lack, Glas, Leuchten); wo Namen fehlen, ueber die Lage.
// Optionale Begleitdatei <name>.json neben dem Modell:
//   {"length": 4.6, "forward": "+z", "paint": "Materialname", "kind": 1, "rider": true, "credit": "Autor, Lizenz, Quelle"}
nlohmann::json sidecarOf(const std::string& modelPath) {
    std::string p = modelPath.substr(0, modelPath.find_last_of('.')) + ".json";
    FILE* f = fopen(p.c_str(), "rb");
    if (!f) return nlohmann::json::object();
    std::string s;
    char b[4096];
    size_t n;
    while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n);
    fclose(f);
    nlohmann::json j = nlohmann::json::parse(s, nullptr, false);
    return j.is_object() ? j : nlohmann::json::object();
}
std::vector<std::string> splitWords(const std::string& s) {
    // trennt an Sonderzeichen und an CamelCase-Grenzen: "WheelFrontL" -> wheel front l, "LBrakePad" -> l brake pad
    std::vector<std::string> out;
    std::string cur;
    for (size_t i = 0; i < s.size(); i++) {
        unsigned char ch = (unsigned char)s[i];
        if (!isalnum(ch)) { if (!cur.empty()) { out.push_back(cur); cur.clear(); } continue; }
        if (!cur.empty() && isupper(ch)) {
            unsigned char pv = (unsigned char)s[i - 1], nx = i + 1 < s.size() ? (unsigned char)s[i + 1] : 0;
            if (islower(pv) || isdigit(pv) || (isupper(pv) && islower(nx))) { out.push_back(cur); cur.clear(); }
        }
        cur += (char)tolower(ch);
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}
bool hasWord(const std::vector<std::string>& w, std::initializer_list<const char*> l) {
    for (const auto& x : w) for (const char* y : l) if (x == y) return true;
    return false;
}
bool hasSub(const std::string& s, std::initializer_list<const char*> l) {
    for (const char* y : l) if (s.find(y) != std::string::npos) return true;
    return false;
}
// Radecke aus Woertern: fl/fr/rl/rr, front/rear/left/right (auch deutsch). -1 = unbekannt
int cornerOfWords(const std::vector<std::string>& w) {
    for (const auto& x : w) {
        if (x == "fl" || x == "lf") return 0;
        if (x == "fr" || x == "rf") return 1;
        if (x == "rl" || x == "lr" || x == "bl" || x == "lb") return 2;
        if (x == "rr" || x == "br" || x == "rb") return 3;
    }
    bool fr = hasWord(w, {"front", "vorne", "vorn", "vl", "vr"}), bk = hasWord(w, {"rear", "back", "hinten", "hl", "hr"});
    bool lf = hasWord(w, {"left", "links", "l", "vl", "hl"}), rt = hasWord(w, {"right", "rechts", "r", "vr", "hr"});
    if (fr == bk || lf == rt) return -1;
    return (fr ? 0 : 2) + (lf ? 0 : 1);
}
struct PrimCls { std::string all; std::vector<std::string> w; int corner = -1; bool wheelish = false, glass = false, lamp = false, paintName = false, fork = false; int axle = -1; int lampKind = 0; };
// Begleitdatei: "wheels": ["teilname", ...] (Teilstrings, zaehlen als Rad), "lamps": {"materialname": Art} (1 Brems/Rueck, 2 Blinker, 3 weiss, 4 Scheinwerfer)
PrimCls classifyPrim(const glb::Model& M, const glb::Prim& P, const nlohmann::json& sc) {
    PrimCls c;
    const glb::Material* mt = P.mat >= 0 && P.mat < (int)M.mats.size() ? &M.mats[P.mat] : nullptr;
    std::string matName = mt ? lower(mt->name) : "";
    if (sc.contains("lamps") && sc["lamps"].is_object())
        for (auto it = sc["lamps"].begin(); it != sc["lamps"].end(); ++it)
            if (lower(it.key()) == matName && it.value().is_number()) c.lampKind = clampv(it.value().get<int>(), 1, 4);
    for (const auto& n : P.names) { c.all += lower(n); c.all += ' '; }
    c.all += matName;
    for (const auto& n : P.names) { auto w = splitWords(n); c.w.insert(c.w.end(), w.begin(), w.end()); }   // Original-Schreibweise (CamelCase)
    if (mt) { auto w = splitWords(mt->name); c.w.insert(c.w.end(), w.begin(), w.end()); }
    c.wheelish = (hasSub(c.all, {"wheel", "tire", "tyre", "reifen", "felge", "hubcap", "spoke"}) || hasWord(c.w, {"rim", "rims"})) &&
                 !hasSub(c.all, {"steering", "lenkrad", "spare", "arch", "wheelhouse", "wheel_house", "wheelwell", "mudguard", "fender"});
    if (sc.contains("wheels") && sc["wheels"].is_array())
        for (const auto& w : sc["wheels"]) if (w.is_string() && c.all.find(lower(w.get<std::string>())) != std::string::npos) c.wheelish = true;
    if (c.wheelish) {
        for (const auto& n : P.names) { int k = wheelCorner(n); if (k >= 0) { c.corner = k; break; } }
        if (c.corner < 0) c.corner = cornerOfWords(c.w);
        if (hasWord(c.w, {"front", "vorne", "vorn", "f"})) c.axle = 0;
        else if (hasWord(c.w, {"rear", "back", "hinten", "r", "b"})) c.axle = 1;
    }
    float emis = mt ? std::max(mt->emissive[0], std::max(mt->emissive[1], mt->emissive[2])) : 0.0f;
    bool lightName = hasSub(c.all, {"headlight", "head_light", "taillight", "tail_light", "brakelight", "brake_light", "indicator", "blinker", "turn_signal",
                                    "turnsignal", "scheinwerfer", "rueckleucht", "lamp", "stoplight", "stop_light", "reverse_light", "reverselight", "foglight",
                                    "fog_light", "drl", "running_light"});
    bool glassName = hasSub(c.all, {"glass", "window", "windshield", "windscreen", "scheibe", "glas"});
    bool clear = mt && (mt->transmission || (mt->alphaMode == 2 && mt->base[3] < 0.95f));
    bool inside = hasSub(c.all, {"interior", "dashboard", "cockpit", "innenraum"});   // leuchtende Anzeigen im Innenraum sind keine Fahrzeugleuchten
    // Leuchte: leuchtet selbst, Lichtname am Glas/Streuscheibe, oder das Material selbst ist nach einer Leuchte benannt ("lights glass", "turn_signal")
    bool matLight = hasSub(matName, {"headlight", "taillight", "tail_light", "brake", "indicator", "blinker", "signal", "stoplight", "reverse", "drl", "foglight"}) ||
                    (hasWord(splitWords(matName), {"light", "lights", "lamp", "lamps"}) && glassName);
    c.lamp = c.lampKind > 0 || (!c.wheelish && !inside && (emis > 0.05f || matLight || (lightName && (glassName || clear || hasSub(c.all, {"lens", "bulb", "led", "emiss"})))));
    c.glass = !c.wheelish && !c.lamp && (clear || glassName);
    c.paintName = !c.wheelish && !c.glass && !c.lamp && (hasSub(matName, {"paint", "lack", "bodycolor", "body_color", "carpaint"}) || hasWord(splitWords(matName), {"body"}));
    c.fork = hasSub(c.all, {"fork", "handlebar", "handle_bar", "steer", "lenker", "gabel", "grip"});
    return c;
}
// Oberflaeche fuer den Fahrzeug-Shader (FLAG_PBR): Metallanteil, Rauheit, Klarlack. Aus den glTF-Werten, sonst nach Material-/Teilnamen
struct MatP {
    float v[3] = {0, 0.5f, 0};
    bool operator==(const MatP& o) const { return std::fabs(v[0] - o.v[0]) < 0.02f && std::fabs(v[1] - o.v[1]) < 0.02f && std::fabs(v[2] - o.v[2]) < 0.02f; }
};
MatP surfaceParams(const PrimCls& C, const glb::Material* mt, bool paint, bool glass) {
    MatP p;
    auto set = [&](float m, float r, float c) { p.v[0] = m; p.v[1] = r; p.v[2] = c; };
    const std::string& n = C.all;
    if (glass) { set(0, 0.03f, 1); return p; }
    if (paint) {   // Autolack: leicht metallisch, Klarlack obenauf
        float r = mt && !mt->mrTexture ? clampv(mt->roughness, 0.12f, 0.45f) : 0.30f;
        set(0.30f, r, mt && mt->clearcoat > 0 ? std::min(1.0f, mt->clearcoat) : 1.0f);
        return p;
    }
    if (C.lamp || hasSub(n, {"lens", "headlight", "taillight", "reflector"})) { set(0, 0.06f, 1); return p; }
    if (hasSub(n, {"tire", "tyre", "rubber", "reifen", "tread", "gummi"})) { set(0, 0.88f, 0); return p; }
    if (hasSub(n, {"chrome", "chrom", "mirror", "spiegel", "blesk"})) { set(1, hasSub(n, {"scuff"}) ? 0.34f : 0.17f, 0); return p; }   // nicht spiegelglatt: sonst flimmernde, unecht helle Kanten (Mazda-Felgen, Zierleisten)
    if (hasSub(n, {"alu", "steel", "stahl", "metal", "felge", "disc", "exhaust", "auspuff"}) || hasWord(C.w, {"rim", "rims", "rim1", "rim2"})) { set(1, hasSub(n, {"scuff", "brushed", "black"}) ? 0.38f : 0.22f, 0); return p; }
    if (hasSub(n, {"leather", "fabric", "seat", "interior", "carpet", "floormat", "leder", "stoff"})) { set(0, 0.82f, 0); return p; }
    if (hasSub(n, {"plastic", "kunststoff", "trim", "grill", "gasket", "rubber"})) { set(0, 0.55f, 0.1f); return p; }
    if (mt && !mt->mrTexture) { set(clampv(mt->metallic, 0.0f, 1.0f), clampv(mt->roughness, 0.05f, 1.0f), clampv(mt->clearcoat, 0.0f, 1.0f)); return p; }
    set(0, 0.6f, 0.05f);
    return p;
}
// Mittelwert eines Bildes (fuer die Grundfarbe texturierter Materialien)
Vec3 imageAvg(const glb::Image& im) {
    if (im.w <= 0) return {1, 1, 1};
    double s[3] = {0, 0, 0};
    size_t n = (size_t)im.w * im.h, step = std::max<size_t>(1, n / 4096), cnt = 0;
    for (size_t i = 0; i < n; i += step, cnt++) for (int c = 0; c < 3; c++) s[c] += im.rgba[i * 4 + c];
    return {(float)(s[0] / cnt / 255.0), (float)(s[1] / cnt / 255.0), (float)(s[2] / cnt / 255.0)};
}
Vec3 sampleImage(const glb::Image& im, float u, float v) {
    if (im.w <= 0) return {1, 1, 1};
    int x = clampv((int)std::floor((u - std::floor(u)) * im.w), 0, im.w - 1), y = clampv((int)std::floor((v - std::floor(v)) * im.h), 0, im.h - 1);
    const uint8_t* p = &im.rgba[((size_t)y * im.w + x) * 4];
    return {p[0] / 255.0f, p[1] / 255.0f, p[2] / 255.0f};
}
GLuint glTex(const glb::Image& im) {
    if (im.w <= 0) return 0;
    GLuint t = gfxTexture(im.rgba.data(), im.w, im.h, 4, true);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    return t;
}
// Fahrtrichtung im Modell: aus den Raedern (vorn - hinten), sonst laengste waagrechte Achse (+ nach glTF-Konvention); "forward" in der Begleitdatei gewinnt
Vec3 modelForward(const glb::Model& M, const std::vector<PrimCls>& cls, const nlohmann::json& sc) {
    std::string fw = sc.value("forward", "");
    if (fw == "+z") return {0, 0, 1};
    if (fw == "-z") return {0, 0, -1};
    if (fw == "+x") return {1, 0, 0};
    if (fw == "-x") return {-1, 0, 0};
    Vec3 fs{}, bs{};
    int nf = 0, nb = 0;
    Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
    for (size_t i = 0; i < M.prims.size(); i++) {
        const glb::Prim& P = M.prims[i];
        Vec3 c{};
        for (const Vec3& p : P.p) {
            c += p;
            lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
            hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
        }
        c = c * (1.0f / std::max<size_t>(1, P.p.size()));
        bool front = cls[i].corner == 0 || cls[i].corner == 1 || (cls[i].corner < 0 && cls[i].axle == 0);
        bool rear = cls[i].corner == 2 || cls[i].corner == 3 || (cls[i].corner < 0 && cls[i].axle == 1);
        if (cls[i].wheelish && front) { fs += c; nf++; }
        if (cls[i].wheelish && rear) { bs += c; nb++; }
    }
    if (nf && nb) {
        Vec3 d = fs * (1.0f / nf) - bs * (1.0f / nb);
        d.y = 0;
        if (length(d) > 1e-4f) return normalize(d);
    }
    return (hi.z - lo.z) >= (hi.x - lo.x) ? Vec3{0, 0, 1} : Vec3{1, 0, 0};
}

// Detailstufe: Eckpunkte in Wuerfeln der Kantenlaenge cell zusammenfassen, zusammengefallene Dreiecke weglassen.
// Lage und Normale = Mittel des Wuerfels, Texturkoordinaten und Farbe bleiben je Eckpunkt (Textur verrutscht kaum).
std::vector<Vertex> decimate(const std::vector<Vertex>& in, float cell) {
    struct Cl { double p[3] = {0, 0, 0}, n[3] = {0, 0, 0}; int cnt = 0; };
    std::unordered_map<uint64_t, int> idx;
    std::vector<Cl> cl;
    std::vector<int> map(in.size());
    for (size_t i = 0; i < in.size(); i++) {
        auto q = [&](float v) { return (uint64_t)((int64_t)std::floor(v / cell) + (1 << 20)) & 0x1FFFFF; };
        uint64_t key = q(in[i].p[0]) | (q(in[i].p[1]) << 21) | (q(in[i].p[2]) << 42);
        auto it = idx.find(key);
        int id;
        if (it == idx.end()) { id = (int)cl.size(); idx.emplace(key, id); cl.emplace_back(); } else id = it->second;
        Cl& c = cl[id];
        for (int k = 0; k < 3; k++) { c.p[k] += in[i].p[k]; c.n[k] += in[i].n[k]; }
        c.cnt++;
        map[i] = id;
    }
    std::vector<Vertex> out;
    out.reserve(in.size() / 3);
    for (size_t i = 0; i + 2 < in.size(); i += 3) {
        int a = map[i], b = map[i + 1], c = map[i + 2];
        if (a == b || b == c || a == c) continue;
        for (int k = 0; k < 3; k++) {
            const Cl& C = cl[map[i + k]];
            Vertex v = in[i + k];
            Vec3 nn = normalize(Vec3{(float)C.n[0], (float)C.n[1], (float)C.n[2]});
            for (int j = 0; j < 3; j++) v.p[j] = (float)(C.p[j] / C.cnt);
            v.n[0] = nn.x; v.n[1] = nn.y; v.n[2] = nn.z;
            out.push_back(v);
        }
    }
    return out;
}

bool loadGlbCar(ObjCar& m) {
    glb::Model M;
    std::string err;
    if (!glb::load(m.file, M, err)) { logMsg("Auto-Modell %s: %s", m.file.c_str(), err.c_str()); return false; }
    nlohmann::json sc = sidecarOf(m.file);
    std::vector<PrimCls> cls;
    for (const glb::Prim& P : M.prims) cls.push_back(classifyPrim(M, P, sc));
    Vec3 F = modelForward(M, cls, sc), R = cross(F, Vec3{0, 1, 0});
    auto toCar = [&](Vec3 p) { return Vec3{dot(p, R), p.y, -dot(p, F)}; };
    Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
    for (const glb::Prim& P : M.prims)
        for (const Vec3& p : P.p) { Vec3 c = toCar(p); lo = {std::min(lo.x, c.x), std::min(lo.y, c.y), std::min(lo.z, c.z)}; hi = {std::max(hi.x, c.x), std::max(hi.y, c.y), std::max(hi.z, c.z)}; }
    float L = sc.value("length", targetLength(m.name));
    float s = L / std::max(0.01f, hi.z - lo.z);   // echte Proportionen: gleichmaessig skalieren
    float zc = (lo.z + hi.z) * 0.5f, xc = (lo.x + hi.x) * 0.5f;
    auto place = [&](Vec3 c) { return Vec3{(c.x - xc) * s, (c.y - lo.y) * s - 0.525f, (c.z - zc) * s + 0.14f}; };

    // Effektive Farbe je Material (Faktor * Bildmittel) und Flaechen fuer die Lackwahl
    std::vector<Vec3> matCol(M.mats.size(), Vec3{1, 1, 1});
    for (size_t i = 0; i < M.mats.size(); i++) {
        const glb::Material& mt = M.mats[i];
        Vec3 a = mt.image >= 0 ? imageAvg(M.images[mt.image]) : Vec3{1, 1, 1};
        matCol[i] = {mt.base[0] * a.x, mt.base[1] * a.y, mt.base[2] * a.z};
    }
    std::vector<double> matArea(M.mats.size() + 1, 0.0);
    for (size_t i = 0; i < M.prims.size(); i++) {
        const glb::Prim& P = M.prims[i];
        if (cls[i].wheelish || cls[i].glass || cls[i].lamp) continue;
        for (size_t t = 0; t + 2 < P.idx.size(); t += 3)
            matArea[P.mat + 1] += length(cross(P.p[P.idx[t + 1]] - P.p[P.idx[t]], P.p[P.idx[t + 2]] - P.p[P.idx[t]])) * 0.5;
    }
    // Lack: Materialname (Begleitdatei "paint", sonst ...paint/lack/body), sonst das groesste deutlich farbige Material
    std::vector<char> isPaintMat(M.mats.size(), 0);
    std::string paintSel = lower(sc.value("paint", ""));
    bool anyPaint = false;
    for (int pass = 0; pass < 2 && !anyPaint && !paintSel.empty(); pass++)   // erst exakter Name, sonst Teilstring
        for (size_t i = 0; i < M.mats.size(); i++) {
            std::string mn = lower(M.mats[i].name);
            if (pass == 0 ? mn == paintSel : mn.find(paintSel) != std::string::npos) { isPaintMat[i] = 1; anyPaint = true; }
        }
    if (!anyPaint && paintSel.empty())
        for (size_t i = 0; i < M.prims.size(); i++) if (cls[i].paintName && M.prims[i].mat >= 0) { isPaintMat[M.prims[i].mat] = 1; anyPaint = true; }
    if (!anyPaint && paintSel.empty()) {
        int best = -1;
        for (size_t i = 0; i < M.mats.size(); i++) {
            Color c{(uint8_t)clampv(matCol[i].x * 255, 0.0f, 255.0f), (uint8_t)clampv(matCol[i].y * 255, 0.0f, 255.0f), (uint8_t)clampv(matCol[i].z * 255, 0.0f, 255.0f), 255};
            float h, sa, va;
            rgbToHsv(c, h, sa, va);
            if (sa > 0.3f && va > 0.2f && (best < 0 || matArea[i + 1] > matArea[best + 1])) best = (int)i;
        }
        if (best >= 0) { isPaintMat[best] = 1; anyPaint = true; }
    }
    if (anyPaint) {
        double sr = 0, sg = 0, sb = 0, sw = 0;
        for (size_t i = 0; i < M.mats.size(); i++) if (isPaintMat[i]) { double a = matArea[i + 1] + 1e-6; sr += matCol[i].x * a; sg += matCol[i].y * a; sb += matCol[i].z * a; sw += a; }
        m.ref = Color{(uint8_t)clampv((float)(sr / sw) * 255.0f, 0.0f, 255.0f), (uint8_t)clampv((float)(sg / sw) * 255.0f, 0.0f, 255.0f), (uint8_t)clampv((float)(sb / sw) * 255.0f, 0.0f, 255.0f), 255};
        m.hasPaint = true;
    }

    // Raeder: benannte Ecke, sonst je Dreieck nach Lage (vorn/hinten, links/rechts um die Mitte aller Radteile)
    Vec3 wsum{};
    double wn = 0;
    for (size_t i = 0; i < M.prims.size(); i++) if (cls[i].wheelish) for (const Vec3& p : M.prims[i].p) { wsum += toCar(p); wn++; }
    Vec3 wmid = wn > 0 ? wsum * (float)(1.0 / wn) : Vec3{xc, 0, zc};
    auto triCorner = [&](size_t pi, Vec3 cc) {
        if (cls[pi].corner >= 0) return cls[pi].corner;
        bool front = cls[pi].axle == 0 ? true : (cls[pi].axle == 1 ? false : cc.z < wmid.z);
        return (front ? 0 : 2) + (cc.x < wmid.x ? 0 : 1);
    };
    Vec3 wlo[4], whi[4];
    bool wany[4] = {false, false, false, false};
    for (int i = 0; i < 4; i++) { wlo[i] = {1e9f, 1e9f, 1e9f}; whi[i] = {-1e9f, -1e9f, -1e9f}; }
    for (size_t pi = 0; pi < M.prims.size(); pi++) {
        if (!cls[pi].wheelish) continue;
        const glb::Prim& P = M.prims[pi];
        for (size_t t = 0; t + 2 < P.idx.size(); t += 3) {
            Vec3 a = toCar(P.p[P.idx[t]]), b = toCar(P.p[P.idx[t + 1]]), c = toCar(P.p[P.idx[t + 2]]);
            int k = triCorner(pi, (a + b + c) * (1.0f / 3));
            wany[k] = true;
            for (Vec3 q : {a, b, c}) { wlo[k] = {std::min(wlo[k].x, q.x), std::min(wlo[k].y, q.y), std::min(wlo[k].z, q.z)}; whi[k] = {std::max(whi[k].x, q.x), std::max(whi[k].y, q.y), std::max(whi[k].z, q.z)}; }
        }
    }
    bool wheelsOk = wany[0] && wany[1] && wany[2] && wany[3];
    if (wheelsOk) for (int i = 0; i < 4; i++) m.wc[i] = place((wlo[i] + whi[i]) * 0.5f);

    // Teile bauen: gruppiert nach (Klasse, Rad, Bild, Alpha-Test)
    std::vector<GLuint> texOf(M.images.size(), 0);
    struct Key { int cls, wheel, img; bool at; MatP mp; };
    std::vector<Key> keys;
    std::vector<std::vector<Vertex>> verts;
    auto bucket = [&](Key k) -> std::vector<Vertex>& {
        for (size_t i = 0; i < keys.size(); i++) if (keys[i].cls == k.cls && keys[i].wheel == k.wheel && keys[i].img == k.img && keys[i].at == k.at && keys[i].mp == k.mp) return verts[i];
        keys.push_back(k); verts.emplace_back();
        return verts.back();
    };
    m.lamps.clear();
    m.surf.clear();
    Vec3 plo{1e9f, 1e9f, 1e9f}, phi{-1e9f, -1e9f, -1e9f};
    size_t tris = 0;
    for (size_t pi = 0; pi < M.prims.size(); pi++) {
        const glb::Prim& P = M.prims[pi];
        const PrimCls& C = cls[pi];
        const glb::Material* mt = P.mat >= 0 && P.mat < (int)M.mats.size() ? &M.mats[P.mat] : nullptr;
        int img = mt && !P.uv.empty() ? mt->image : -1;
        bool paint = mt && isPaintMat[P.mat] && !C.wheelish && !C.glass && !C.lamp;
        int klass = C.glass ? 2 : (paint ? 1 : 0);
        float br = mt ? mt->base[0] : 0.8f, bg = mt ? mt->base[1] : 0.8f, bb = mt ? mt->base[2] : 0.8f, ba = mt ? mt->base[3] : 1.0f;
        Color col{(uint8_t)clampv(br * 255, 0.0f, 255.0f), (uint8_t)clampv(bg * 255, 0.0f, 255.0f), (uint8_t)clampv(bb * 255, 0.0f, 255.0f), 255};
        if (paint) col = Color{(uint8_t)std::min(255.0f, col.r / (m.ref.r * 1.4f + 1.0f) * 255.0f), (uint8_t)std::min(255.0f, col.g / (m.ref.g * 1.4f + 1.0f) * 255.0f),
                               (uint8_t)std::min(255.0f, col.b / (m.ref.b * 1.4f + 1.0f) * 255.0f), 255};
        if (C.glass) col.a = (uint8_t)clampv(std::min(ba, 0.5f) * 255.0f, 70.0f, 140.0f);
        bool at = mt && mt->alphaMode == 1;
        MatP mp = surfaceParams(C, mt, paint, C.glass);
        for (size_t t = 0; t + 2 < P.idx.size(); t += 3) {
            uint32_t ix[3] = {P.idx[t], P.idx[t + 1], P.idx[t + 2]};
            Vec3 cc[3], pp[3];
            for (int q = 0; q < 3; q++) { cc[q] = toCar(P.p[ix[q]]); pp[q] = place(cc[q]); }
            Vec3 flat = normalize(cross(pp[1] - pp[0], pp[2] - pp[0]));
            tris++;
            if (C.lamp) {
                LampTri lt;
                for (int q = 0; q < 3; q++) lt.p[q] = pp[q];
                lt.n = flat;
                lt.x = (pp[0].x + pp[1].x + pp[2].x) / 3; lt.z = (pp[0].z + pp[1].z + pp[2].z) / 3;
                int lk = C.lampKind > 0 ? C.lampKind : lampKind(C.all);
                if (C.lampKind == 0 && (lk == 0 || lk == 3)) {   // nach Farbe: rot = Brems-/Ruecklicht, orange = Blinker, sonst weiss (vorn Scheinwerfer)
                    Vec3 cl{br, bg, bb};
                    if (img >= 0) { Vec3 sm = sampleImage(M.images[img], (P.uv[ix[0] * 2] + P.uv[ix[1] * 2] + P.uv[ix[2] * 2]) / 3, (P.uv[ix[0] * 2 + 1] + P.uv[ix[1] * 2 + 1] + P.uv[ix[2] * 2 + 1]) / 3); cl = {cl.x * sm.x, cl.y * sm.y, cl.z * sm.z}; }
                    if (mt) cl += Vec3{mt->emissive[0], mt->emissive[1], mt->emissive[2]};
                    if (hasSub(C.all, {"indicator", "blinker", "turn", "signal"}) || (cl.x > 0.4f && cl.y > cl.x * 0.35f && cl.y < cl.x * 0.85f && cl.z < cl.x * 0.35f)) lk = 2;
                    else if (hasSub(C.all, {"brake", "tail", "rear", "rueck", "stop", "red"}) || (cl.x > cl.y * 1.6f && cl.x > cl.z * 1.6f)) lk = 1;
                    else lk = lt.z < 0.14f ? 4 : 3;
                }
                lt.kind = lk;
                m.lamps.push_back(lt);
                continue;
            }
            int wheel = -1;
            if (C.wheelish && wheelsOk) wheel = triCorner(pi, (cc[0] + cc[1] + cc[2]) * (1.0f / 3));
            std::vector<Vertex>& dst = bucket({klass, wheel, img, at, mp});
            for (int q = 0; q < 3; q++) {
                Vec3 nn = P.n.empty() ? flat : normalize(toCar(P.n[ix[q]]));
                float u = img >= 0 ? P.uv[ix[q] * 2] : 0.0f, v = img >= 0 ? P.uv[ix[q] * 2 + 1] : 0.0f;
                dst.push_back({{pp[q].x, pp[q].y, pp[q].z}, {nn.x, nn.y, nn.z}, {u, v}, col});
                plo = {std::min(plo.x, pp[q].x), std::min(plo.y, pp[q].y), std::min(plo.z, pp[q].z)};
                phi = {std::max(phi.x, pp[q].x), std::max(phi.y, pp[q].y), std::max(phi.z, pp[q].z)};
                if (klass != 2 && wheel < 0) m.surf.push_back(pp[q]);
            }
        }
    }
    for (size_t i = 0; i < keys.size(); i++) {
        if (verts[i].empty()) continue;
        ObjCar::TexPart tp;
        tp.mesh.create(verts[i].data(), (int)verts[i].size());
        for (int l = 0; l < 2; l++) {   // Detailstufen fuer entfernte Autos (Verkehr)
            std::vector<Vertex> d = decimate(verts[i], l == 0 ? 0.035f : 0.10f);
            if (!d.empty()) tp.lod[l].create(d.data(), (int)d.size());
        }
        if (keys[i].img >= 0) { if (!texOf[keys[i].img]) texOf[keys[i].img] = glTex(M.images[keys[i].img]); tp.tex = texOf[keys[i].img]; }
        tp.cls = keys[i].cls; tp.wheel = keys[i].wheel; tp.atest = keys[i].at;
        for (int q = 0; q < 3; q++) tp.mat[q] = keys[i].mp.v[q];
        m.parts.push_back(std::move(tp));
    }
    m.hasWheels = wheelsOk;
    m.hasLamps = !m.lamps.empty();
    m.tris = (int)tris;
    m.lo = plo; m.hi = phi;
    {   // Insassen: Dachhoehe ueber dem Fahrersitz (hoechster Karosseriepunkt dort); der Kopf (Oberkante ca. 0,92) bleibt 6 cm darunter
        float roof = -1e9f;
        for (const Vec3& p : m.surf) if (std::fabs(p.x + 0.38f) < 0.25f && std::fabs(p.z - 0.31f) < 0.35f) roof = std::max(roof, p.y);
        if (roof > -1e8f) m.occScale = clampv((roof - 0.06f - m.occBase) / (0.92f - m.occBase), 0.6f, 1.0f);
    }
    std::string credit = sc.value("credit", "");
    logMsg("Auto-Modell %s (glTF): %d Dreiecke, %d Teile, %d Texturen, %.2f x %.2f x %.2f m, Raeder: %s, Lack: %s, Leuchten: %d%s%s", m.name.c_str(), (int)tris,
           (int)m.parts.size(), (int)M.images.size(), phi.x - plo.x, phi.y - plo.y, phi.z - plo.z, wheelsOk ? "ja" : "nein", m.hasPaint ? "ja" : "nein", (int)m.lamps.size(),
           credit.empty() ? "" : " - ", credit.c_str());
    return !m.parts.empty();
}

ObjCar* objCarAt(int i) {
    if (i < 0 || i >= (int)objCars.size()) return nullptr;
    ObjCar& m = objCars[i];
    if (!m.tried) {
        m.tried = true;
        std::string ext = lower(std::filesystem::path(m.file).extension().string());
        m.ok = (ext == ".glb" || ext == ".gltf") ? loadGlbCar(m) : loadObjCar(m);
        if (!m.ok) logMsg("Auto-Modell %s konnte nicht geladen werden", m.name.c_str());
    }
    return m.ok ? &m : nullptr;
}

// Modelldateien eines Ordners: Name -> Pfad (glTF vor .obj, wenn es beide gibt). glTF darf auch in einem eigenen Unterordner liegen
// (assets/cars/<name>/scene.gltf, wie aus Sketchfab entpackt); der Name ist dann der Ordnername.
std::vector<std::pair<std::string, std::string>> scanModels(const char* dir, bool withObj) {
    std::vector<std::pair<std::string, std::string>> out;
    std::error_code ec;
    auto add = [&](const std::string& name, const std::string& path, bool gl) {
        for (auto& o : out) if (o.first == name) { if (gl) o.second = path; return; }
        out.push_back({name, path});
    };
    for (auto& e : std::filesystem::directory_iterator(dir, ec)) {
        std::string ext = lower(e.path().extension().string());
        if (e.is_regular_file(ec)) {
            if (ext == ".glb" || ext == ".gltf") add(e.path().stem().string(), e.path().generic_string(), true);
            else if (withObj && ext == ".obj") add(e.path().stem().string(), e.path().generic_string(), false);
        } else if (e.is_directory(ec)) {
            for (auto& f : std::filesystem::directory_iterator(e.path(), ec)) {
                std::string fx = lower(f.path().extension().string());
                if (fx == ".glb" || fx == ".gltf") { add(e.path().filename().string(), f.path().generic_string(), true); break; }
            }
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

void scanCars() {
    objCars.clear();
    for (auto& nm : scanModels("assets/cars", true)) { ObjCar c; c.name = nm.first; c.file = nm.second; objCars.push_back(std::move(c)); }
    carModelSel = -1;
    if (cfg.carModel == "builtin") return;
    for (int i = 0; i < (int)objCars.size(); i++) if (objCars[i].name == cfg.carModel) carModelSel = i;
    if (carModelSel < 0 && !objCars.empty()) carModelSel = 0;
}

// ---------- glTF-Zweiraeder (assets/bikes): Moped (kind 1) und Motorrad (kind 2) ----------
// Koordinaten wie das selbst gebaute Moped: vorwaerts -z, Boden y = -0.525, Mitte zwischen den Raedern bei z = 0.
struct GlbBike {
    std::string name, file;
    int kind = 2;
    bool tried = false, ok = false, rider = true, hasPaint = false, wheelsOk = false;
    struct Part { Mesh mesh; GLuint tex = 0; int role = 0; bool paint = false, glass = false, atest = false; float mat[3] = {0, 0.5f, 0}; };   // role: 0 Rahmen, 1 Lenkung, 2 Vorderrad, 3 Hinterrad
    std::vector<Part> parts;
    std::vector<LampTri> lamps[2];   // [0] am Rahmen, [1] an der Lenkung
    std::vector<LampSpot> spots[2];  // Lichtschein dazu
    Vec3 wF{0, -0.223f, -0.64f}, wR{0, -0.223f, 0.64f};
    float pivotZ = -0.52f;
    Vec3 lo, hi, forkLo, forkHi;
    Color ref{200, 30, 40, 255};
};
std::vector<GlbBike> glbBikes;

bool loadGlbBike(GlbBike& b) {
    glb::Model M;
    std::string err;
    if (!glb::load(b.file, M, err)) { logMsg("Zweirad-Modell %s: %s", b.file.c_str(), err.c_str()); return false; }
    nlohmann::json sc = sidecarOf(b.file);
    b.rider = sc.value("rider", true);
    std::vector<PrimCls> cls;
    for (const glb::Prim& P : M.prims) cls.push_back(classifyPrim(M, P, sc));
    Vec3 F = modelForward(M, cls, sc), R = cross(F, Vec3{0, 1, 0});
    auto toB = [&](Vec3 p) { return Vec3{dot(p, R), p.y, -dot(p, F)}; };
    Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
    for (const glb::Prim& P : M.prims)
        for (const Vec3& p : P.p) { Vec3 c = toB(p); lo = {std::min(lo.x, c.x), std::min(lo.y, c.y), std::min(lo.z, c.z)}; hi = {std::max(hi.x, c.x), std::max(hi.y, c.y), std::max(hi.z, c.z)}; }
    float L = sc.value("length", b.kind == 1 ? 1.85f : 2.10f);
    float s = L / std::max(0.01f, hi.z - lo.z), xc = (lo.x + hi.x) * 0.5f;
    // Rad je Dreieck: benannte Achse, sonst vordere/hintere Haelfte
    float zmid = (lo.z + hi.z) * 0.5f;
    auto wheelOf = [&](size_t pi, Vec3 cc) { if (cls[pi].axle == 0 || cls[pi].corner == 0 || cls[pi].corner == 1) return 2; if (cls[pi].axle == 1 || cls[pi].corner >= 2) return 3; return cc.z < zmid ? 2 : 3; };
    Vec3 wlo[2] = {{1e9f, 1e9f, 1e9f}, {1e9f, 1e9f, 1e9f}}, whi[2] = {{-1e9f, -1e9f, -1e9f}, {-1e9f, -1e9f, -1e9f}};
    bool wany[2] = {false, false};
    for (size_t pi = 0; pi < M.prims.size(); pi++) {
        if (!cls[pi].wheelish) continue;
        const glb::Prim& P = M.prims[pi];
        for (size_t t = 0; t + 2 < P.idx.size(); t += 3) {
            Vec3 a = toB(P.p[P.idx[t]]), c2 = toB(P.p[P.idx[t + 1]]), d = toB(P.p[P.idx[t + 2]]);
            int k = wheelOf(pi, (a + c2 + d) * (1.0f / 3)) - 2;
            wany[k] = true;
            for (Vec3 q : {a, c2, d}) { wlo[k] = {std::min(wlo[k].x, q.x), std::min(wlo[k].y, q.y), std::min(wlo[k].z, q.z)}; whi[k] = {std::max(whi[k].x, q.x), std::max(whi[k].y, q.y), std::max(whi[k].z, q.z)}; }
        }
    }
    b.wheelsOk = wany[0] && wany[1];
    float zc = b.wheelsOk ? ((wlo[0].z + whi[0].z) * 0.5f + (wlo[1].z + whi[1].z) * 0.5f) * 0.5f : zmid;
    auto place = [&](Vec3 c) { return Vec3{(c.x - xc) * s, (c.y - lo.y) * s - 0.525f, (c.z - zc) * s}; };
    if (b.wheelsOk) { b.wF = place((wlo[0] + whi[0]) * 0.5f); b.wR = place((wlo[1] + whi[1]) * 0.5f); }
    // Lack wie beim Auto: Name, sonst groesstes farbiges Material
    std::string paintSel = lower(sc.value("paint", ""));
    std::vector<char> isPaint(M.mats.size(), 0);
    bool anyPaint = false;
    for (int pass = 0; pass < 2 && !anyPaint && !paintSel.empty(); pass++)   // erst exakter Name, sonst Teilstring
        for (size_t i = 0; i < M.mats.size(); i++) {
            std::string mn = lower(M.mats[i].name);
            if (pass == 0 ? mn == paintSel : mn.find(paintSel) != std::string::npos) { isPaint[i] = 1; anyPaint = true; }
        }
    if (paintSel.empty()) for (size_t i = 0; i < M.prims.size(); i++) if (cls[i].paintName && M.prims[i].mat >= 0) { isPaint[M.prims[i].mat] = 1; anyPaint = true; }
    if (anyPaint) {
        Vec3 sum{};
        int n = 0;
        for (size_t i = 0; i < M.mats.size(); i++) if (isPaint[i]) { Vec3 a = M.mats[i].image >= 0 ? imageAvg(M.images[M.mats[i].image]) : Vec3{1, 1, 1}; sum += Vec3{M.mats[i].base[0] * a.x, M.mats[i].base[1] * a.y, M.mats[i].base[2] * a.z}; n++; }
        sum = sum * (1.0f / n);
        b.ref = Color{(uint8_t)clampv(sum.x * 255, 0.0f, 255.0f), (uint8_t)clampv(sum.y * 255, 0.0f, 255.0f), (uint8_t)clampv(sum.z * 255, 0.0f, 255.0f), 255};
        b.hasPaint = true;
    }
    std::vector<GLuint> texOf(M.images.size(), 0);
    struct Key { int role, img; bool paint, glass, at; MatP mp; };
    std::vector<Key> keys;
    std::vector<std::vector<Vertex>> verts;
    b.lo = {1e9f, 1e9f, 1e9f}; b.hi = {-1e9f, -1e9f, -1e9f}; b.forkLo = {1e9f, 1e9f, 1e9f}; b.forkHi = {-1e9f, -1e9f, -1e9f};
    for (size_t pi = 0; pi < M.prims.size(); pi++) {
        const glb::Prim& P = M.prims[pi];
        const PrimCls& C = cls[pi];
        const glb::Material* mt = P.mat >= 0 && P.mat < (int)M.mats.size() ? &M.mats[P.mat] : nullptr;
        int img = mt && !P.uv.empty() ? mt->image : -1;
        bool paint = mt && isPaint[P.mat] && !C.wheelish && !C.glass && !C.lamp;
        Color col{(uint8_t)clampv((mt ? mt->base[0] : 0.8f) * 255, 0.0f, 255.0f), (uint8_t)clampv((mt ? mt->base[1] : 0.8f) * 255, 0.0f, 255.0f), (uint8_t)clampv((mt ? mt->base[2] : 0.8f) * 255, 0.0f, 255.0f), 255};
        if (paint) col = Color{(uint8_t)std::min(255.0f, col.r / (b.ref.r + 1.0f) * 255.0f), (uint8_t)std::min(255.0f, col.g / (b.ref.g + 1.0f) * 255.0f), (uint8_t)std::min(255.0f, col.b / (b.ref.b + 1.0f) * 255.0f), 255};
        if (C.glass) col.a = 110;
        bool at = mt && mt->alphaMode == 1;
        MatP mp = surfaceParams(C, mt, paint, C.glass);
        for (size_t t = 0; t + 2 < P.idx.size(); t += 3) {
            uint32_t ix[3] = {P.idx[t], P.idx[t + 1], P.idx[t + 2]};
            Vec3 cc[3], pp[3];
            for (int q = 0; q < 3; q++) { cc[q] = toB(P.p[ix[q]]); pp[q] = place(cc[q]); }
            Vec3 flat = normalize(cross(pp[1] - pp[0], pp[2] - pp[0]));
            int role = C.wheelish && b.wheelsOk ? wheelOf(pi, (cc[0] + cc[1] + cc[2]) * (1.0f / 3)) : (C.fork ? 1 : 0);
            for (int q = 0; q < 3; q++) {
                b.lo = {std::min(b.lo.x, pp[q].x), std::min(b.lo.y, pp[q].y), std::min(b.lo.z, pp[q].z)};
                b.hi = {std::max(b.hi.x, pp[q].x), std::max(b.hi.y, pp[q].y), std::max(b.hi.z, pp[q].z)};
                if (role == 1) { b.forkLo = {std::min(b.forkLo.x, pp[q].x), std::min(b.forkLo.y, pp[q].y), std::min(b.forkLo.z, pp[q].z)}; b.forkHi = {std::max(b.forkHi.x, pp[q].x), std::max(b.forkHi.y, pp[q].y), std::max(b.forkHi.z, pp[q].z)}; }
            }
            if (C.lamp) {
                LampTri lt;
                for (int q = 0; q < 3; q++) lt.p[q] = pp[q];
                lt.n = flat;
                lt.x = (pp[0].x + pp[1].x + pp[2].x) / 3; lt.z = (pp[0].z + pp[1].z + pp[2].z) / 3;
                Vec3 cl{mt ? mt->base[0] + mt->emissive[0] : 1.0f, mt ? mt->base[1] + mt->emissive[1] : 1.0f, mt ? mt->base[2] + mt->emissive[2] : 1.0f};
                if (C.lampKind > 0) lt.kind = C.lampKind;
                else if (hasSub(C.all, {"indicator", "blinker", "turn", "signal"}) || (cl.x > 0.4f && cl.y > cl.x * 0.35f && cl.y < cl.x * 0.85f && cl.z < cl.x * 0.35f)) lt.kind = 2;
                else if (hasSub(C.all, {"brake", "tail", "rear", "rueck", "stop", "red"}) || (cl.x > cl.y * 1.6f && cl.x > cl.z * 1.6f) || lt.z > 0) lt.kind = 1;
                else lt.kind = 4;
                b.lamps[role == 1 ? 1 : 0].push_back(lt);
                continue;
            }
            size_t ki = keys.size();
            for (size_t i = 0; i < keys.size(); i++) if (keys[i].role == role && keys[i].img == img && keys[i].paint == paint && keys[i].glass == C.glass && keys[i].at == at && keys[i].mp == mp) { ki = i; break; }
            if (ki == keys.size()) { keys.push_back({role, img, paint, C.glass, at, mp}); verts.emplace_back(); }
            for (int q = 0; q < 3; q++) {
                Vec3 nn = P.n.empty() ? flat : normalize(toB(P.n[ix[q]]));
                float u = img >= 0 ? P.uv[ix[q] * 2] : 0.0f, v = img >= 0 ? P.uv[ix[q] * 2 + 1] : 0.0f;
                verts[ki].push_back({{pp[q].x, pp[q].y, pp[q].z}, {nn.x, nn.y, nn.z}, {u, v}, col});
            }
        }
    }
    // Lenkachse: senkrecht durch die Oberkante der Lenkung (ohne benannte Lenkung: knapp hinter dem Vorderrad)
    b.pivotZ = b.forkHi.z > b.forkLo.z ? b.forkLo.z + (b.forkHi.z - b.forkLo.z) * 0.6f : b.wF.z + 0.12f;
    for (int g = 0; g < 2; g++) b.spots[g] = spotsOf(b.lamps[g], 0.0f);
    if (b.lamps[0].empty() && b.lamps[1].empty()) {   // Ersatzleuchten wie beim Zeichnen: Scheinwerfer vorn an der Lenkung, Ruecklicht am Heck
        Vec3 fl = b.forkHi.z > b.forkLo.z ? b.forkLo : b.lo, fh = b.forkHi.z > b.forkLo.z ? b.forkHi : b.hi;
        b.spots[1].push_back({{0, fl.y + (fh.y - fl.y) * 0.62f, fl.z - 0.02f}, {0, 0, -1}, 0.1f, 4, false, 0});
        b.spots[0].push_back({{0, b.lo.y + (b.hi.y - b.lo.y) * 0.55f, b.hi.z + 0.02f}, {0, 0, 1}, 0.06f, 1, true, 0});
    }
    for (size_t i = 0; i < keys.size(); i++) {
        if (verts[i].empty()) continue;
        GlbBike::Part pt;
        pt.mesh.create(verts[i].data(), (int)verts[i].size());
        if (keys[i].img >= 0) { if (!texOf[keys[i].img]) texOf[keys[i].img] = glTex(M.images[keys[i].img]); pt.tex = texOf[keys[i].img]; }
        pt.role = keys[i].role; pt.paint = keys[i].paint; pt.glass = keys[i].glass; pt.atest = keys[i].at;
        for (int q = 0; q < 3; q++) pt.mat[q] = keys[i].mp.v[q];
        b.parts.push_back(std::move(pt));
    }
    std::string credit = sc.value("credit", "");
    logMsg("Zweirad-Modell %s (%s): %d Teile, Raeder: %s, Lack: %s, Leuchten: %d%s%s", b.name.c_str(), b.kind == 1 ? "Moped" : "Motorrad", (int)b.parts.size(),
           b.wheelsOk ? "ja" : "nein", b.hasPaint ? "ja" : "nein", (int)(b.lamps[0].size() + b.lamps[1].size()), credit.empty() ? "" : " - ", credit.c_str());
    return !b.parts.empty();
}
void scanBikes() {
    glbBikes.clear();
    for (auto& nm : scanModels("assets/bikes", false)) {
        GlbBike b;
        b.name = nm.first; b.file = nm.second;
        std::string n = lower(b.name);
        b.kind = sidecarOf(b.file).value("kind", hasSub(n, {"moped", "scooter", "roller", "vespa", "mofa", "50"}) ? 1 : 2);
        glbBikes.push_back(std::move(b));
    }
}
GlbBike* bikeFor(int kind) {
    for (GlbBike& b : glbBikes) {
        if (b.kind != kind) continue;
        if (!b.tried) { b.tried = true; b.ok = loadGlbBike(b); }
        if (b.ok) return &b;
    }
    return nullptr;
}
} // namespace

int carModelSel = -1;

// ---------- Motorklang je Fahrzeug ----------
// Voreinstellung nach Fahrzeugart/Modellname; die Begleitdatei des Modells kann alles ueberschreiben:
//   "sound": {"cylinders": 6, "diesel": false, "two_stroke": false, "boom": 110, "body": 300, "rasp": 800, "pipe": 0.9,
//             "muffler": 1.2, "volume": 1.0, "horn": [400, 500], "wav": "motor.wav", "wav_rpm": 2500}
// "wav" liegt neben der Modelldatei: eine Motoraufnahme als Schleife bei wav_rpm, ersetzt dann den synthetischen Motor.
static EngineSound presetSound(int kind, const std::string& nameIn) {
    EngineSound s;
    std::string n = lower(nameIn);
    auto set = [&](int cyl, bool diesel, float boom, float body, float rasp, float pipe, float muff, float vol, float h0, float h1) {
        s.cylinders = cyl; s.diesel = diesel; s.boomHz = boom; s.bodyHz = body; s.raspHz = rasp; s.pipe = pipe; s.muffler = muff; s.volume = vol; s.hornHz[0] = h0; s.hornHz[1] = h1;
    };
    if (kind == 1) { set(1, false, 190, 540, 1500, 0.45f, 1.9f, 0.85f, 520, 610); s.twoStroke = true; return s; }   // 50er Zweitakt-Moped: hell, knatternd
    if (kind == 2) { set(2, false, 105, 360, 1050, 0.70f, 1.6f, 1.05f, 470, 560); return s; }                     // 125er/Twin
    if (has(n, "delivery")) set(4, true, 72, 205, 480, 1.25f, 0.80f, 1.05f, 360, 430);                           // Transporter-Diesel
    else if (has(n, "suv-luxury")) set(8, false, 74, 210, 560, 1.15f, 0.90f, 1.05f, 390, 470);                   // V8
    else if (has(n, "suv")) set(4, true, 82, 225, 520, 1.10f, 0.85f, 1.0f, 400, 480);
    else if (has(n, "sports") || has(n, "concept")) set(6, false, 125, 340, 900, 0.80f, 1.45f, 1.1f, 440, 530); // Sportauspuff
    else if (has(n, "police")) set(6, false, 98, 280, 700, 0.95f, 1.15f, 1.0f, 420, 505);
    else if (has(n, "mazda")) set(4, false, 102, 285, 720, 1.0f, 1.10f, 0.95f, 410, 510);                         // 2,0-l-Vierzylinder
    return s;
}
EngineSound carSoundProfile(int kind) {
    static int lastKind = -9, lastSel = -9;
    static EngineSound cached;
    if (kind == lastKind && (kind != 0 || carModelSel == lastSel)) return cached;
    lastKind = kind; lastSel = carModelSel;
    std::string name, file;
    if (kind == 0 && carModelSel >= 0 && carModelSel < (int)objCars.size()) { name = objCars[carModelSel].name; file = objCars[carModelSel].file; }
    if (kind > 0) for (const GlbBike& b : glbBikes) if (b.kind == kind) { name = b.name; file = b.file; break; }
    EngineSound s = presetSound(kind, name);
    if (!file.empty()) {
        nlohmann::json sc = sidecarOf(file);
        if (sc.contains("sound") && sc["sound"].is_object()) {
            const nlohmann::json& j = sc["sound"];
            s.cylinders = clampv(j.value("cylinders", s.cylinders), 1, 8);
            s.diesel = j.value("diesel", s.diesel); s.twoStroke = j.value("two_stroke", s.twoStroke);
            s.boomHz = j.value("boom", s.boomHz); s.bodyHz = j.value("body", s.bodyHz); s.raspHz = j.value("rasp", s.raspHz);
            s.pipe = clampv(j.value("pipe", s.pipe), 0.2f, 4.0f); s.muffler = clampv(j.value("muffler", s.muffler), 0.3f, 4.0f);
            s.volume = clampv(j.value("volume", s.volume), 0.0f, 3.0f);
            if (j.contains("horn") && j["horn"].is_array() && j["horn"].size() == 2) { s.hornHz[0] = j["horn"][0].get<float>(); s.hornHz[1] = j["horn"][1].get<float>(); }
            if (j.contains("wav")) s.wav = std::filesystem::path(file).parent_path().generic_string() + "/" + j["wav"].get<std::string>();
            s.wavRpm = j.value("wav_rpm", s.wavRpm);
        }
    }
    logMsg("Motorklang: %s (%d Zyl.%s%s)%s", name.empty() ? (kind == 1 ? "Moped" : kind == 2 ? "Motorrad" : "Eigenbau") : name.c_str(), s.cylinders,
           s.twoStroke ? ", Zweitakt" : "", s.diesel ? ", Diesel" : "", s.wav.empty() ? "" : " mit Aufnahme");
    cached = s;
    return s;
}

int carModelCount() { return (int)objCars.size(); }
const std::string& carModelName(int i) { static const std::string builtin = "Eigenbau"; return i >= 0 && i < (int)objCars.size() ? objCars[i].name : builtin; }
int carModelFind(const std::string& name) { for (int i = 0; i < (int)objCars.size(); i++) if (objCars[i].name == name) return i; return -1; }
void carModelCycle() { carModelSel++; if (carModelSel >= (int)objCars.size()) carModelSel = -1; }

// ---------- Insassen: Fahrer (und Beifahrer) mit Kopf, Oberkoerper, Armen; wackeln mit der Fahrdynamik ----------
static Batch occB;
static void drawOccupants(const CarVisual& v, float base = 0.0f, float k = 1.0f) {   // k < 1: senkrecht gestaucht um base (flache Autos)
    if (!v.driver && !v.passenger) return;
    occB.clear();
    Color skin{232, 188, 158, 255}, hair{58, 40, 30, 255}, pants{40, 46, 66, 255};
    auto person = [&](float sx, Color shirt, float yaw, float pitch, bool hands) {
        float cx = sx + v.occX * 0.5f, cz = 0.33f + v.occZ * 0.5f;
        occB.box(I4, {sx, -0.03f, 0.30f}, {0.15f, 0.06f, 0.20f}, pants);          // Becken
        occB.box(I4, {sx, -0.16f, -0.02f}, {0.12f, 0.05f, 0.30f}, pants);         // Oberschenkel nach vorn
        occB.box(I4, {cx, 0.27f, cz}, {0.17f, 0.26f, 0.10f}, shirt);              // Oberkoerper
        Mat4 hm = mul(translate({sx + v.occX, 0.76f, 0.31f + v.occZ}), mul(rY(yaw), rX(pitch)));
        occB.box(hm, {0, 0, 0}, {0.10f, 0.115f, 0.10f}, skin);                      // Kopf
        occB.box(hm, {0, 0.085f, 0.005f}, {0.105f, 0.04f, 0.105f}, hair);
        occB.box(hm, {0, 0.0f, -0.10f}, {0.02f, 0.02f, 0.015f}, skin);              // Nase
        for (float s : {-1.0f, 1.0f}) {
            Vec3 sh{cx + s * 0.20f, 0.48f, cz - 0.02f};
            Vec3 hand = hands ? Vec3{sx + s * 0.15f, 0.20f, -0.28f} : Vec3{cx + s * 0.22f, 0.12f, cz - 0.20f};
            occB.beam(I4, sh, (sh + hand) * 0.5f + Vec3{s * 0.04f, -0.06f, 0}, 0.04f, shirt);
            occB.beam(I4, (sh + hand) * 0.5f + Vec3{s * 0.04f, -0.06f, 0}, hand, 0.035f, skin);
        }
    };
    if (v.driver) person(-0.38f, v.occShirt, v.headYaw, v.headPitch, true);
    if (v.passenger) person(0.38f, Color{(uint8_t)(255 - v.occShirt.r / 2), (uint8_t)(v.occShirt.b), (uint8_t)(v.occShirt.g), 255}, -v.headYaw * 0.5f, 0, false);
    gfxModel(k < 0.999f ? mul(v.M, mul(translate({0, base, 0}), mul(scaleM(1, k, 1), translate({0, -base, 0})))) : v.M);
    gfxMode(0, FLAG_LIT | FLAG_FOG);
    occB.draw();
}


// Strahl entlang z durch (x,y): vorderste bzw. hinterste Flaeche der Karosserie
static bool surfZ(const ObjCar& m, float x, float y, bool rear, float& z) {
    bool found = false; float best = rear ? -1e9f : 1e9f;
    for (size_t i = 0; i + 2 < m.surf.size(); i += 3) {
        const Vec3 &a = m.surf[i], &b = m.surf[i + 1], &c = m.surf[i + 2];
        float d = (b.y - c.y) * (a.x - c.x) + (c.x - b.x) * (a.y - c.y);
        if (std::fabs(d) < 1e-9f) continue;
        float l1 = ((b.y - c.y) * (x - c.x) + (c.x - b.x) * (y - c.y)) / d, l2 = ((c.y - a.y) * (x - c.x) + (a.x - c.x) * (y - c.y)) / d, l3 = 1 - l1 - l2;
        if (l1 < -0.001f || l2 < -0.001f || l3 < -0.001f) continue;
        float zz = l1 * a.z + l2 * b.z + l3 * c.z;
        if (rear ? zz > best : zz < best) { best = zz; found = true; }
    }
    z = best;
    return found;
}
static void buildPads(ObjCar& m) {
    m.padsInit = true;
    float hw = std::max(std::fabs(m.lo.x), std::fabs(m.hi.x)), H = m.hi.y - m.lo.y, lw = hw * 0.62f;
    struct Spec { float xf, yf, hx, hy; int kind; bool rear; };
    const Spec spec[] = {{1.0f, 0.36f, 0.17f, 0.045f, 0, false}, {1.35f, 0.30f, 0.07f, 0.03f, 1, false},
                         {1.0f, 0.40f, 0.17f, 0.05f, 2, true}, {1.35f, 0.33f, 0.07f, 0.03f, 3, true}, {0.5f, 0.33f, 0.06f, 0.03f, 4, true}};
    for (const Spec& sp : spec)
        for (float sd : {-1.0f, 1.0f}) {
            if (sp.kind == 4 && sd > 0) continue; // Rueckfahrlicht nur einmal je Seite unten
            float x = sd * lw * sp.xf, y = m.lo.y + H * sp.yf, z = 0; bool ok = false;
            for (int t = 0; t < 12 && !ok; t++) {      // nach innen / oben wandern, bis die Karosserie getroffen wird
                float xx = x * (1.0f - 0.06f * (t % 6)), yy = y + 0.04f * (t / 6);
                if (surfZ(m, xx, yy, sp.rear, z) && (sp.rear ? z > m.hi.z - 0.45f : z < m.lo.z + 0.45f)) { x = xx; y = yy; ok = true; }
            }
            if (!ok) z = sp.rear ? m.hi.z : m.lo.z;
            m.pads.push_back({{x, y, z + (sp.rear ? -0.012f : 0.012f)}, {hw * sp.hx, H * sp.hy, 0.03f}, sp.kind, sd, sp.rear});
        }
}

// Lichtschein aktiver Fahrzeugleuchten: weiche, additive Scheiben zur Kamera (wie die Strassenlaternen), nur wenn die Leuchte zur Kamera zeigt
static Batch glowB;
static void drawLampGlow(const CarVisual& v, const Mat4& vp, const Mat4& M, const std::vector<LampSpot>& spots) {
    if (spots.empty()) return;
    Vec3 fwd = normalize(Vec3{vp.m[3], vp.m[7], vp.m[11]});
    Vec3 rt = Vec3{vp.m[0], vp.m[4], vp.m[8]}, up = Vec3{vp.m[1], vp.m[5], vp.m[9]};
    rt = normalize(rt - fwd * dot(rt, fwd)); up = normalize(up - fwd * dot(up, fwd));
    float nightK = 0.35f + 0.65f * clampv(envir::night(), 0.0f, 1.0f);
    glowB.clear();
    for (const LampSpot& s : spots) {
        float on = 0;
        Color c{255, 240, 220, 0};
        switch (s.kind) {
        case 1: on = v.brake ? 1.0f : (v.lights ? 0.38f : 0.0f); c = Color{255, 40, 26, 0}; break;
        case 2: on = (s.x < 0 ? v.blinkL : v.blinkR) ? 0.95f : 0.0f; c = Color{255, 160, 30, 0}; break;
        case 3: on = s.rear ? (v.reverse ? 0.8f : 0.0f) : (v.lights ? 0.45f : 0.12f); c = Color{240, 244, 255, 0}; break;
        default: on = v.lights ? 1.0f : 0.0f; c = Color{235, 240, 255, 0}; break;
        }
        if (on <= 0) continue;
        Vec3 p = xformPoint(M, s.c), n = normalize(xformDir(M, s.n));
        float facing = clampv(-dot(n, fwd) * 1.4f + 0.15f, 0.0f, 1.0f);
        if (facing <= 0) continue;
        float d = std::max(0.5f, vp.m[3] * p.x + vp.m[7] * p.y + vp.m[11] * p.z + vp.m[15]);
        float a = on * facing * (s.kind == 1 && v.brake ? 1.0f : nightK);
        Vec3 cp = p + n * 0.04f;
        for (int layer = 0; layer < 2; layer++) {
            float rad = (layer == 0 ? 0.10f + s.size * 0.7f : 0.35f + s.size * 1.6f) * (s.kind == 4 ? 1.5f : 1.0f) + d * (layer == 0 ? 0.0015f : 0.004f);
            Color cc = c, ce = c;
            cc.a = (uint8_t)clampv(a * (layer == 0 ? 230.0f : 95.0f), 0.0f, 255.0f);
            for (int i = 0; i < 12; i++) {
                float a0 = i * 6.2832f / 12, a1 = (i + 1) * 6.2832f / 12;
                Vec3 q0 = cp + (rt * std::cos(a0) + up * std::sin(a0)) * rad, q1 = cp + (rt * std::cos(a1) + up * std::sin(a1)) * rad;
                glowB.vert(cp, {0, 1, 0}, 0, 0, cc); glowB.vert(q0, {0, 1, 0}, 0, 0, ce); glowB.vert(q1, {0, 1, 0}, 0, 0, ce);
            }
        }
    }
    if (glowB.v.empty()) return;
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glDepthMask(GL_FALSE);
    gfxModel(I4);
    gfxMode(0, 0);
    gfxBias(4e-5f);   // ragt sonst teils in die eigene Karosserie
    glowB.draw();
    gfxBias(0);
    glDepthMask(GL_TRUE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_BLEND);
}

static void drawObjCar(const CarVisual& v, const Mat4& vp, ObjCar& m) {
    gfxMVP(vp);
    gfxBias(0);
    // Entfernung zur Kamera (Bildtiefe) fuer die Detailstufe
    float camD = vp.m[3] * v.M.m[12] + vp.m[7] * v.M.m[13] + vp.m[11] * v.M.m[14] + vp.m[15];
    int lod = camD > 80.0f ? 2 : (camD > 30.0f ? 1 : 0);
    float hw = std::max(std::fabs(m.lo.x), std::fabs(m.hi.x));
    shadow.clear();
    { float sw = hw * 0.85f; softShadow(shadow, -sw, sw, m.lo.z + 0.25f, m.hi.z - 0.25f, -0.525f, 105); }
    gfxModel(v.M);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    gfxMode(0, 0);
    gfxBias(2e-5f); shadow.draw(); gfxBias(0);   // Schatten leicht zur Kamera ziehen: kein Flackern gegen das Gelaende
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);

    auto wheelM = [&](int i) {
        bool front = i < 2;
        Vec3 c = m.wc[i];
        c.y += v.comp[i] - 0.127f;
        return mul(v.M, mul(translate(c), mul(rY(front ? -v.steer : 0.0f), mul(rX(-v.wheelRot[i]), translate(Vec3{-m.wc[i].x, -m.wc[i].y, -m.wc[i].z})))));
    };
    Color paintC = v.tinted ? v.paint : m.ref;
    // glTF-Teil zeichnen (Lack eingefaerbt, Textur und Alpha-Test je Teil)
    auto drawPart = [&](const ObjCar::TexPart& tp, int extra) {
        gfxModel(tp.wheel >= 0 && m.hasWheels ? wheelM(tp.wheel) : v.M);
        gfxMode(0, extra | FLAG_PBR | (tp.tex ? FLAG_TEX : 0) | (tp.atest ? FLAG_ATEST : 0));
        gfxMaterial(tp.mat[0], tp.mat[1], tp.mat[2], 1.0f);
        if (tp.cls == 1) gfxTint(paintC.r / 255.0f * 1.4f, paintC.g / 255.0f * 1.4f, paintC.b / 255.0f * 1.4f);
        if (tp.tex) gfxBindTexture(tp.tex);
        const Mesh& ms = lod > 0 && tp.lod[lod - 1].count > 0 ? tp.lod[lod - 1] : tp.mesh;
        ms.draw();
    };
    if (!m.parts.empty()) {
        for (const auto& tp : m.parts) if (tp.cls != 2) drawPart(tp, FLAG_LIT | FLAG_FOG);
    } else {
        if (m.hasPaint) {   // .obj-Autos: Lack mit Klarlack, Rest als Kunststoff/Gummi
            gfxMode(0, FLAG_LIT | FLAG_FOG | FLAG_PBR);
            gfxMaterial(0.3f, 0.32f, 1.0f);
            gfxTint(paintC.r / 255.0f * 1.4f, paintC.g / 255.0f * 1.4f, paintC.b / 255.0f * 1.4f);
            m.paint.draw();
        }
        gfxMode(0, FLAG_LIT | FLAG_FOG | FLAG_PBR);
        gfxMaterial(0.0f, 0.55f, 0.15f);
        m.body.draw();
        if (m.hasWheels)
            for (int i = 0; i < 4; i++) {
                gfxModel(wheelM(i));
                gfxMaterial(0.0f, 0.7f, 0.0f);
                m.wheel[i].draw();
            }
    }
    // Leuchten
    dynGlow.clear();
    float H = m.hi.y - m.lo.y, lw = hw * 0.62f;
    float yHead = m.lo.y + H * 0.36f, yTail = m.lo.y + H * 0.40f, yBlink = m.lo.y + H * 0.30f;
    if (m.hasLamps) { // eigene Leuchtflaechen des Modells je nach Zustand einfaerben
        float zmid = (m.lo.z + m.hi.z) * 0.5f;
        for (const LampTri& lt : m.lamps) {
            bool rear = lt.z > zmid;
            Color c;
            switch (lt.kind) {
            case 1: c = v.brake ? Color{255, 36, 24, 255} : (v.lights ? Color{176, 16, 14, 255} : Color{112, 14, 14, 255}); break;
            case 2: c = (lt.x < 0 ? v.blinkL : v.blinkR) ? Color{255, 176, 24, 255} : Color{150, 100, 24, 255}; break;
            case 3: c = rear ? (v.reverse ? Color{255, 255, 255, 255} : Color{118, 120, 126, 255}) : (v.lights ? Color{255, 252, 235, 255} : Color{176, 180, 188, 255}); break;
            default: c = v.lights ? Color{255, 250, 225, 255} : Color{208, 216, 224, 255}; break;
            }
            for (int q = 0; q < 3; q++) dynGlow.vert(lt.p[q], lt.n, 0, 0, c);
        }
    }
    if (!m.hasLamps) {
        if (!m.padsInit) buildPads(m);
        for (const auto& pd : m.pads) {
            bool blink = pd.side < 0 ? v.blinkL : v.blinkR;
            Color c;
            switch (pd.kind) {
            case 0: c = v.lights ? Color{255, 250, 228, 255} : Color{214, 220, 226, 255}; break;
            case 1: case 3: c = blink ? Color{255, 170, 20, 255} : Color{150, 100, 24, 255}; break;
            case 2: c = v.brake ? Color{255, 34, 22, 255} : (v.lights ? Color{170, 14, 12, 255} : Color{110, 12, 12, 255}); break;
            default: if (!v.reverse) continue; c = Color{245, 245, 245, 255}; break;
            }
            dynGlow.box(I4, pd.c, pd.h, c);
        }
    }
    if (v.siren) { // Blaulicht-Balken auf dem Dach, wechselt im Takt
        bool a = std::fmod(simTime, 0.36) < 0.18;
        float zc = (m.lo.z + m.hi.z) * 0.5f + 0.1f;
        for (float s : {-1.0f, 1.0f}) {
            bool blue = s < 0;
            bool on = blue == a;
            Color c = blue ? (on ? Color{60, 110, 255, 255} : Color{20, 30, 70, 255}) : (on ? Color{255, 50, 40, 255} : Color{70, 14, 12, 255});
            dynGlow.box(I4, {s * hw * 0.3f, m.hi.y + 0.05f, zc}, {hw * 0.26f, 0.07f, 0.14f}, c);
        }
    }
    gfxModel(v.M);
    gfxMode(0, FLAG_FOG);
    gfxBias(3e-5f);   // Leuchtflaechen liegen oft in/hinter Gehaeuse und Abdeckung: leicht zur Kamera ziehen, sonst verdeckt
    dynGlow.draw();
    gfxBias(0);
    drawOccupants(v, m.occBase, m.occScale);
    if (!m.spotsInit) {
        m.spotsInit = true;
        if (m.hasLamps) m.spots = spotsOf(m.lamps, 0.14f);
        else
            for (const auto& pd : m.pads) {   // Ersatzleuchten: 0 Scheinwerfer, 1/3 Blinker, 2 Bremslicht, sonst Rueckfahrlicht
                int k = pd.kind == 0 ? 4 : (pd.kind == 1 || pd.kind == 3 ? 2 : (pd.kind == 2 ? 1 : 3));
                m.spots.push_back({pd.c, {0, 0, pd.rear ? 1.0f : -1.0f}, std::sqrt(pd.h.x * pd.h.y * 4.0f), k, pd.rear, pd.side});
            }
    }
    bool glassParts = false;
    for (const auto& tp : m.parts) glassParts = glassParts || tp.cls == 2;
    if (m.glass.count > 0 || glassParts) { // Fensterglas durchsichtig ueber den Insassen
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        gfxModel(v.M);
        gfxMode(0, FLAG_LIT | FLAG_FOG | FLAG_PBR);
        gfxMaterial(0.0f, 0.03f, 1.0f);
        if (m.glass.count > 0) m.glass.draw();
        for (const auto& tp : m.parts) if (tp.cls == 2) drawPart(tp, FLAG_LIT | FLAG_FOG);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }
    drawLampGlow(v, vp, v.M, m.spots);
    gfxModel(I4);
}


// ---------- Moped / Motorrad (Derbi Senda 50 und ein 125er): selbst erzeugtes Modell, neigt sich in Kurven ----------
static Mesh mBikePaint, mBikeDark, mBikeFork, mBikeForkPaint, mBikeWheelM, mBikeRider;

static void buildBike() {
    Batch paint, dark, fork, forkPaint, rider;
    Color black{26, 27, 30, 255}, metal{158, 162, 170, 255}, rubber{18, 18, 20, 255};
    Color pw{255, 255, 255, 255};   // Lack: weiss, wird beim Zeichnen eingefaerbt
    // --- Lack: Tank, Seitenverkleidung, Heck ---
    paint.box(I4, {0, 0.16f, -0.20f}, {0.105f, 0.085f, 0.23f}, pw);
    paint.box(I4, {0, 0.215f, -0.20f}, {0.085f, 0.03f, 0.20f}, pw);
    for (float s : {-1.0f, 1.0f}) paint.box(I4, {s * 0.115f, 0.0f, 0.28f}, {0.012f, 0.10f, 0.22f}, pw);
    paint.box(I4, {0, 0.17f, 0.60f}, {0.075f, 0.055f, 0.17f}, pw);
    paint.box(I4, {0, 0.115f, 0.80f}, {0.06f, 0.012f, 0.14f}, pw);     // Schutzblech hinten
    // --- Motor, Rahmen, Sitz, Auspuff ---
    dark.box(I4, {0, -0.22f, 0.03f}, {0.115f, 0.14f, 0.20f}, Color{58, 60, 66, 255});
    dark.box(I4, {0, -0.12f, -0.15f}, {0.08f, 0.10f, 0.10f}, Color{44, 46, 50, 255});
    dark.box(I4, {0, 0.075f, 0.28f}, {0.095f, 0.04f, 0.32f}, black);                 // Sitz
    dark.beam(I4, {0, 0.30f, -0.50f}, {0, -0.02f, -0.08f}, 0.028f, black);           // Rahmenrohre
    dark.beam(I4, {0, -0.02f, -0.08f}, {0, 0.05f, 0.62f}, 0.026f, black);
    dark.beam(I4, {0.09f, -0.26f, 0.08f}, {0.115f, -0.20f, 0.70f}, 0.032f, metal);   // Auspuff
    dark.box(I4, {0.115f, -0.20f, 0.72f}, {0.04f, 0.04f, 0.16f}, metal);
    dark.beam(I4, {0, -0.34f, 0.60f}, {0, -0.24f, 0.62f}, 0.02f, black);            // Schwinge
    for (float s : {-1.0f, 1.0f}) {
        dark.beam(I4, {s * 0.07f, -0.28f, 0.10f}, {s * 0.07f, -0.225f, 0.62f}, 0.016f, metal); // Hinterradschwinge
        dark.box(I4, {s * 0.13f, -0.30f, 0.10f}, {0.02f, 0.012f, 0.07f}, metal);                // Fussraste
    }
    dark.box(I4, {0, 0.19f, 0.80f}, {0.06f, 0.035f, 0.01f}, Color{235, 235, 235, 255}); // Kennzeichen
    // --- Gabel, Lenker, Scheinwerfer, hohes Frontschutzblech (steht mit der Lenkung) ---
    for (float s : {-1.0f, 1.0f}) {
        fork.beam(I4, {s * 0.065f, 0.40f, -0.52f}, {s * 0.065f, -0.223f, -0.64f}, 0.022f, metal);
        fork.beam(I4, {s * 0.065f, 0.20f, -0.57f}, {s * 0.065f, -0.20f, -0.63f}, 0.03f, black);
        fork.box(I4, {s * 0.37f, 0.46f, -0.50f}, {0.05f, 0.022f, 0.022f}, rubber);         // Griffe
        fork.box(I4, {s * 0.33f, 0.52f, -0.52f}, {0.015f, 0.04f, 0.012f}, black);          // Spiegelarm
        fork.box(I4, {s * 0.36f, 0.58f, -0.52f}, {0.05f, 0.03f, 0.008f}, black);           // Spiegel
    }
    fork.beam(I4, {-0.33f, 0.46f, -0.50f}, {0.33f, 0.46f, -0.50f}, 0.014f, black);         // Lenker
    fork.box(I4, {0, 0.44f, -0.52f}, {0.04f, 0.04f, 0.04f}, black);
    fork.box(I4, {0, 0.34f, -0.68f}, {0.075f, 0.075f, 0.045f}, Color{232, 236, 240, 255}); // Scheinwerfer
    fork.box(I4, {0, 0.46f, -0.60f}, {0.06f, 0.04f, 0.03f}, black);                         // Tacho
    forkPaint.box(I4, {0, 0.115f, -0.66f}, {0.055f, 0.012f, 0.19f}, pw);                  // hohes Schutzblech
    forkPaint.box(I4, {0, 0.07f, -0.82f}, {0.055f, 0.045f, 0.012f}, pw);
    // --- Fahrer (nur in der Aussenansicht) ---
    Color jacket{48, 78, 150, 255}, pants{36, 42, 62, 255}, helmet{236, 236, 240, 255}, glove{30, 30, 34, 255};
    rider.box(I4, {0, 0.52f, 0.14f}, {0.16f, 0.25f, 0.10f}, jacket);
    rider.box(I4, {0, 0.88f, 0.05f}, {0.115f, 0.125f, 0.13f}, helmet);
    rider.box(I4, {0, 0.88f, -0.06f}, {0.10f, 0.04f, 0.04f}, Color{30, 34, 44, 255});     // Visier
    for (float s : {-1.0f, 1.0f}) {
        rider.beam(I4, {s * 0.19f, 0.68f, 0.10f}, {s * 0.30f, 0.52f, -0.20f}, 0.04f, jacket);
        rider.beam(I4, {s * 0.30f, 0.52f, -0.20f}, {s * 0.36f, 0.47f, -0.50f}, 0.035f, jacket);
        rider.box(I4, {s * 0.36f, 0.46f, -0.50f}, {0.04f, 0.035f, 0.04f}, glove);
        rider.beam(I4, {s * 0.10f, 0.20f, 0.24f}, {s * 0.20f, 0.12f, -0.14f}, 0.06f, pants);   // Oberschenkel
        rider.beam(I4, {s * 0.20f, 0.12f, -0.14f}, {s * 0.15f, -0.22f, -0.02f}, 0.05f, pants); // Unterschenkel
        rider.box(I4, {s * 0.15f, -0.30f, 0.0f}, {0.045f, 0.03f, 0.10f}, black);                // Schuh
    }
    mBikePaint.create(paint.v.data(), (int)paint.v.size());
    mBikeDark.create(dark.v.data(), (int)dark.v.size());
    mBikeFork.create(fork.v.data(), (int)fork.v.size());
    mBikeForkPaint.create(forkPaint.v.data(), (int)forkPaint.v.size());
    mBikeRider.create(rider.v.data(), (int)rider.v.size());
    // Rad: schmaler Reifen, helle Felge mit Speichen
    Batch wh;
    const int N = 24;
    const float Rw = 0.30f, hw = 0.045f;
    for (int i = 0; i < N; i++) {
        float a0 = i * 2 * PI / N, a1 = (i + 1) * 2 * PI / N, am = (a0 + a1) * 0.5f;
        auto P = [&](float x, float a, float r) { return Vec3{x, std::cos(a) * r, std::sin(a) * r}; };
        Vec3 n{0, std::cos(am), std::sin(am)};
        wh.quad(P(-hw, a0, Rw), P(hw, a0, Rw), P(hw, a1, Rw), P(-hw, a1, Rw), n, rubber);
        for (float s : {-1.0f, 1.0f}) {
            wh.quad(P(s * hw, a0, Rw), P(s * hw, a1, Rw), P(s * hw * 0.8f, a1, Rw - 0.05f), P(s * hw * 0.8f, a0, Rw - 0.05f), {s, 0, 0}, rubber);
            wh.quad(P(s * hw * 0.8f, a0, Rw - 0.05f), P(s * hw * 0.8f, a1, Rw - 0.05f), P(s * hw * 0.8f, a1, Rw - 0.075f), P(s * hw * 0.8f, a0, Rw - 0.075f), {s, 0, 0}, metal);
        }
    }
    for (int i = 0; i < 5; i++) { // Speichen
        float a = i * 2 * PI / 5;
        wh.box(rX(a), {0, 0.14f, 0}, {0.008f, 0.11f, 0.012f}, metal);
    }
    wh.box(I4, {0, 0, 0}, {0.05f, 0.03f, 0.03f}, black); // Nabe
    mBikeWheelM.create(wh.v.data(), (int)wh.v.size());
}

static void bikeDraw(const CarVisual& v, const Mat4& vp, bool cockpit) {
    gfxMVP(vp);
    gfxBias(0);
    Color paint = v.tinted ? v.paint : (v.kind == 1 ? Color{206, 34, 42, 255} : Color{38, 88, 180, 255});
    float sc = v.kind == 2 ? 1.12f : 1.0f;
    Mat4 lean = mul(translate({0, -0.525f, 0}), mul(rZ(v.lean), translate({0, 0.525f, 0})));
    Mat4 S = v.kind == 2 ? mul(translate({0, -0.525f, 0}), mul(scaleM(sc, sc, sc * 1.08f), translate({0, 0.525f, 0}))) : I4;
    Mat4 B = mul(v.M, mul(lean, S));
    // Schatten (schmal, nicht geneigt)
    shadow.clear();
    softShadow(shadow, -0.25f, 0.25f, -0.85f, 0.95f, -0.525f, 95);
    gfxModel(v.M);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    gfxMode(0, 0);
    gfxBias(2e-5f); shadow.draw(); gfxBias(0);   // Schatten leicht zur Kamera ziehen: kein Flackern gegen das Gelaende
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);

    float dyF = (v.comp[0] + v.comp[1]) * 0.5f - 0.127f, dyR = (v.comp[2] + v.comp[3]) * 0.5f - 0.127f;
    gfxModel(B);
    gfxMode(0, FLAG_LIT | FLAG_FOG | FLAG_GLOSS);
    gfxTint(paint.r / 255.0f, paint.g / 255.0f, paint.b / 255.0f);
    mBikePaint.draw();
    gfxMode(0, FLAG_LIT | FLAG_FOG);
    mBikeDark.draw();
    if (!cockpit) mBikeRider.draw();
    // Vorderbau: dreht mit der Lenkung
    Mat4 F = mul(B, mul(translate({0, dyF, -0.52f}), mul(rY(-v.steer), translate({0, 0, 0.52f}))));
    gfxModel(F);
    gfxMode(0, FLAG_LIT | FLAG_FOG | FLAG_GLOSS);
    gfxTint(paint.r / 255.0f, paint.g / 255.0f, paint.b / 255.0f);
    mBikeForkPaint.draw();
    gfxMode(0, FLAG_LIT | FLAG_FOG);
    mBikeFork.draw();
    gfxModel(mul(F, mul(translate({0, -0.223f, -0.64f}), rX(-v.wheelRot[0]))));
    mBikeWheelM.draw();
    gfxModel(mul(B, mul(translate({0, -0.223f + dyR, 0.64f}), rX(-v.wheelRot[2]))));
    mBikeWheelM.draw();
    // Leuchten
    dynGlow.clear();
    dynGlow.box(I4, {0, 0.34f, -0.715f}, {0.06f, 0.06f, 0.01f}, v.lights ? Color{255, 252, 230, 255} : Color{214, 220, 226, 255});
    dynGlow.box(I4, {0, 0.18f, 0.775f}, {0.04f, 0.022f, 0.01f}, v.brake ? Color{255, 36, 24, 255} : (v.lights ? Color{176, 16, 14, 255} : Color{112, 14, 14, 255}));
    for (float s : {-1.0f, 1.0f}) {
        bool blink = s < 0 ? v.blinkL : v.blinkR;
        Color c = blink ? Color{255, 176, 24, 255} : Color{150, 100, 24, 255};
        dynGlow.box(I4, {s * 0.30f, 0.40f, -0.52f}, {0.022f, 0.016f, 0.016f}, c);
        dynGlow.box(I4, {s * 0.09f, 0.14f, 0.82f}, {0.022f, 0.016f, 0.016f}, c);
    }
    gfxModel(B);
    gfxMode(0, FLAG_FOG);
    dynGlow.draw();
    gfxModel(I4);
}
// glTF-Zweirad: gleiche Bewegungen wie das selbst gebaute (Schraeglage, Federung, Lenkung, Raddrehung)
static void glbBikeDraw(const CarVisual& v, const Mat4& vp, bool cockpit, GlbBike& b) {
    gfxMVP(vp);
    gfxBias(0);
    Color paint = v.tinted ? v.paint : b.ref;
    Mat4 lean = mul(translate({0, -0.525f, 0}), mul(rZ(v.lean), translate({0, 0.525f, 0})));
    Mat4 B = mul(v.M, lean);
    float hw = std::max(0.22f, std::max(std::fabs(b.lo.x), std::fabs(b.hi.x)) * 0.8f);
    shadow.clear();
    softShadow(shadow, -hw * 0.9f, hw * 0.9f, b.lo.z + 0.2f, b.hi.z - 0.2f, -0.525f, 105);
    gfxModel(v.M);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    gfxMode(0, 0);
    gfxBias(2e-5f); shadow.draw(); gfxBias(0);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);

    float dyF = (v.comp[0] + v.comp[1]) * 0.5f - 0.127f, dyR = (v.comp[2] + v.comp[3]) * 0.5f - 0.127f;
    Mat4 Fm = mul(B, mul(translate({0, dyF, b.pivotZ}), mul(rY(-v.steer), translate({0, 0, -b.pivotZ}))));
    Mat4 WF = mul(Fm, mul(translate(b.wF), mul(rX(-v.wheelRot[0]), translate(Vec3{-b.wF.x, -b.wF.y, -b.wF.z}))));
    Mat4 WR = mul(B, mul(translate(b.wR + Vec3{0, dyR, 0}), mul(rX(-v.wheelRot[2]), translate(Vec3{-b.wR.x, -b.wR.y, -b.wR.z}))));
    auto partM = [&](int role) { return role == 1 ? Fm : (role == 2 ? WF : (role == 3 ? WR : mul(B, translate({0, (dyF + dyR) * 0.5f, 0})))); };
    for (int pass = 0; pass < 2; pass++) {   // erst undurchsichtig, dann Glas (Windschild, Scheinwerferglas)
        if (pass == 1) { glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); glDepthMask(GL_FALSE); }
        for (const auto& pt : b.parts) {
            if (pt.glass != (pass == 1)) continue;
            gfxModel(partM(pt.role));
            gfxMode(0, FLAG_LIT | FLAG_FOG | FLAG_PBR | (pt.tex ? FLAG_TEX : 0) | (pt.atest ? FLAG_ATEST : 0));
            gfxMaterial(pt.mat[0], pt.mat[1], pt.mat[2], 1.0f);
            if (pt.paint) gfxTint(paint.r / 255.0f, paint.g / 255.0f, paint.b / 255.0f);
            if (pt.tex) gfxBindTexture(pt.tex);
            pt.mesh.draw();
        }
        if (pass == 1) { glDepthMask(GL_TRUE); glDisable(GL_BLEND); }
    }
    if (b.rider && !cockpit) { gfxModel(B); gfxMode(0, FLAG_LIT | FLAG_FOG); mBikeRider.draw(); }
    // Leuchten: eigene Leuchtflaechen des Modells, sonst kleine Leuchten vorn an der Lenkung und hinten am Heck
    auto lampColor = [&](const LampTri& lt) {
        switch (lt.kind) {
        case 1: return v.brake ? Color{255, 36, 24, 255} : (v.lights ? Color{176, 16, 14, 255} : Color{112, 14, 14, 255});
        case 2: return (lt.x < 0 ? v.blinkL : v.blinkR) ? Color{255, 176, 24, 255} : Color{150, 100, 24, 255};
        default: return v.lights ? Color{255, 252, 230, 255} : Color{214, 220, 226, 255};
        }
    };
    for (int g = 0; g < 2; g++) {
        dynGlow.clear();
        for (const LampTri& lt : b.lamps[g]) { Color c = lampColor(lt); for (int q = 0; q < 3; q++) dynGlow.vert(lt.p[q], lt.n, 0, 0, c); }
        if (b.lamps[0].empty() && b.lamps[1].empty()) {
            Vec3 fl = b.forkHi.z > b.forkLo.z ? b.forkLo : b.lo, fh = b.forkHi.z > b.forkLo.z ? b.forkHi : b.hi;
            if (g == 1) dynGlow.box(I4, {0, fl.y + (fh.y - fl.y) * 0.62f, fl.z - 0.01f}, {0.055f, 0.045f, 0.01f}, v.lights ? Color{255, 252, 230, 255} : Color{214, 220, 226, 255});
            else dynGlow.box(I4, {0, b.lo.y + (b.hi.y - b.lo.y) * 0.55f, b.hi.z + 0.01f}, {0.04f, 0.022f, 0.01f}, v.brake ? Color{255, 36, 24, 255} : (v.lights ? Color{176, 16, 14, 255} : Color{112, 14, 14, 255}));
        }
        gfxModel(g == 1 ? Fm : B);
        gfxMode(0, FLAG_FOG);
        gfxBias(3e-5f);
        dynGlow.draw();
        gfxBias(0);
    }
    for (int g = 0; g < 2; g++) drawLampGlow(v, vp, g == 1 ? Fm : B, b.spots[g]);
    gfxModel(I4);
}

void carModelInit() {
    buildBody();
    buildWheel();
    buildInterior();
    buildBike();
    scanCars();
    scanBikes();
}

static void textC(Batch& b, float cx, float y, float px, Color c, const std::string& s) { font.draw(b, cx - font.width(s, px) * 0.5f, y, px, c, s); }

static void buildDash(const CarVisual& v, const DashState& d) {
    dynGeo.clear(); dynText.clear(); dynLit.clear();
    Color red{240, 50, 40, 255}, green{70, 235, 110, 255}, amber{255, 185, 40, 255}, white{235, 238, 245, 255}, dim{110, 115, 125, 255};
    // --- Zeiger, Ganganzeige und Kontrollleuchten ---
    size_t g0 = dynGeo.v.size(), t0 = dynText.v.size();
    auto needle = [&](float cx, float frac) {
        float a = gaugeAngle(frac);
        Vec3 dd{std::cos(a), std::sin(a), 0}, p{-std::sin(a), std::cos(a), 0}, c{cx, 0, 1.6f};
        dynGeo.quad(c - dd * 9 - p * 1.5f, c - dd * 9 + p * 1.5f, c + dd * 50 + p * 0.5f, c + dd * 50 - p * 0.5f, {0, 0, 1}, red);
        dynGeo.disc(cx, 0, 6, Color{30, 30, 34, 255});
        for (size_t i = dynGeo.v.size() - 84; i < dynGeo.v.size(); i++) dynGeo.v[i].p[2] = 2.0f;
    };
    needle(-85, std::fabs(d.kmh) / 220.0f);
    needle(85, d.rpm / 7000.0f);
    std::string gear = d.automatic ? std::string(1, "PRND"[d.selector]) : (d.gear == -1 ? "R" : d.gear == 0 ? "N" : std::to_string(d.gear));
    textC(dynText, 0, 4, 26, amber, gear);
    if (d.automatic && d.selector == 3) textC(dynText, 0, 17, 9, dim, std::to_string(d.gear));
    auto arrow = [&](float x, float dir, bool on) {
        dynGeo.tri({x + dir * 9, -34, 1}, {x - dir * 3, -41, 1}, {x - dir * 3, -27, 1}, {0, 0, 1}, on ? green : Color{22, 40, 28, 255});
    };
    arrow(-15, -1, d.blinkL);
    arrow(15, 1, d.blinkR);
    float ly = 30;
    if (d.handbrake) { textC(dynText, -14, ly, 8, red, "(P)"); }
    if (!d.belt) { textC(dynText, 14, ly, 7, red, "GURT"); }
    if (!d.engineOn) textC(dynText, 0, 42, 6.5f, amber, "MOTOR AUS");
    else if (d.lights) textC(dynText, 0, 42, 6.5f, green, "LICHT");
    dynGeo.xform(g0, gaugeM);
    dynText.xform(t0, mul(gaugeM, translate({0, 0, 1.0f})));
    // --- Mitteldisplay: Tempolimit, Digitaltacho, Strassenname ---
    g0 = dynGeo.v.size(); t0 = dynText.v.size();
    char buf[64];
    if (d.limit > 0) {
        dynGeo.disc(-82, -8, 34, Color{215, 30, 35, 255});
        for (size_t i = dynGeo.v.size() - 84; i < dynGeo.v.size(); i++) dynGeo.v[i].p[2] = 0.15f;
        dynGeo.disc(-82, -8, 26, white);
        for (size_t i = dynGeo.v.size() - 84; i < dynGeo.v.size(); i++) dynGeo.v[i].p[2] = 0.35f;
        snprintf(buf, sizeof buf, "%d", d.limit);
        textC(dynText, -82, 1, 26, Color{10, 10, 10, 255}, buf);
    }
    snprintf(buf, sizeof buf, "%d", (int)std::lround(std::fabs(d.kmh)));
    bool fast = d.limit > 0 && std::fabs(d.kmh) > d.limit + 3;
    textC(dynText, 40, 8, 52, fast ? red : white, buf);
    textC(dynText, 40, 26, 11, dim, "km/h");
    if (!d.road.empty()) {
        std::string r = d.road;
        while (r.size() > 4 && font.width(r, 11) > 240) r.pop_back();
        textC(dynText, 0, 58, 11, Color{130, 190, 255, 255}, r);
    }
    snprintf(buf, sizeof buf, "%.1f km", d.odoKm);
    font.draw(dynText, 126 - font.width(buf, 9), -52, 9, dim, buf);
    { // Tankanzeige: Balken links unten im Mitteldisplay, rot bei wenig Sprit
        float ff = clampv(d.fuel, 0.0f, 1.0f);
        dynGeo.quad({-130, -50, 0.45f}, {-62, -50, 0.45f}, {-62, -45, 0.45f}, {-130, -45, 0.45f}, {0, 0, 1}, Color{36, 40, 48, 255});
        dynGeo.quad({-130, -50, 0.5f}, {-130 + 68 * ff, -50, 0.5f}, {-130 + 68 * ff, -45, 0.5f}, {-130, -45, 0.5f}, {0, 0, 1}, ff < 0.15f ? red : Color{110, 190, 255, 255});
        font.draw(dynText, -130, -52, 7, ff < 0.15f ? red : dim, "TANK");
    }
    dynGeo.xform(g0, mul(screenM, translate({0, 0, 0.3f})));
    dynText.xform(t0, mul(screenM, translate({0, 0, 1.4f})));
    // --- Schalthebel und Handbremse bewegen sich mit ---
    static const float gx[8] = {0.045f, 0, -0.03f, -0.03f, 0, 0, 0.03f, 0.03f}, gz[8] = {0.04f, 0, -0.04f, 0.04f, -0.04f, 0.04f, -0.04f, 0.04f};
    int gi = clampv(d.gear + 1, 0, 7);
    Vec3 base{0, 0.05f, -0.12f}, top = d.automatic ? Vec3{0, 0.17f, -0.16f + d.selector * 0.03f} : Vec3{gx[gi], 0.19f, -0.12f + gz[gi]};
    dynLit.beam(I4, base, top, 0.009f, Color{150, 152, 158, 255});
    dynLit.box(I4, top, {0.022f, 0.022f, 0.022f}, Color{20, 20, 22, 255});
    dynLit.beam(I4, {0.085f, 0.03f, 0.30f}, {0.085f, d.handbrake ? 0.15f : 0.05f, 0.10f}, 0.014f, Color{26, 26, 29, 255});
}

void carDraw(const CarVisual& vIn, const Mat4& vp, bool cockpit, const DashState* dash) {
    if (vIn.kind > 0) {
        if (GlbBike* gb = bikeFor(vIn.kind)) glbBikeDraw(vIn, vp, cockpit, *gb);
        else bikeDraw(vIn, vp, cockpit);
        return;
    }
    int mi = vIn.model == MODEL_SELECTED ? carModelSel : vIn.model;
    ObjCar* oc = mi >= 0 ? objCarAt(mi) : nullptr;
    if (oc && !cockpit) { drawObjCar(vIn, vp, *oc); return; }
    CarVisual v = vIn;
    if (oc && oc->hasPaint && !v.tinted) v.paint = oc->ref; // Cockpit: Eigenbau-Haube in der Farbe des gewaehlten Autos
    gfxMVP(vp);
    gfxBias(0);
    // Schatten unter dem Auto
    shadow.clear();
    softShadow(shadow, -0.85f, 0.85f, -1.85f, 2.1f, -0.525f, 115);
    gfxModel(v.M);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    gfxMode(0, 0);
    gfxBias(2e-5f); shadow.draw(); gfxBias(0);   // Schatten leicht zur Kamera ziehen: kein Flackern gegen das Gelaende
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);

    gfxMode(0, FLAG_LIT | FLAG_FOG | FLAG_GLOSS);
    gfxTint(v.paint.r / 255.0f, v.paint.g / 255.0f, v.paint.b / 255.0f);
    mBody.draw();
    gfxMode(0, FLAG_LIT | FLAG_FOG);
    mTrim.draw();
    for (int i = 0; i < 4; i++) {
        bool left = i % 2 == 0, front = i < 2;
        Vec3 hub{left ? -0.80f : 0.80f, -0.05f - (0.30f - v.comp[i]), front ? -1.10f : 1.52f};
        Mat4 W = mul(v.M, mul(translate(hub), rY(front ? -v.steer : 0.0f)));
        W = left ? mul(W, mul(rY(PI), rX(v.wheelRot[i]))) : mul(W, rX(-v.wheelRot[i]));
        gfxModel(W);
        mWheel.draw();
    }
    // Leuchten
    dynGlow.clear();
    for (float s : {-1.0f, 1.0f}) {
        bool blink = s < 0 ? v.blinkL : v.blinkR;
        dynGlow.box(I4, {s * 0.55f, 0.015f, -1.87f}, {0.14f, 0.05f, 0.07f}, v.lights ? Color{255, 250, 228, 255} : Color{196, 202, 210, 255});
        dynGlow.box(I4, {s * 0.71f, -0.06f, -1.83f}, {0.045f, 0.03f, 0.05f}, blink ? Color{255, 170, 20, 255} : Color{130, 86, 22, 255});
        dynGlow.box(I4, {s * 0.63f, 0.27f, 2.215f}, {0.13f, 0.055f, 0.04f}, v.brake ? Color{255, 34, 22, 255} : (v.lights ? Color{160, 12, 10, 255} : Color{96, 10, 10, 255}));
        dynGlow.box(I4, {s * 0.66f, 0.17f, 2.225f}, {0.07f, 0.03f, 0.035f}, blink ? Color{255, 170, 20, 255} : Color{130, 86, 22, 255});
        if (v.reverse) dynGlow.box(I4, {s * 0.45f, 0.17f, 2.235f}, {0.05f, 0.03f, 0.03f}, Color{245, 245, 245, 255});
    }
    gfxModel(v.M);
    gfxMode(0, FLAG_FOG);
    dynGlow.draw();

    if (cockpit && dash) {
        buildDash(v, *dash);
        gfxMode(0, FLAG_LIT);
        mInterior.draw();
        dynLit.draw();
        gfxModel(mul(v.M, mul(translate({-0.36f, 0.20f, -0.30f}), mul(rX(-0.40f), rZ(-dash->steerInput * 7.85f)))));
        mSteer.draw();
        gfxModel(v.M);
        gfxMode(0, 0);
        gfxBias(1.2e-6f); // Zifferblaetter minimal vor die Instrumententafel legen (kein Flimmern)
        mDashGeo.draw();
        dynGeo.draw();
        glEnable(GL_BLEND);
        glDepthMask(GL_FALSE);
        gfxMode(5);
        gfxBindTexture(font.tex);
        mDashText.draw();
        dynText.draw();
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        gfxBias(0);
    } else {
        drawOccupants(v);
        glEnable(GL_BLEND);
        gfxMode(0, FLAG_LIT | FLAG_FOG | FLAG_GLOSS);
        mGlass.draw();
        glDisable(GL_BLEND);
    }
    gfxModel(I4);
}

// ---------- Katalog: Infos, Spielerfarbe, 3D-Vorschau ----------
bool carColorSet = false;
uint8_t carColor[3] = {190, 30, 40};

void carOwnPaint(CarVisual& v) {
    if (carColorSet) { v.paint = Color{carColor[0], carColor[1], carColor[2], 255}; v.tinted = true; }
}

bool carModelInfo(int i, std::string& out) {
    ObjCar* m = objCarAt(i);
    if (!m) return false;
    char b[128];
    snprintf(b, sizeof b, "%.1f m lang  \xC2\xB7  %.1f m breit  \xC2\xB7  %d Dreiecke", m->hi.z - m->lo.z, m->hi.x - m->lo.x, m->tris);
    out = b;
    return true;
}

void carPreviewDraw(int x, int y, int w, int h, float yaw) {
    if (w < 8 || h < 8) return;
    glEnable(GL_SCISSOR_TEST);
    glScissor(x, y, w, h);
    glViewport(x, y, w, h);
    gfxEnv(1, 0, 1, 0, 0, {0.45f, 0.75f, 0.35f}); gfxHead({0, 0, 0}, {0, 0, 1}, 0);
    glClearColor(0.075f, 0.09f, 0.12f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glClearColor(0, 0, 0, 1);
    Vec3 cam{0, vehKind > 0 ? 1.1f : 1.9f, vehKind > 0 ? 6.2f : 11.0f};
    Mat4 proj = perspective(0.50f, (float)w / h, 0.1f, 200.0f);
    Mat4 view = rigidInverse(mul(translate(cam), rX(-0.17f)));
    Mat4 vp = mul(proj, view);
    gfxCamera(cam, invert(vp));
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    // Podest: dunkle Scheibe mit hellem Rand
    static Batch ground;
    ground.clear();
    for (int i = 0; i < 48; i++) {
        float a0 = i * 2 * PI / 48, a1 = (i + 1) * 2 * PI / 48;
        ground.tri({0, -0.53f, 0}, {std::cos(a0) * 3.6f, -0.53f, std::sin(a0) * 3.6f}, {std::cos(a1) * 3.6f, -0.53f, std::sin(a1) * 3.6f}, {0, 1, 0}, Color{34, 38, 48, 255});
        ground.tri({0, -0.529f, 0}, {std::cos(a0) * 3.3f, -0.529f, std::sin(a0) * 3.3f}, {std::cos(a1) * 3.3f, -0.529f, std::sin(a1) * 3.3f}, {0, 1, 0}, Color{22, 25, 32, 255});
    }
    gfxMVP(vp);
    gfxModel(I4);
    gfxBias(0);
    gfxMode(0, FLAG_LIT);
    ground.draw();
    CarVisual v;
    v.M = fromQuatPos(qaxis({0, 1, 0}, yaw), {0, 0, 0});
    v.kind = vehKind;
    v.lights = true;
    for (float& r : v.wheelRot) r = 0;
    carOwnPaint(v);
    carDraw(v, vp, false, nullptr);
    glDisable(GL_SCISSOR_TEST);
}

// Vorschaubild eines Katalog-Eintrags (modelIdx: Index in die Autoliste, -1 = Eigenbau; kind: 0 Auto, 1 Moped, 2 Motorrad) in ein Ziel rendern
void carThumbRender(Target& t, int modelIdx, int kind) {
    if (!t.fbo) t.create(192, 108);
    glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
    glDisable(GL_SCISSOR_TEST);
    glViewport(0, 0, t.w, t.h);
    gfxEnv(1, 0, 1, 0, 0, {0.45f, 0.75f, 0.35f}); gfxHead({0, 0, 0}, {0, 0, 1}, 0);
    glClearColor(0.11f, 0.13f, 0.17f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glClearColor(0, 0, 0, 1);
    Vec3 cam{0, kind > 0 ? 1.0f : 1.7f, kind > 0 ? 5.6f : 10.2f};
    Mat4 vp = mul(perspective(0.50f, (float)t.w / t.h, 0.1f, 200.0f), rigidInverse(mul(translate(cam), rX(-0.17f))));
    gfxCamera(cam, invert(vp));
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    gfxMVP(vp);
    gfxModel(I4);
    gfxBias(0);
    CarVisual v;
    v.M = fromQuatPos(qaxis({0, 1, 0}, 0.75f), {0, 0, 0});
    v.kind = kind;
    v.model = modelIdx;
    v.lights = true;
    carOwnPaint(v);
    carDraw(v, vp, false, nullptr);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

int vehKind = 0;
