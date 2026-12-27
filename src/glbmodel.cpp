// glTF-2.0-Lader fuer Fahrzeugmodelle (siehe glbmodel.h)
#include "glbmodel.h"
#include "stb_image.h"
#include <nlohmann/json.hpp>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>

using json = nlohmann::json;

namespace glb {
namespace {
bool readFile(const std::string& path, std::vector<uint8_t>& out) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < 0) { fclose(f); return false; }
    out.resize((size_t)n);
    bool ok = n == 0 || fread(out.data(), 1, (size_t)n, f) == (size_t)n;
    fclose(f);
    return ok;
}
std::string dirOf(const std::string& p) {
    size_t s = p.find_last_of("/\\");
    return s == std::string::npos ? std::string() : p.substr(0, s + 1);
}
// Prozent-Kodierung in URIs (Leerzeichen als %20)
std::string uriDecode(const std::string& u) {
    std::string o;
    for (size_t i = 0; i < u.size(); i++) {
        if (u[i] == '%' && i + 2 < u.size()) { o += (char)strtol(u.substr(i + 1, 2).c_str(), nullptr, 16); i += 2; }
        else o += u[i];
    }
    return o;
}
bool base64(const std::string& s, std::vector<uint8_t>& out) {
    static const std::string tbl = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    out.clear();
    uint32_t acc = 0;
    int bits = 0;
    for (char c : s) {
        if (c == '=') break;
        size_t v = tbl.find(c);
        if (v == std::string::npos) continue;
        acc = (acc << 6) | (uint32_t)v;
        bits += 6;
        if (bits >= 8) { bits -= 8; out.push_back((uint8_t)(acc >> bits)); }
    }
    return true;
}
bool loadUri(const std::string& dir, const std::string& uri, std::vector<uint8_t>& out) {
    if (uri.compare(0, 5, "data:") == 0) {
        size_t c = uri.find(";base64,");
        return c != std::string::npos && base64(uri.substr(c + 8), out);
    }
    return readFile(dir + uriDecode(uri), out);
}

// Spaltenweise 4x4-Matrizen wie glTF
struct M4 { double m[16]; };
M4 ident() { M4 r{}; r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1; return r; }
M4 mulM(const M4& a, const M4& b) {
    M4 r{};
    for (int c = 0; c < 4; c++)
        for (int rr = 0; rr < 4; rr++) {
            double s = 0;
            for (int k = 0; k < 4; k++) s += a.m[k * 4 + rr] * b.m[c * 4 + k];
            r.m[c * 4 + rr] = s;
        }
    return r;
}
M4 nodeMatrix(const json& n) {
    M4 r = ident();
    if (n.contains("matrix") && n["matrix"].is_array() && n["matrix"].size() == 16) {
        for (int i = 0; i < 16; i++) r.m[i] = n["matrix"][i].get<double>();
        return r;
    }
    double t[3] = {0, 0, 0}, q[4] = {0, 0, 0, 1}, s[3] = {1, 1, 1};
    if (n.contains("translation")) for (int i = 0; i < 3; i++) t[i] = n["translation"][i].get<double>();
    if (n.contains("rotation")) for (int i = 0; i < 4; i++) q[i] = n["rotation"][i].get<double>();
    if (n.contains("scale")) for (int i = 0; i < 3; i++) s[i] = n["scale"][i].get<double>();
    double x = q[0], y = q[1], z = q[2], w = q[3];
    double R[9] = {1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w),
                   2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w),
                   2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)};   // spaltenweise
    for (int c = 0; c < 3; c++)
        for (int rr = 0; rr < 3; rr++) r.m[c * 4 + rr] = R[c * 3 + rr] * s[c];
    r.m[12] = t[0]; r.m[13] = t[1]; r.m[14] = t[2];
    return r;
}

