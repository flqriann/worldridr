// Ladebildschirm: rotes Carbon (2x2-Koeper, im Spiel erzeugt), Klarlack-Reflex, Randabdunklung.
// Text und Fortschritt kommen aus buildHUD (ui), dieser Teil zeichnet nur den Hintergrund.
#include "game.h"
#include <cmath>
#include <vector>

namespace {
GLuint carbonTex = 0;

float hash1(int n) {
    uint32_t h = (uint32_t)n * 2654435761u;
    h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
    return (h & 0xFFFFFF) / 16777216.0f;
}
float vnoise1(float x, int seed) {   // glatte 1D-Werte-Rauschfunktion
    int i = (int)std::floor(x);
    float f = x - i, s = f * f * (3 - 2 * f);
    return hash1(i * 131 + seed) * (1 - s) + hash1((i + 1) * 131 + seed) * s;
}

// Gewebe: Straenge T Pixel breit; Strang (i, j) liegt oben als Kette (waagrecht), wenn (i + j) mod 4 < 2 -> diagonale Koeperlinien.
// Waagrechte Straenge rot, senkrechte fast schwarz (Rot-Carbon-Hybrid). Jeder Strang ist gerundet, hat Faserstreifen,
// dunkle Fugen und auf der Kuppe einen schmalen Glanz.
void buildCarbon() {
    const int S = 512, T = 32;
    std::vector<uint8_t> px((size_t)S * S * 3);
    const float PI = 3.14159265f;
    for (int y = 0; y < S; y++)
        for (int x = 0; x < S; x++) {
            int i = x / T, j = y / T;
            float u = ((x % T) + 0.5f) / T, v = ((y % T) + 0.5f) / T;
            bool horiz = ((i + j) & 3) < 2;
            float across = horiz ? v : u;              // quer zur Faser (Rundung des Strangs)
            int acrossPix = horiz ? y : x, alongPix = horiz ? x : y, tow = horiz ? j : i;
            float profile = std::pow(std::sin(PI * across), 0.5f);
            float gap = std::min(1.0f, across / 0.05f) * std::min(1.0f, (1.0f - across) / 0.05f);
            gap = 0.55f + 0.45f * gap;
            // Faserstreifen: entlang der Faser fast gleich, quer dazu fein wechselnd
            float fib = 0.6f * hash1(acrossPix * 7 + tow * 977) + 0.4f * vnoise1(acrossPix * 0.45f, tow * 31 + 5);
            float drift = vnoise1(alongPix / 37.0f, acrossPix / 6 * 13 + 3);   // leichte Welligkeit entlang der Faser
            float shade = (0.62f + 0.38f * profile) * (0.78f + 0.22f * fib) * (0.92f + 0.08f * drift) * gap;
            // beide Richtungen rot, sie unterscheiden sich wie echtes Gewebe vor allem im Glanz (Licht faellt schraeg von links oben)
            float spec = (horiz ? 0.22f : 0.10f) * std::pow(profile, 6.0f) * (0.6f + 0.4f * fib);
            float r, g, b;
            if (horiz) { r = 0.46f; g = 0.035f; b = 0.045f; }
            else { r = 0.31f; g = 0.026f; b = 0.034f; }
            r = r * shade + spec * 1.00f; g = g * shade + spec * 0.78f; b = b * shade + spec * 0.76f;
            uint8_t* p = &px[((size_t)y * S + x) * 3];
            p[0] = (uint8_t)std::min(255.0f, r * 255.0f); p[1] = (uint8_t)std::min(255.0f, g * 255.0f); p[2] = (uint8_t)std::min(255.0f, b * 255.0f);
        }
    carbonTex = gfxTexture(px.data(), S, S, 3, true);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
}

void quadC(Batch& b, Vec3 p0, Vec3 p1, Vec3 p2, Vec3 p3, Color c0, Color c1, Color c2, Color c3) {
    Vec3 n{0, 0, 1};
    b.vert(p0, n, 0, 0, c0); b.vert(p1, n, 0, 0, c1); b.vert(p2, n, 0, 0, c2);
    b.vert(p0, n, 0, 0, c0); b.vert(p2, n, 0, 0, c2); b.vert(p3, n, 0, 0, c3);
}
} // namespace

void loadScreenBackground(const Mat4& mvp, float W, float H) {
    if (!carbonTex) buildCarbon();
    static Batch bg, fx;
    bg.clear(); fx.clear();
    // Gewebe: 512 Texel auf 210 UI-Pixel (ein Strang ca. 13 px bei 720 px Hoehe, wie echtes 3k-Twill aus normaler Entfernung)
    float tu = W / 210.0f, tv = H / 210.0f;
    Vec3 n{0, 0, 1};
    Color w{255, 255, 255, 255};
    bg.vert({0, 0, 0}, n, 0, 0, w); bg.vert({W, 0, 0}, n, tu, 0, w); bg.vert({W, H, 0}, n, tu, tv, w);
    bg.vert({0, 0, 0}, n, 0, 0, w); bg.vert({W, H, 0}, n, tu, tv, w); bg.vert({0, H, 0}, n, 0, tv, w);
    // Klarlack-Reflex: breites, sehr weiches Band schraeg ueber das Bild (wie eine Fensterspiegelung)
    {
        float cx = W * 0.62f, cy = H * 0.38f, len = W + H, half = H * 0.22f;
        float dx = 0.80f, dy = -0.60f, nx = -dy, ny = dx;
        Color edge{255, 236, 236, 0}, mid{255, 236, 236, 22};
        Vec3 a0{cx - dx * len - nx * half, cy - dy * len - ny * half, 0}, a1{cx + dx * len - nx * half, cy + dy * len - ny * half, 0};
        Vec3 m0{cx - dx * len, cy - dy * len, 0}, m1{cx + dx * len, cy + dy * len, 0};
        Vec3 b0{cx - dx * len + nx * half, cy - dy * len + ny * half, 0}, b1{cx + dx * len + nx * half, cy + dy * len + ny * half, 0};
        quadC(fx, a0, a1, m1, m0, edge, edge, mid, mid);
        quadC(fx, m0, m1, b1, b0, mid, mid, edge, edge);
    }
    // Randabdunklung und dunkler Fuss fuer den Text
    Color k0{0, 0, 0, 0}, kE{0, 0, 0, 170}, kB{0, 0, 0, 215};
    float e = H * 0.32f;
    quadC(fx, {0, 0, 0}, {W, 0, 0}, {W, e, 0}, {0, e, 0}, kE, kE, k0, k0);
    quadC(fx, {0, 0, 0}, {e, 0, 0}, {e, H, 0}, {0, H, 0}, kE, k0, k0, kE);
    quadC(fx, {W - e, 0, 0}, {W, 0, 0}, {W, H, 0}, {W - e, H, 0}, k0, kE, kE, k0);
    quadC(fx, {0, H * 0.55f, 0}, {W, H * 0.55f, 0}, {W, H, 0}, {0, H, 0}, k0, k0, kB, kB);

    glDisable(GL_DEPTH_TEST);
    gfxBias(0);
    gfxModel(identity());
    gfxMVP(mvp);
    gfxMode(4);
    gfxBindTexture(carbonTex);
    bg.draw();
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    gfxMode(0, 0);
    fx.draw();
    glDisable(GL_BLEND);
}
