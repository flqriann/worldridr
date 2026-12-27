#pragma once
// glTF-2.0-Lader (.glb und .gltf mit .bin/Bildern daneben) fuer detaillierte Fahrzeugmodelle.
// Liefert alle Dreiecke in Modellkoordinaten (Knotentransformationen angewendet), dazu Materialien und dekodierte Bilder.
// Nicht unterstuetzt: Draco/meshopt-Kompression, Skinning/Animation, KTX2/WebP-Texturen (werden gemeldet bzw. ignoriert).
#include "common.h"
#include <cstdint>
#include <string>
#include <vector>

namespace glb {
struct Image { std::vector<uint8_t> rgba; int w = 0, h = 0; };
struct Material {
    std::string name;
    float base[4] = {1, 1, 1, 1};   // baseColorFactor (RGB schon nach sRGB umgerechnet)
    int image = -1;                 // Bild der Basisfarbe (Index in Model::images), -1 = keins
    float emissive[3] = {0, 0, 0};  // emissiveFactor * Staerke
    int alphaMode = 0;              // 0 OPAQUE, 1 MASK, 2 BLEND
    float alphaCutoff = 0.5f;
    float metallic = 1, roughness = 1;
    bool transmission = false;      // KHR_materials_transmission (Glas)
    bool mrTexture = false;         // Metall/Rauheit kommen aus einer Textur (Faktoren dann nur Multiplikator)
    float clearcoat = 0;            // KHR_materials_clearcoat
    float uvT[6] = {1, 0, 0, 1, 0, 0};   // KHR_texture_transform der Basisfarbe: u' = a*u + b*v + e, v' = c*u + d*v + f (in Prim::uv schon angewendet)
};
struct Prim {
    std::vector<std::string> names;  // Knotenpfad (Wurzel zuerst), dann Mesh-Name
    int mat = -1;
    std::vector<Vec3> p, n;          // n kann leer sein (dann flach schattieren)
    std::vector<float> uv;           // 2 je Eckpunkt, kann leer sein
    std::vector<uint32_t> idx;       // Dreiecke
};
struct Model {
    std::vector<Prim> prims;
    std::vector<Material> mats;
    std::vector<Image> images;
};
// maxTex: groessere Bilder werden auf diese Kantenlaenge verkleinert (Speicher)
bool load(const std::string& path, Model& out, std::string& err, int maxTex = 2048);
}
