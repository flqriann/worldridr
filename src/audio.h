#pragma once
#include <string>
void audioInit(float volume);
void audioSet(float rpm, float load, float speedMs, bool horn);
void audioClick();
void audioRain(float level);
void audioEngine(int cylinders, bool diesel);
void audioSiren(float level);

// Klangprofil eines Fahrzeugs (je Modell, siehe carSoundProfile). Der synthetische Motor wird damit geformt;
// mit "wav" ersetzt eine Motoraufnahme (Schleife, aufgenommen bei wavRpm) den synthetischen Motor und wird mit der Drehzahl hoeher/tiefer.
struct EngineSound {
    int cylinders = 4;
    bool diesel = false, twoStroke = false;
    float boomHz = 95, bodyHz = 260, raspHz = 640;   // Resonanzen: Auspufftopf, Motorblock, Rasseln
    float pipe = 1.0f;                                 // Laenge des Auspuffrohrs (Kammfilter), 1 = ca. 1,2 m
    float muffler = 1.0f;                              // > 1: offener/heller, < 1: gedaempfter
    float volume = 1.0f;
    float hornHz[2] = {420, 505};
    std::string wav;                                   // optionale Motoraufnahme (Pfad)
    float wavRpm = 2000;
    bool operator==(const EngineSound& o) const {
        return cylinders == o.cylinders && diesel == o.diesel && twoStroke == o.twoStroke && boomHz == o.boomHz && bodyHz == o.bodyHz && raspHz == o.raspHz &&
               pipe == o.pipe && muffler == o.muffler && volume == o.volume && hornHz[0] == o.hornHz[0] && hornHz[1] == o.hornHz[1] && wav == o.wav && wavRpm == o.wavRpm;
    }
};
void audioProfile(const EngineSound& s);   // nur bei Aenderung wirksam (billig je Bild aufrufbar)
