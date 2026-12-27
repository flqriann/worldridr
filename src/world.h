#pragma once
#include "gfx.h"
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>

// Lokales Koordinatensystem: x = Osten, y = Hoehe (m ue. M.), z = Sueden. Ursprung = Startpunkt.
struct GeoRef {
    double lat0 = 0, lon0 = 0, mx0 = 0, my0 = 0, S = 1; // S = Meter pro Mercator-Einheit
    int gen = 0;
};

struct RoadSeg {
    float ax, az, bx, bz, hw, maxspeed;
    int8_t oneway;
    uint8_t klass, lanes, marked;
    int name;
    uint8_t ring = 0;   // Kreisverkehr: 1 = Aussenseite rechts der Laufrichtung, 2 = links, 0 = kein Kreisverkehr
    int64_t wid = 0;    // OSM-Weg-ID (fuer Hoehen-Overrides im Studio)
    float ya = -1e9f, yb = -1e9f;   // Fahrbahnhoehe an den Enden bei Bruecken/Tunneln/Rampen; -1e9 = folgt dem Gelaende
    // Fahrbahn liegt nicht immer mittig zur OSM-Linie (Abbiegespur auf einer Seite, placement=*): Versatz der Fahrbahnmitte
    // (+ = rechts der Richtung a->b) und halbe Breite an beiden Enden; hwA < 0 = ueberall hw
    float offA = 0, offB = 0, hwA = -1, hwB = -1;
};
inline float segOff(const RoadSeg& s, float t) { return s.offA + (s.offB - s.offA) * t; }
inline float segHw(const RoadSeg& s, float t) { return s.hwA < 0 ? s.hw : s.hwA + (s.hwB - s.hwA) * t; }
// Ampel (0), Stoppschild (1), Vorrang geben (2) - jeweils fuer eine Anfahrtsrichtung
struct Control {
    Vec3 pos;
    float dx, dz, hw;
    int type, group;
    float phase;
    bool oneway;
};
struct Poi { // Tankstelle (0) oder Supermarkt (1)
    int kind = 0;
    float x = 0, z = 0, ux = 1, uz = 0, price = 1.6f;
    std::string name;
};
struct TreePos { float x, y, z, rnd; }; // Strassenbaum (wird als Instanz gezeichnet)
// Verkehrsschilder aus den Kartendaten. kind: 0 Tempolimit (Rundschild), 1 Autobahn-Wegweiserbruecke mit Wechselanzeige (VMS), 2 Ausfahrtstafel an der Rampe,
// 5 Einbahnstrasse (Pfeil), 6 Einfahrt verboten, 7 Kreisverkehr + Vorrang geben, 8 Autobahn, 10 Fussgaengeruebergang,
// 11 Bake vor der Ausfahrt (value = 3/2/1 Streifen), 12 Vorwegweiser (value = Entfernung in m)
// (Stopp und Vorrang geben kommen aus den Control-Eintraegen)
struct SignDef {
    int kind = 0;
    Vec3 pos;                 // Strassenmitte bzw. Mastfuss (y = Fahrbahn-/Bodenhoehe)
    float tx = 1, tz = 0;     // Fahrtrichtung, fuer die das Schild gilt (Schild zeigt dem Verkehr entgegen)
    float hw = 4;             // halbe Fahrbahnbreite (Bruecke: Spannweite)
    int value = 0;            // Tempolimit bzw. Grundtempo der Autobahn
    int lanes = 2;
    uint32_t seed = 0;
    std::string ref, l1, l2, l3;   // Ausfahrtsnummer und bis zu drei Ziele
    std::string head, thru;        // Name der Anschlussstelle / des Knotens, Ziel der durchgehenden Fahrbahn
};
struct MapConflict { // Unklarheit in den Kartendaten (z. B. Spurzahl wechselt von 2 auf 3)
    std::string key, name;
    int64_t idA = 0, idB = 0;
    int lanesA = 0, lanesB = 0;
    double lat = 0, lon = 0;
};
struct Building {
    float minx, minz, maxx, maxz;
    std::vector<float> poly;
    bool solid = true;   // false: Dach/Carport/Ueberbau (beginnt erst in der Hoehe), keine Wand fuer die Kollision
};
struct RoadHit {
    bool found = false;
    float dist = 1e9f, side = 0, dx = 0, dz = -1, px = 0, pz = 0;   // side: Abstand von der Fahrbahnmitte (nicht von der OSM-Linie)
    float hwAt = 0, cOff = 0;                                         // halbe Fahrbahnbreite und Versatz der Mitte an dieser Stelle
    const RoadSeg* seg = nullptr;
    std::string name;
};