struct Ctx {
    json j;
    std::vector<std::vector<uint8_t>> buffers;
    std::string err;
    // Zugriff auf einen Accessor als Gleitkommazahlen (normalisierte Ganzzahlen werden umgerechnet)
    bool floats(int ai, int wantComps, std::vector<float>& out) {
        if (ai < 0 || ai >= (int)j["accessors"].size()) return false;
        const json& a = j["accessors"][ai];
        if (a.contains("sparse")) { err = "sparse Accessor nicht unterstuetzt"; return false; }
        size_t count = a.value("count", (size_t)0);
        static const std::pair<const char*, int> types[] = {{"SCALAR", 1}, {"VEC2", 2}, {"VEC3", 3}, {"VEC4", 4}, {"MAT4", 16}};
        int comps = 0;
        std::string ty = a.value("type", "");
        for (auto& t : types) if (ty == t.first) comps = t.second;
        if (!comps) return false;
        int ct = a.value("componentType", 5126);
        bool norm = a.value("normalized", false);
        int csize = (ct == 5126 || ct == 5125) ? 4 : ((ct == 5123 || ct == 5122) ? 2 : 1);
        out.assign(count * wantComps, 0.0f);
        if (!a.contains("bufferView")) return true;   // nur Nullen
        const json& bv = j["bufferViews"][a["bufferView"].get<int>()];
        int bi = bv.value("buffer", 0);
        if (bi < 0 || bi >= (int)buffers.size()) return false;
        const std::vector<uint8_t>& B = buffers[bi];
        size_t off = bv.value("byteOffset", (size_t)0) + a.value("byteOffset", (size_t)0);
        size_t stride = bv.value("byteStride", (size_t)0);
        if (!stride) stride = (size_t)csize * comps;
        if (count && off + (count - 1) * stride + (size_t)csize * comps > B.size()) { err = "Accessor ausserhalb des Puffers"; return false; }
        for (size_t i = 0; i < count; i++) {
            const uint8_t* p = B.data() + off + i * stride;
            for (int c = 0; c < std::min(comps, wantComps); c++) {
                const uint8_t* q = p + c * csize;
                float v = 0;
                switch (ct) {
                case 5126: memcpy(&v, q, 4); break;
                case 5125: { uint32_t u; memcpy(&u, q, 4); v = (float)u; break; }
                case 5123: { uint16_t u; memcpy(&u, q, 2); v = norm ? u / 65535.0f : (float)u; break; }
                case 5122: { int16_t u; memcpy(&u, q, 2); v = norm ? std::max(u / 32767.0f, -1.0f) : (float)u; break; }
                case 5121: v = norm ? q[0] / 255.0f : (float)q[0]; break;
                case 5120: { int8_t u = (int8_t)q[0]; v = norm ? std::max(u / 127.0f, -1.0f) : (float)u; break; }
                }
                out[i * wantComps + c] = v;
            }
        }
        return true;
    }
    bool indices(int ai, std::vector<uint32_t>& out) {
        std::vector<float> f;   // Indizes bis 2^24 sind als float exakt
        const json& a = j["accessors"][ai];
        if (a.value("componentType", 0) == 5125 && a.value("count", 0) > 0) {
            // 32-Bit-Indizes direkt lesen (float waere ab 16,7 Mio. ungenau)
            const json& bv = j["bufferViews"][a["bufferView"].get<int>()];
            const std::vector<uint8_t>& B = buffers[bv.value("buffer", 0)];
            size_t off = bv.value("byteOffset", (size_t)0) + a.value("byteOffset", (size_t)0), n = a["count"].get<size_t>();
            size_t stride = bv.value("byteStride", (size_t)4);
            if (off + (n - 1) * stride + 4 > B.size()) return false;
            out.resize(n);
            for (size_t i = 0; i < n; i++) memcpy(&out[i], B.data() + off + i * stride, 4);
            return true;
        }
        if (!floats(ai, 1, f)) return false;
        out.resize(f.size());
        for (size_t i = 0; i < f.size(); i++) out[i] = (uint32_t)f[i];
        return true;
    }
};

void shrink(Image& im, int maxTex) {
    while (im.w > maxTex || im.h > maxTex) {
        int nw = std::max(1, im.w / 2), nh = std::max(1, im.h / 2);
        std::vector<uint8_t> o((size_t)nw * nh * 4);
        for (int y = 0; y < nh; y++)
            for (int x = 0; x < nw; x++)
                for (int c = 0; c < 4; c++) {
                    int s = 0, n = 0;
                    for (int dy = 0; dy < 2; dy++)
                        for (int dx = 0; dx < 2; dx++) {
                            int sx = std::min(im.w - 1, x * 2 + dx), sy = std::min(im.h - 1, y * 2 + dy);
                            s += im.rgba[((size_t)sy * im.w + sx) * 4 + c]; n++;
                        }
                    o[((size_t)y * nw + x) * 4 + c] = (uint8_t)(s / n);
                }
        im.rgba.swap(o); im.w = nw; im.h = nh;
    }
}
} // namespace