class World {
public:
    void init(const Config& cfg);
    void setOrigin(double lat, double lon);
    void update(Vec3 carPos, double now);
    void setView(const Mat4& vp, bool driving);   // Kamera (fuer "ausser Sicht"), driving = Auto faehrt (nahe Bereiche nicht mehr tauschen)
    int swapVersion() const;                      // zaehlt, wenn Bereiche mit neuen Hoehen ausgetauscht wurden
    void forSwappedSince(int ver, const std::function<void(float x0, float z0, float x1, float z1)>& fn) const;
    bool height(float x, float z, float& h);
    Vec3 normal(float x, float z);
    // yRef: Hoehe des Fahrzeugs (Boden); Strassen auf anderer Ebene (Bruecke ueber / Tunnel unter dem Fahrzeug) werden ignoriert
    RoadHit nearestRoad(float x, float z, float maxDist, int maxKlass = 7, float yRef = -1e9f);
    bool insideBuilding(float x, float z);
    void forControls(Vec3 p, float radius, const std::function<void(const Control&)>& fn);
    static int signalState(const Control& c, double t); // 0 rot, 1 rot-gelb, 2 gruen, 3 gelb
    void drawTerrain(int level, const Mat4& vp, Vec3 cam); // 0 fern, 1 mittel, 2 nah (nur Sichtbares)
    void forPoisNear(float x, float z, float r, const std::function<void(const Poi&)>& fn) const;
    void forTreesNear(float x, float z, float r, const std::function<void(const TreePos&)>& fn) const;
    void forSignsNear(float x, float z, float r, const std::function<void(const SignDef&)>& fn) const;
    void forLampsNear(float x, float z, float r, const std::function<void(const Vec3&)>& fn) const;   // Leuchtenkoepfe der Strassenlaternen
    int landAt(float x, float z) const;     // Landnutzung (OSM): -1 noch nicht geladen, 0 unbekannt, 1 Wald, 2 Acker, 3 Wiese/Park, 4 Obst/Wein, 5 bebaut
    int landVersion() const;                // zaehlt hoch, wenn neue Landnutzung geladen wurde
    int forestAt(float x, float z) const;   // 1 dunkle Waldflaeche im Satellitenbild, 0 sonst, -1 Bild noch nicht geladen
    bool osmReady(float x, float z) const;  // Strassen/Gebaeude der Kachel sind geladen
    std::vector<MapConflict> takeConflicts();              // neu erkannte Unklarheiten abholen
    void resolveConflict(const MapConflict& c, int lanes);
    // Strassenhoehe per OSM-Weg-ID ueberschreiben: mode 0 automatisch, 1 Boden (Rampe zwischen den Enden, fuer Unterfuehrungen), 2 Versatz in m
    bool roadHeightOverride(int64_t id, int& mode, float& delta);
    void setRoadHeight(int64_t id, int mode, float delta); // lanes > 0: Spurzahl setzen, 0: so lassen (wird gespeichert)
    void setQuality(int q);                       // 0 niedrig, 1 mittel, 2 hoch: Reichweite des Gelaendes
    void drawRoads(const Mat4& vp, Vec3 cam, float maxDist);
    void drawBuildings(const Mat4& vp, Vec3 cam, float maxDist);
    void drawDecks(const Mat4& vp, Vec3 cam, float maxDist);       // Fahrbahnen auf Bruecken (nach den Bauwerken, mit Tiefe)
    void drawWater(const Mat4& vp, Vec3 cam, float maxDist);
    bool ready(Vec3 p, double now);
    void toLatLon(float x, float z, double& lat, double& lon) const;
    void toLocal(double lat, double lon, float& x, float& z) const;
    const GeoRef& geo() const { return g; }
    std::string attribution() const;
    int pendingJobs() const;
    // Selbst gebaute Strassen (Editor) und befahrbare Objekte
    void setCustomRoads(const std::vector<Vertex>& verts, const std::vector<RoadSeg>& segs);
    void drawCustomRoads();
    int roadVersion() const;                          // aendert sich, wenn Strassen nachgeladen/entfernt wurden
    void collectSegs(std::vector<RoadSeg>& out) const; // alle geladenen Strassenabschnitte (fuer den Verkehr)
    // Strassenabschnitte / Gebaeude im Umkreis (fuer Minimap und Navigation)
    void forSegmentsNear(float x, float z, float r, const std::function<void(const RoadSeg&)>& fn) const;
    void forBuildingsNear(float x, float z, float r, const std::function<void(const Building&)>& fn) const;
    std::function<bool(float x, float z, float yRef, float& h)> surfaceHook;
    bool surface(float x, float z, float yRef, float& h); // Gelaende oder hoechste befahrbare Flaeche unter yRef
    Vec3 surfaceNormal(float x, float z, float yRef);
    struct Impl;
    bool canSwap(double mx0, double my0, double mx1, double my1) const;
    int needVer(double mx0, double my0, double mx1, double my1) const;
    void updateFineElev(double mx, double my, double now);

private:
    Impl* d = nullptr;
    GeoRef g;
};