bool load(const std::string& path, Model& out, std::string& err, int maxTex) {
    out = Model{};
    std::vector<uint8_t> file;
    if (!readFile(path, file)) { err = "Datei nicht lesbar"; return false; }
    Ctx C;
    std::string dir = dirOf(path);
    std::vector<uint8_t> glbBin;
    bool isGlb = file.size() >= 12 && memcmp(file.data(), "glTF", 4) == 0;
    if (isGlb) {
        uint32_t ver; memcpy(&ver, file.data() + 4, 4);
        if (ver != 2) { err = "nur glTF 2.0"; return false; }
        size_t p = 12;
        while (p + 8 <= file.size()) {
            uint32_t len, type;
            memcpy(&len, file.data() + p, 4); memcpy(&type, file.data() + p + 4, 4);
            if (p + 8 + len > file.size()) break;
            if (type == 0x4E4F534A) C.j = json::parse(file.begin() + p + 8, file.begin() + p + 8 + len, nullptr, false);
            else if (type == 0x004E4942) glbBin.assign(file.begin() + p + 8, file.begin() + p + 8 + len);
            p += 8 + ((len + 3) & ~3u);
        }
    } else C.j = json::parse(file.begin(), file.end(), nullptr, false);
    if (C.j.is_discarded() || !C.j.is_object()) { err = "JSON ungueltig"; return false; }
    json& j = C.j;
    if (j.contains("extensionsRequired"))
        for (const json& e : j["extensionsRequired"]) {
            std::string n = e.get<std::string>();
            if (n == "KHR_draco_mesh_compression" || n == "EXT_meshopt_compression" || n == "KHR_mesh_quantization") {
                err = "komprimiertes Modell (" + n + ") - bitte unkomprimiert exportieren (z. B. Blender: glTF ohne Kompression)";
                return false;
            }
        }
    for (const char* k : {"accessors", "bufferViews", "buffers", "meshes", "nodes", "materials", "textures", "images"})
        if (!j.contains(k)) j[k] = json::array();

    for (size_t i = 0; i < j["buffers"].size(); i++) {
        const json& b = j["buffers"][i];
        std::vector<uint8_t> data;
        if (b.contains("uri")) { if (!loadUri(dir, b["uri"].get<std::string>(), data)) { err = "Puffer " + b["uri"].get<std::string>() + " fehlt"; return false; } }
        else if (i == 0 && isGlb) data = std::move(glbBin);
        C.buffers.push_back(std::move(data));
    }

    // Bilder (PNG/JPEG); andere Formate bleiben leer
    for (const json& im : j["images"]) {
        std::vector<uint8_t> data;
        if (im.contains("bufferView")) {
            const json& bv = j["bufferViews"][im["bufferView"].get<int>()];
            int bi = bv.value("buffer", 0);
            size_t off = bv.value("byteOffset", (size_t)0), len = bv.value("byteLength", (size_t)0);
            if (bi >= 0 && bi < (int)C.buffers.size() && off + len <= C.buffers[bi].size()) data.assign(C.buffers[bi].begin() + off, C.buffers[bi].begin() + off + len);
        } else if (im.contains("uri")) loadUri(dir, im["uri"].get<std::string>(), data);
        Image I;
        if (!data.empty()) {
            int w, h, c;
            uint8_t* px = stbi_load_from_memory(data.data(), (int)data.size(), &w, &h, &c, 4);
            if (px) { I.rgba.assign(px, px + (size_t)w * h * 4); I.w = w; I.h = h; stbi_image_free(px); shrink(I, maxTex); }
        }
        out.images.push_back(std::move(I));
    }
    auto texImage = [&](const json& ti) {
        if (!ti.is_object() || !ti.contains("index")) return -1;
        int t = ti["index"].get<int>();
        if (t < 0 || t >= (int)j["textures"].size()) return -1;
        int s = j["textures"][t].value("source", -1);
        return (s >= 0 && s < (int)out.images.size() && out.images[s].w > 0) ? s : -1;
    };
    for (const json& m : j["materials"]) {
        Material M;
        M.name = m.value("name", "");
        if (m.contains("pbrMetallicRoughness")) {
            const json& p = m["pbrMetallicRoughness"];
            if (p.contains("baseColorFactor")) for (int i = 0; i < 4; i++) M.base[i] = p["baseColorFactor"][i].get<float>();
            if (p.contains("baseColorTexture")) {
                M.image = texImage(p["baseColorTexture"]);
                const json& bt = p["baseColorTexture"];
                if (bt.contains("extensions") && bt["extensions"].contains("KHR_texture_transform")) {   // Kachelung/Versatz/Drehung der Textur
                    const json& tt = bt["extensions"]["KHR_texture_transform"];
                    float ox = 0, oy = 0, sx = 1, sy = 1, r = tt.value("rotation", 0.0f);
                    if (tt.contains("offset")) { ox = tt["offset"][0].get<float>(); oy = tt["offset"][1].get<float>(); }
                    if (tt.contains("scale")) { sx = tt["scale"][0].get<float>(); sy = tt["scale"][1].get<float>(); }
                    float cs = std::cos(r), sn = std::sin(r);
                    float t[6] = {cs * sx, sn * sy, -sn * sx, cs * sy, ox, oy};
                    for (int i = 0; i < 6; i++) M.uvT[i] = t[i];
                }
            }
            M.metallic = p.value("metallicFactor", 1.0f);
            M.roughness = p.value("roughnessFactor", 1.0f);
            M.mrTexture = p.contains("metallicRoughnessTexture");
        }
        float es = 1.0f;
        if (m.contains("extensions")) {
            const json& ex = m["extensions"];
            if (ex.contains("KHR_materials_emissive_strength")) es = ex["KHR_materials_emissive_strength"].value("emissiveStrength", 1.0f);
            if (ex.contains("KHR_materials_clearcoat")) M.clearcoat = ex["KHR_materials_clearcoat"].value("clearcoatFactor", 0.0f);
            if (ex.contains("KHR_materials_transmission")) M.transmission = ex["KHR_materials_transmission"].value("transmissionFactor", 0.0f) > 0.2f;
            if (ex.contains("KHR_materials_pbrSpecularGlossiness")) {   // aeltere Exporte
                const json& sg = ex["KHR_materials_pbrSpecularGlossiness"];
                if (sg.contains("diffuseFactor")) for (int i = 0; i < 4; i++) M.base[i] = sg["diffuseFactor"][i].get<float>();
                if (sg.contains("diffuseTexture")) M.image = texImage(sg["diffuseTexture"]);
            }
        }
        // Faktoren sind in glTF linear, Texturen und das Spiel arbeiten in sRGB: umrechnen (sonst viel zu dunkel, z. B. Lack 0,035 -> 0,22)
        for (int i = 0; i < 3; i++) M.base[i] = std::pow(std::max(0.0f, M.base[i]), 1.0f / 2.2f);
        if (m.contains("emissiveFactor")) for (int i = 0; i < 3; i++) M.emissive[i] = m["emissiveFactor"][i].get<float>() * es;
        // Mit Emissionstextur ist der Faktor nur ein Multiplikator (Textur meist fast schwarz): dann gilt das Material nicht als Leuchte
        if (m.contains("emissiveTexture")) M.emissive[0] = M.emissive[1] = M.emissive[2] = 0;
        std::string am = m.value("alphaMode", "OPAQUE");
        M.alphaMode = am == "MASK" ? 1 : (am == "BLEND" ? 2 : 0);
        M.alphaCutoff = m.value("alphaCutoff", 0.5f);
        out.mats.push_back(M);
    }

    // Szene durchlaufen
    int scene = j.value("scene", 0);
    std::vector<int> roots;
    if (j.contains("scenes") && scene >= 0 && scene < (int)j["scenes"].size() && j["scenes"][scene].contains("nodes"))
        for (const json& n : j["scenes"][scene]["nodes"]) roots.push_back(n.get<int>());
    else for (int i = 0; i < (int)j["nodes"].size(); i++) roots.push_back(i);   // ohne Szene: alle Knoten (Kinder doppelt vermeiden)
    std::vector<std::string> path_;
    int depth = 0;
    std::function<bool(int, const M4&)> visit = [&](int ni, const M4& parent) -> bool {
        if (ni < 0 || ni >= (int)j["nodes"].size() || depth >= 64) return true;
        depth++;
        const json& n = j["nodes"][ni];
        M4 W = mulM(parent, nodeMatrix(n));
        path_.push_back(n.value("name", ""));
        if (n.contains("mesh")) {
            const json& mesh = j["meshes"][n["mesh"].get<int>()];
            // Normalen: inverse Transponierte des 3x3-Anteils; negative Determinante = gespiegelt (Umlaufsinn tauschen)
            double a = W.m[0], b = W.m[4], c = W.m[8], d = W.m[1], e = W.m[5], f = W.m[9], g = W.m[2], h = W.m[6], k = W.m[10];
            double det = a * (e * k - f * h) - b * (d * k - f * g) + c * (d * h - e * g);
            double inv[9] = {(e * k - f * h), -(d * k - f * g), (d * h - e * g), -(b * k - c * h), (a * k - c * g), -(a * h - b * g), (b * f - c * e), -(a * f - c * d), (a * e - b * d)};
            for (const json& pr : mesh["primitives"]) {
                int mode = pr.value("mode", 4);
                if (mode < 4 || !pr.contains("attributes") || !pr["attributes"].contains("POSITION")) continue;
                Prim P;
                P.names = path_;
                P.names.push_back(mesh.value("name", ""));
                P.mat = pr.value("material", -1);
                std::vector<float> pos, nrm;
                if (!C.floats(pr["attributes"]["POSITION"].get<int>(), 3, pos)) { err = C.err.empty() ? "POSITION nicht lesbar" : C.err; return false; }
                size_t nv = pos.size() / 3;
                if (pr["attributes"].contains("NORMAL")) C.floats(pr["attributes"]["NORMAL"].get<int>(), 3, nrm);
                if (pr["attributes"].contains("TEXCOORD_0")) C.floats(pr["attributes"]["TEXCOORD_0"].get<int>(), 2, P.uv);
                if (P.uv.size() != nv * 2) P.uv.clear();
                if (!P.uv.empty() && P.mat >= 0 && P.mat < (int)out.mats.size()) {
                    const float* t = out.mats[P.mat].uvT;
                    if (t[0] != 1 || t[1] != 0 || t[2] != 0 || t[3] != 1 || t[4] != 0 || t[5] != 0)
                        for (size_t i = 0; i < nv; i++) { float u = P.uv[i * 2], v = P.uv[i * 2 + 1]; P.uv[i * 2] = t[0] * u + t[1] * v + t[4]; P.uv[i * 2 + 1] = t[2] * u + t[3] * v + t[5]; }
                }
                P.p.resize(nv);
                for (size_t i = 0; i < nv; i++) {
                    double x = pos[i * 3], y = pos[i * 3 + 1], z = pos[i * 3 + 2];
                    P.p[i] = {(float)(W.m[0] * x + W.m[4] * y + W.m[8] * z + W.m[12]), (float)(W.m[1] * x + W.m[5] * y + W.m[9] * z + W.m[13]), (float)(W.m[2] * x + W.m[6] * y + W.m[10] * z + W.m[14])};
                }
                if (nrm.size() == nv * 3) {
                    P.n.resize(nv);
                    for (size_t i = 0; i < nv; i++) {
                        double x = nrm[i * 3], y = nrm[i * 3 + 1], z = nrm[i * 3 + 2];
                        // inv ist die Adjunkte (zeilenweise); Normale = adj^T * n
                        P.n[i] = normalize(Vec3{(float)(inv[0] * x + inv[1] * y + inv[2] * z), (float)(inv[3] * x + inv[4] * y + inv[5] * z), (float)(inv[6] * x + inv[7] * y + inv[8] * z)});
                        if (det < 0) P.n[i] = P.n[i] * -1.0f;
                    }
                }
                std::vector<uint32_t> raw;
                if (pr.contains("indices")) { if (!C.indices(pr["indices"].get<int>(), raw)) { err = "Indizes nicht lesbar"; return false; } }
                else { raw.resize(nv); for (size_t i = 0; i < nv; i++) raw[i] = (uint32_t)i; }
                for (uint32_t& r : raw) if (r >= nv) r = 0;
                if (mode == 4) P.idx = raw;
                else if (mode == 5) for (size_t i = 2; i < raw.size(); i++) { if (i % 2) P.idx.insert(P.idx.end(), {raw[i - 1], raw[i - 2], raw[i]}); else P.idx.insert(P.idx.end(), {raw[i - 2], raw[i - 1], raw[i]}); }
                else if (mode == 6) for (size_t i = 2; i < raw.size(); i++) P.idx.insert(P.idx.end(), {raw[0], raw[i - 1], raw[i]});
                if (det < 0) for (size_t i = 0; i + 2 < P.idx.size(); i += 3) std::swap(P.idx[i + 1], P.idx[i + 2]);
                if (!P.idx.empty()) out.prims.push_back(std::move(P));
            }
        }
        if (n.contains("children"))
            for (const json& c : n["children"]) if (!visit(c.get<int>(), W)) return false;
        path_.pop_back();
        depth--;
        return true;
    };
    if (!j.contains("scenes")) { // ohne Szene nur Wurzelknoten (die nicht Kind eines anderen sind)
        std::vector<char> child(j["nodes"].size(), 0);
        for (const json& n : j["nodes"]) if (n.contains("children")) for (const json& c : n["children"]) { int ci = c.get<int>(); if (ci >= 0 && ci < (int)child.size()) child[ci] = 1; }
        roots.clear();
        for (int i = 0; i < (int)child.size(); i++) if (!child[i]) roots.push_back(i);
    }
    for (int r : roots) if (!visit(r, ident())) return false;
    if (out.prims.empty()) { err = "keine Dreiecke gefunden"; return false; }
    return true;
}
} // namespace glb
