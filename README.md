# worldridr

Fahrschul-Simulator auf echten Karten: Satellitenbilder, Höhenmodell und Straßennetz werden während der Fahrt
für jeden Ort der Welt nachgeladen. C++ (Engine, Physik), Lua (Fahrstunden, Regelprüfung), OpenXR (VR), SDL3 (Lenkrad).

## Bauen und starten

Voraussetzung: Visual Studio Build Tools mit C++-Workload (CMake und Ninja sind enthalten).

```bat
build.bat
run.bat
```

Optionen: `run.bat --vr`, `run.bat --place "Graz, Hauptplatz"`, `run.bat --chase`.

## Steuerung

| Aktion | Tastatur | Logitech G920 |
| --- | --- | --- |
| Lenken / Gas / Bremse | A D / W / S (oder Pfeiltasten) | Lenkrad / Pedale |
| Kupplung | X (nur ohne automatische Kupplung) | Kupplungspedal |
| Gang hoch / runter | Shift / Strg | Schaltwippe rechts / links, optional H-Schaltung |
| Motor starten (halten) / abstellen | I | Y |
| Handbremse | Leertaste | A |
| Blinker links / rechts, Warnblinker | Q / E, F | X / B |
| Gurt, Licht, Hupe | G, L, H | RSB, View, LSB |
| Kamera (Cockpit / außen), Umsehen | V, rechte Maustaste + Maus | Menü-Taste, Steuerkreuz |
| Zurück auf die Straße | R | Xbox-Taste |
| Ort wechseln (Name eingeben) | T | |
| Minimap-Zoom | N | |
| Fahrstunden-Menü | F1, dann Ziffer | |
| Lenkrad-Diagnose, VR neu zentrieren, Screenshot | F3, F5, P | |

Mit Tastatur kuppelt das Spiel automatisch. Sobald ein Lenkrad erkannt wird, gilt die echte Kupplung:
zu schnell kommen lassen = Motor abgewürgt. Einstellungen (Automatik, Achsen, Force Feedback) in `config.lua`.

**Esc** öffnet das Menü (Fahrstunden, Ort wechseln, Studio, Mehrspieler, Getriebe, Kamera).
Im Cockpit stehen Tempo, Drehzahl, Gang, Blinker und Tempolimit im 3D-Armaturenbrett, nicht in der Oberfläche.

## Weltkarte – Taste M oder Menü

Satellitenkarte mit Ortsnamen: ziehen zum Verschieben, Mausrad zum Zoomen, „Suchen“ springt zu einem Ortsnamen.
Ein Klick setzt das Ziel, Doppelklick, Enter oder „Hierhin teleportieren“ setzt das Auto dort auf die nächste Straße.


## Navigation und Minimap

Unten rechts zeigt eine **Minimap** (Fahrtrichtung oben, Straßen nach Klasse eingefärbt, Gebäudeumrisse). **N** schaltet den
Zoom um (150 m, 300 m, 700 m, aus). In der Weltkarte (**M**) einen Ort anklicken und **Navigation** wählen (oder nach einem Ort
suchen): die Route wird über OSRM (OpenStreetMap-Routing) berechnet und als blaues Band auf der Straße, in der Minimap und in
der Weltkarte angezeigt. Oben erscheinen Abbiegehinweis mit Entfernung, Restweg und Ankunftszeit; verlässt du die Route, wird
automatisch neu berechnet. **Beenden jederzeit, ohne das Ziel zu erreichen:** Knopf „Navigation beenden“ in der Weltkarte (**M**)
oder Esc-Menü → „Navigation beenden“.

**Wenn keine durchgehende Route möglich ist** (Meer, abgeschnittenes Straßennetz, Ziel ohne Straße in der Nähe), wird abschnittsweise
geroutet: wo es Straßen gibt, echte Route (blau), dazwischen **Luftlinie (orange, gestrichelt** in Minimap, Weltkarte und im 3D-Band),
am Ende wieder echte Route. Nahe Start und Ziel wird feiner geprüft, damit die Luftlinie dort kurz bleibt. Streckenlänge und Ankunftszeit
rechnen Straße (nach Routenzeit) und Luftlinie (47 km/h) getrennt. Bei Serverproblemen wird automatisch ein zweiter Routing-Server
(routing.openstreetmap.de) probiert; ist gar kein Dienst erreichbar, gibt es nur eine Luftlinie und alle 20 s einen neuen Versuch.
Zum Testen erzwingt die Umgebungsvariable `WR_NAV_SEGMENTED=1` die abschnittsweise Berechnung.
Zum Testen: `run.bat --dest 48.2085 16.3721`.

## Autos als .obj

Alle `.obj`-Modelle in `assets/cars` (mit `.mtl` und Farbtextur) werden geladen: Der Spieler fährt das in `config.lua`
(`car_model = "sedan"`) gewählte Auto, der Verkehr und die Mitspieler nutzen alle vorhandenen Modelle in wechselnden Farben.
Im Esc-Menü schaltet „Auto: …“ durch (letzter Eintrag „Eigenbau“ = das selbst erzeugte Modell).
Ein Modell wird automatisch ausgerichtet und skaliert. Räder müssen eigene Gruppen heißen, z. B. `wheel-front-left`,
`wheel-front-right`, `wheel-back-left`, `wheel-back-right` (dann drehen und lenken sie); die häufigste bunte Fläche gilt als
Lack und wird für Verkehrsautos umgefärbt. Mitgeliefert sind sechs Autos aus dem **Car Kit von Kenney** (CC0, siehe
`assets/cars/LICENSE-Kenney-CC0.txt`); weitere findest du auf kenney.nl oder opengameart.org. Im Cockpit bleibt das
eigene Armaturenbrett, außen siehst du das `.obj`-Auto.

## Gebäude und Straßen

Gebäude entstehen aus dem echten Grundriss mit Höhe (`height`, `building:levels`), Farben (`building:colour`, Material) und
Dachform (`roof:shape`: Sattel-, Walm-, Zelt-, Pult- und Kuppeldach). Fehlen Tags, werden Dachform und -höhe nach Gebäudeart und
Grundriss geschätzt; die Dachfarbe wird aus dem Luftbild abgelesen. Straßen sind geglättet (gerundete Kurven, Kreuzungen
bleiben exakt), haben Gehsteige, weiche Markierungen und folgen einem glatt interpolierten Höhenmodell.

## Hauptmenü, Einstellungen und Leistung

Das Spiel startet mit einem Hauptmenü (Spielen, Fahrstunden, Weltkarte, Mehrspieler, Einstellungen). **Esc** öffnet es jederzeit als Pause.
Die Oberfläche ist absichtlich ruhig: im Cockpit zeigt nur das Armaturenbrett etwas, außen ein kleines Tempofeld und ein kleines
Tempolimit. Fehlerpunkte erscheinen nur in Fahrstunden oder wenn „Fehlerpunkte“ in den Einstellungen eingeschaltet ist.

Für schwache Rechner: **Einstellungen → Grafik: Niedrig** (oder `quality = 0` in `config.lua`). Das senkt die Renderauflösung (70 %),
schaltet Spiegel und Detailrauschen ab, verkürzt die Sichtweite, reduziert Verkehr und Gelände und blendet alles Unsichtbare aus.
Einzeln einstellbar sind Auflösung, Spiegel, Sichtweite, Verkehr und Kantenglättung (diese gilt erst nach einem Neustart).
Alles wird in `settings.cfg` gespeichert.

## Polizei

Wer an roten Ampeln oder Stoppschildern vorbeifährt, einen Unfall baut oder deutlich zu schnell fährt, fällt der Polizei auf.
Eine Streife in der Nähe (oder ein neu losgeschicktes Fahrzeug) schaltet Blaulicht und Sirene ein und ordnet an anzuhalten.
Hältst du an, gibt es eine kurze Verkehrskontrolle. Fährst du weiter, beginnt die Verfolgung; sie endet, wenn du anhältst oder
die Polizei abhängst. In Fahrstunden und bei eingeschalteten Fehlerpunkten zählt eine ignorierte Anweisung als Fehler.
Abschalten: `police = false` in `config.lua` oder im Menü.

## Server und Mehrspieler

- **Spiel hosten** im Menü (Mehrspieler) oder `run.bat --host`: ein Spieler hostet, die anderen treten bei.
- **Eigenständiger Server** ohne Fenster: `server.bat --name "Mein Server" --port 27015 --max 8` (verteilt Positionen und Chat,
  braucht keine Grafik und kein Internet für Karten). Den UDP-Port freigeben.
- Im Menü findet **LAN-Server suchen** Spiele im lokalen Netz, beigetretene Adressen werden in `servers.txt` gemerkt.
- **Eingabetaste** öffnet den Chat, Beitritte und Abgänge meldet der Server. Namensschilder erscheinen nur in der Nähe.

## Startort, Fußgänger, Spiegel, Kartenfragen

- **Startort:** Standard (`start = "auto"` in `config.lua`) ist dein ungefährer Standort per IP-Adresse (Stadtgenauigkeit). Dafür wird
  beim Start der Dienst ipwho.is gefragt, das Ergebnis liegt 7 Tage in `cache/ip_location.json`. Wer das nicht möchte, trägt einen
  Ortsnamen oder Koordinaten ein. Das Auto startet auf einer befahrbaren Straße, nicht in Durchgängen oder vor Wänden.
- **Fußgänger** laufen auf den Gehsteigen und überqueren an Kreuzungen die Fahrbahn; KI-Autos halten dafür an. Wer einen Fußgänger
  anfährt, bekommt eine Meldung, einen Fehler (10 Punkte, falls Fehlerpunkte aktiv) und die Polizei wird aufmerksam.
  Anzahl: Menü → Einstellungen → Fußgänger.
- **Spiegel:** Die Seitenspiegel zeigen jetzt auch dein eigenes Auto (Flanke und Heck), wie in echt.
- **Polizei sichtbar:** Eine Verfolgerin startet hinter dir; oben steht ihr Abstand („180 m hinter dir“), auf der Minimap blinkt sie
  blau/rot (am Rand als Pfeil), im Spiegel siehst du das Blaulicht.
- **Kartenfragen:** Wechselt auf einer Straße die Spurzahl (z. B. von 2 auf 3), ist unklar, welche Angabe stimmt. Wenn du stehst,
  fragt das Spiel einmal nach (höchstens alle 25 Sekunden). Deine Antwort gilt dauerhaft für diese Straßenabschnitte und steht in
  `maps/map_overrides.json` (Datei löschen = Fragen wieder zulassen). „So lassen“ wird ebenfalls gespeichert.

## Autokatalog und eigene Modelle

Menü → **Autokatalog**: Liste aller Autos in `assets/cars` (plus „Eigenbau“), 3D-Vorschau zum Drehen mit der Maus, 15 Lackfarben
oder die Originalfarbe. Auswahl und Farbe werden gespeichert (`settings.cfg`). Eigene `.obj`-Autos einfach nach `assets/cars` legen,
auch ohne `.mtl` (Farben werden dann aus den Materialnamen abgeleitet, z. B. `crimson_paint`, `dark_grey`, `tire_black`). Räder dürfen aus
mehreren Teilen bestehen (`tire_FL`, `rim_FL`, `spoke0_FL` …), Leuchten (`ruby_emissive`, `amber_emissive`, `headlight_lens`) reagieren
auf Bremse, Blinker, Licht und Rückwärtsgang. Das Fußgängermodell liegt in `assets/pedestrians/pedestrian_walk.obj`.

## Tank, Tankstellen, Supermärkte, Moped und Motorrad

- **Tank und Geld:** Der Tank leert sich mit der Fahrt (Anzeige: Balken im Display bzw. unter dem Tempo, rot bei wenig Sprit); bei leerem Tank
  geht der Motor aus. **K** navigiert zur nächsten Tankstelle. Jede Fahrt beginnt mit **vollem Tank**; nur das Geld wird gespeichert.
- **Tankstellen** (aus OpenStreetMap, mit Dach, Zapfsäulen und Markenfarbe): anhalten, Motor aus (I), **J** zum Tanken, bezahlt wird pro Liter.
- **Supermärkte** (Werbesäule in Markenfarbe): anhalten und **J** nimmt einen **Lieferauftrag** an. Das Ziel liegt 1,2–2,8 km entfernt, die
  Navigation startet automatisch. Bezahlt wird nach Strecke, Pünktlichkeit und Fahrstil (Unfälle ziehen ab); davon bezahlst du den Sprit.
- **Moped und Motorrad:** im Autokatalog „Derbi Senda (Moped)“ (50 ccm, 6 Gänge, ca. 50 km/h) und „Motorrad 125“ (ca. 100 km/h). Eigenes
  Modell mit Fahrer, neigt sich in Kurven; im Cockpit sitzt du hinter dem Lenker. Auf der Straße fahren auch KI-Mopeds und -Motorräder.
- **Kreisverkehre** sind ein eigenes Modell: glatter Ring, Mittelinsel mit Bordstein (für Fahrzeuge ein Hindernis), Fußgänger laufen nur außen.
- Entwicklungsbau: Läuft das Spiel noch, ist `worldridr.exe` gesperrt. Mit `set WR_SUFFIX=_dev` vor `build.bat` entsteht `build\worldridr_dev.exe`.

## Zu Fuß, Auto sperren, Tastenbelegung, Motor

- **Aussteigen/Einsteigen: O** (Auto muss stehen). Zu Fuß: WASD (relativ zur Kamera), Shift rennt, rechte Maustaste dreht die Kamera. **Y** sperrt
  das Auto zu bzw. auf (Warnblinker-Quittung, funktioniert bis 30 m); ein abgesperrtes Auto lässt sich nicht betreten.
- **Angefahren werden:** Fahrzeuge (und du als Fußgänger) werden bei einem Aufprall zu Ragdolls mit Verlet-Physik: sie fliegen, überschlagen sich und
  rutschen aus. Als Fußgänger wird dir danach schwarz, du stehst an der Stelle wieder auf.
- **Tastenbelegung:** Einstellungen → „Tasten belegen“: Aktion anklicken, neue Taste drücken, „Alle auf Standard“ setzt zurück.
- **Motor:** Einstellungen → Motor Benzin/Diesel. Der Diesel hat viel Drehmoment im Leerlauf und rollt nur mit der Kupplung los; der Benziner hat einen
  Leerlaufregler mit begrenzter Reserve und würgt bei zu schnellem Einkuppeln verzögert ab. Die Kupplung hat einen Schleifpunkt.
- **Polizei:** Sie reagiert nur auf Verstöße, die eine Streife in der Nähe (≤ 55–80 m, freie Sicht) wirklich sehen konnte. Dann fährt sie unauffällig
  hinterher (kein Blaulicht), überholt irgendwann mit Blaulicht und fährt rechts ran, um dich zum Anhalten zu bringen.
- **Insassen:** Fahrer (und teils Beifahrer) sitzen in den Autos und wackeln mit Beschleunigung und Kurven; dein Fahrer dreht den Kopf mit der
  Kamera bzw. dem VR-Headset. **Bäume, Laternen, Kreuzungsflächen und Hangschummerung** beleben Straßen und Gelände.
## Verkehr

KI-Fahrzeuge fahren auf dem echten Straßennetz und auf selbst gebauten Straßen. Sie halten Abstand, halten an
roten Ampeln und Stoppschildern, blinken beim Abbiegen und beachten den Vorrang (höherrangige Straße, sonst
rechts vor links). Nimmst du einem Fahrzeug den Vorrang, gibt es Fehlerpunkte; ein Zusammenstoß zählt als Unfall.
Anzahl in `config.lua` (`traffic = 22`, 0 = aus) oder im Menü ein-/ausschalten.

## Studio (Editor) – derzeit abgeschaltet (eigene Anwendung); zum Testen `WR_STUDIO=1` setzen

Aufbau wie in Roblox Studio / Blender: links **Einfügen** und **Explorer** (Objektliste), rechts **Eigenschaften**,
oben Speichern, Rückgängig/Wiederholen, Werkzeuge, Raster und der Schalter **Bearbeiten (Tab)**.

| Aktion | Bedienung |
| --- | --- |
| Kamera | rechte Maustaste halten + W A S D, Q/E (Shift schnell); **mittlere Taste** kreist um die Auswahl, Shift+mittlere Taste verschiebt; Mausrad zoomt zum Mauszeiger; **F** springt auf die Auswahl |
| Einfügen | Block, Zylinder, Keil, Kugel, **Treppe, Dach, Pyramide, Kegel, Platte, L-Winkel** (frei bearbeitbare Meshes) und eigene `.obj`-Modelle aus `assets/models` |
| Auswählen / verschieben | anklicken (auch in der Explorer-Liste), am Objekt ziehen oder an den farbigen Pfeilen ziehen |
| Werkzeuge | 1 Bewegen, 2 Drehen, 3 Skalieren, 4 Straße |
| Raster | Knopf „Raster“ schaltet 0,25 / 0,5 / 1 / 2 m / aus; Strg beim Ziehen kehrt es um. Drehen rastet in 15°-Schritten ein |
| Eigenschaften | Position X/Höhe/Z, Drehung, Größe mit −/+ (Schrittweite = Raster), „Fest“, Duplizieren, Löschen, Textur durchschalten |
| Farben | RGB-Regler, 12 Grundfarben, **„+ Merken“** legt eigene Farben an (werden in der Karte gespeichert) |

### Mesh bearbeiten (Tab)

Mit **Tab** (oder „Bearbeiten“) wird das gewählte Objekt zum Mesh; Block, Zylinder, Keil und Kugel werden dabei umgewandelt.
Mit **1 / 2 / 3** wählst du Punkte, Kanten oder Flächen.

| Taste | Wirkung |
| --- | --- |
| Klick, Shift+Klick, Rahmen ziehen | auswählen / mehrere / Bereich |
| Pfeil am Auswahlzentrum ziehen | entlang einer Achse verschieben |
| **G / R / S** | verschieben, drehen, skalieren (Blender-Stil); **X / Y / Z** sperrt die Achse, **N** = Flächennormale, Zahl tippen = exakter Wert, Klick/Enter bestätigt, Esc/Rechtsklick bricht ab |
| **E** | ausgewählte Flächen extrudieren (danach direkt entlang der Normale ziehen) |
| **U** | Fläche teilen, **X / Entf** löschen, **F** Fläche aus gewählten Punkten, **V** Flächen umdrehen, **A** alles / nichts |
| Farbe | gilt für die gewählten Flächen (ohne Auswahl für das ganze Objekt) – jede Fläche hat ihre eigene Farbe |

Straßen: Werkzeug 4, Typ wählen, Punkte klicken, Enter oder Rechtsklick beendet; Punkt nahe an einen vorhandenen Punkt klicken
rastet ein (Kreuzung/Verlängern); Brücke/Rampe über „+ 0,5 m“ oder Bild auf/ab am Straßenpunkt.
Sonstiges: Strg+D duplizieren, Entf löschen, Strg+Z / Strg+Y rückgängig / wiederholen, Strg+S speichern,
„Testfahrt“ setzt das Auto an die Blickposition. Eigene Texturen (`.png`/`.jpg`) nach `assets/textures`.

Gespeichert wird in `maps/welt.json` mit Geokoordinaten (inklusive Mesh-Flächen und Farben); die Karte wird beim Start geladen.
Gebaute Straßen haben Tempolimit, Spuren und Gehsteige und zählen für die Regelprüfung wie echte Straßen.
Feste Objekte sind Hindernis und Untergrund: Rampen, Podeste und **Treppen** (Mesh) kann man befahren bzw. zu Fuß hochgehen.

## Kollisionen, Wasser, Straßenhöhe

- **Kollisionen:** Spieler, KI-Autos und Mitspieler sind Rechtecke mit Masse, Drehimpuls und Reibung. Ein Treffer am Heck oder in
  die Flanke dreht das andere Auto (PIT-Manöver gehen); getroffene KI-Autos fahren als freie Körper weiter, schleudern,
  stoßen weitere Autos an und reihen sich danach wieder in den Verkehr ein.
- **Wasser:** Seen, Flüsse, Kanäle und Bäche kommen aus OpenStreetMap und werden mit Himmelsspiegelung gezeichnet.
- **Straßenhöhe (Studio, Taste 5):** Straße anklicken und „Boden / Unterführung“ oder ±1 m wählen. Für Unterführungen, die das Höhenmodell
  als Brücke zeigt. Gespeichert in `maps/map_overrides.json`.
- **Glatte Fahrbahnen:** Jede Straße hat ein eigenes Höhenprofil: das Höhenmodell (ca. 25 m Raster, mit Resten von Gebäuden und Bäumen) wird entlang
  der Straße geglättet (lokale lineare Regression, σ 8–16 m), gemeinsame Knoten bekommen dieselbe Höhe. Die Fahrbahn ist quer eben; das Gelände wird
  daneben angepasst (Sohle bis 4,5 m neben dem Rand, dann Böschung), in der Grafik und in der Physik gleich. Auto, KI-Verkehr und Fußgänger verwenden
  dieselbe Fläche; überlappende Fahrbahnen (Abzweige, Rampen) werden nach Nähe gemischt statt hart umgeschaltet. Testhilfe: `WR_ROADCHECK=1` schreibt nach
  20 s die Unebenheit aller Straßen im Umkreis von 600 m ins Log (`=2` zusätzlich jede Stelle mit Knick oder über 16 % Steigung).
- **Brückenköpfe und Unterführungen:** Kurze Tunnel (unter 150 m) gelten als überdeckte Unterführung: die Fahrbahn wird abgesenkt statt die Straße darüber
  anzuheben, unter kreuzenden Straßen liegt eine Betonplatte. Ebenerdige Straßen unter einem Brückenende sinken bis 4,5 m ab. Straßenbahngleise auf
  Brücken erzeugen keine eigene Bahnbrücke mehr. Der Aufschlag über der Grundhöhe ist auf 10 m begrenzt (vorher schaukelten sich Stockwerke bis 90 m auf).
- **Verfolgerkamera** rückt näher ans Auto, wenn ein Gebäude oder Gelände im Weg ist. **Absturzprotokoll:** bei einem Absturz stehen Funktion, Datei
  und Zeile am Ende von `worldridr.log`.

## Feine Höhen (Zoom 14) und Spurlage

- **Höhenmodell:** Überall Terrarium Zoom 12 (in Österreich ca. 26 m Raster). Im Umkreis von 1,5 km um das Auto werden an Hängen, Ufern, Dämmen und
  Einschnitten zusätzlich die Zoom-14-Kacheln geladen (dort steckt das amtliche 10-m-DGM; Cache `cache/elev/14_x_y.png`). Flach ist eine Kachel, wenn sich
  benachbarte Zoom-12-Pixel um weniger als 1,5 m unterscheiden; dort wird nichts nachgeladen. Zum Rand nicht aktiver Nachbarn wird über ca. 260 m weich
  auf Zoom 12 übergeblendet (keine Sprünge an Kachelgrenzen). Pixelwerte gelten jetzt für die Pixelmitte (vorher lag das Gelände ca. 13 m versetzt).
- **Fester Datenstand:** Straßenprofile, Geländeanpassung und Geländenetz eines Chunks werden aus einem festen Stand gebaut; die Physik nutzt den Stand des
  Chunks, in dem sie rechnet. Neue Zoom-14-Kacheln werden nie unter dem Auto aktiviert (mindestens 250 m Abstand); betroffene Chunks und Geländekacheln
  werden neu gebaut und erst getauscht, wenn sie außer Sicht oder über 900 m entfernt sind. Vor dem Losfahren wartet der Start auf die feinen Höhen am Ort.
- **Spurlage:** Zusatzspuren kommen auf ihre echte Seite: Linksabbieger links, Rechtsabbieger rechts (`turn:lanes`), ohne Angabe innen. `placement=*`
  (left_of/middle_of/right_of) legt fest, wo die OSM-Linie zu den Spuren liegt. Jeder Fahrbahnrand läuft am Übergang einzeln auf den Rand der Fortsetzung
  zu; Abbiegespuren laufen nur am Anfang ein und reichen bis zur Haltelinie. Kurze Abschnitte mit echter Abbiegespur werden nicht mehr an die Nachbarn
  angeglichen. Markierungen, Spurpfeile, Physik (`RoadSeg::offA/offB/hwA/hwB`, `RoadHit::side` von der Fahrbahnmitte) und KI-Verkehr nutzen dieselbe Lage.
- Testhilfe: `WR_ROADCHECK=1` meldet zusätzlich `LANECHECK` (Sprünge der rechten Spur an Abschnittsgrenzen, alt/neu), `=2` jede Stelle einzeln.

## 3D-Wahrzeichen, Straßen über dem Gelände, Unterführungen, Kantenglättung

- **Wahrzeichen:** Je Kachel werden die OSM-Bauteile (`building:part`, „Simple 3D Buildings“) geladen (Cache `cache/osm/parts_14_x_y.json`): Höhe,
  Unterkante (`min_height`, `building:min_level`) und Dachform (Turmhelm, Kuppel, Pult-, Sattel-, Walmdach; Dachhöhen bis 150 m). Deckt ein Gebäude
  zum Großteil aus Teilen ab, wird es nur aus den Teilen gezeichnet (Stephansdom mit 138-m-Südturm, Peterskirche mit Kuppel usw.). Kirchen haben eine
  Steinfassade ohne Fensterraster. Echte 3D-Modelle (z. B. von Sketchfab) werden nicht automatisch geladen: Lizenz und Download sind dort nicht frei.
- **Straße immer über dem Gelände:** Harte Regel im Geländenetz und in der Physik (`carveHeight`): Berührt eines der sechs Dreiecke um einen
  Netzpunkt das Fahrbahnband (inkl. Gehsteig), liegt der Punkt nicht höher als die Fahrbahn. Gilt für alle Straßen mit eigener Höhe, auch für Brücken
  (Brückenköpfe), Unterführungen und Studio-Overrides; grobe Geländestufen schreiben ohnehin keine Tiefe. `WR_ROADCHECK` meldet dazu `UEBERDECKT`.
- **Unterführungen aus mehreren Stücken** (z. B. Wiener Neustadt, Kollonitschgasse/Zehnergasse unter der Südbahn) gelten als eine Durchfahrt:
  Sollhöhe über die ganze Kette, untere Hülle mit höchstens 8 % Steigung (kein Buckel unter dem Damm). Der Studio-Override „Boden“ legt eine gerade
  Rampe zwischen den äußeren Portalen auf Höhe der Zufahrten (vorher Rampe über den Damm und Stufen an den Portalen). Testhilfe: `WR_WAYDBG=<OSM-ID>`.
- **Kantenglättung:** Bei eingeschalteter Kantenglättung (Standard ab Qualität „mittel“) wird die Szene mit 4-facher Abtastung gezeichnet und beim
  Hochskalieren mit FXAA geglättet; das wirkt auch bei Renderauflösung unter 100 % (vorher dort ohne Wirkung). Chrom ist etwas rauer (kein Flimmern).
- **Bodenschatten** der Fahrzeuge: weich auslaufendes, abgerundetes Rechteck statt eines halbtransparenten schwarzen Vierecks.
- Testhilfe: `WR_SKYCAM=hoehe,abstand,neigung,drehung` setzt die Verfolgerkamera frei (Luftbilder für Tests).

## Brücken, Tunnel, Rampen und Spuren

- **Höhenführung:** `bridge=*`, `tunnel=yes` und `layer=*` aus OpenStreetMap werden ausgewertet. Brücken sind eine Gerade zwischen den Enden (über Tälern
  frei schwebend) mit Fahrbahnplatte, Geländer und Pfeilern (nie auf einer Straße darunter); über kreuzenden tieferen Straßen halten sie 5,6 m Abstand,
  die Straßen davor steigen mit höchstens 5,5–10 % an (Rampen mit Dammböschung). Tunnel liegen unter dem Gelände in einer Röhre. Die Physik (Auto, Verkehr,
  Fußgänger) nutzt dieselbe Höhe; die Straßenerkennung (Tempolimit, Spur) ignoriert Straßen auf anderer Ebene.
- **Spuren:** Die Mittellinie liegt nach `lanes:backward` bzw. `lanes:forward` (z. B. 2+1 Spuren), Abbiegepfeile kommen aus `turn:lanes` (8 m und 22 m vor der
  Kreuzung). Fehlt `lanes`, wird die Spurzahl von der eindeutigen Fortsetzung derselben Straße übernommen. Ändert sich die Spurzahl wirklich, verjüngt bzw.
  weitet sich die Straße als Keil (28 m innerorts, 50 m, 90 m auf Schnellstraßen) statt zu springen.
- Grenzen: Gleise und Flüsse unter Brücken sind nicht in den Daten (kein Mindestabstand, die Brücke läuft nur zwischen ihren Enden); Brücken haben optisch ein
  Geländer, aber man kann seitlich hinunterfahren. Testhilfe: `WR_EDCAM="x,hoehe,z,gieren,nicken"` setzt die Studio-Kamera (zusammen mit `--editor --tp lat lon`).

## Motor: Motorbremse, Überdrehen, Schaden

- **Motorbremse** aus Reibung nach Chen/Flynn plus Ladungswechselverlusten und Getriebeverlusten: etwa 35 Nm bei 3000/min, 60 Nm bei 6000/min (Diesel mehr).
  Im 3. Gang bei 72 km/h bremst das Auto im Schub mit etwa 0,7 m/s².
- **Money-Shift:** Wird der Motor beim Runterschalten über die Kupplung weit über den Begrenzer getrieben, nimmt er Schaden (ab Begrenzer + 300/min),
  weit darüber (über das 1,35-fache) frisst er sich fest: die Antriebsräder blockieren, das Auto bremst hart. Dazu Fehlerpunkte in Fahrstunden.
- **Reparieren:** Taste **R** (auch Lenkrad-Reset) repariert den Motor und setzt das Auto zurück auf die Straße. Liegt das Auto auf der Seite, kommt ein Hinweis.
- Die Fahrphysik begrenzt jetzt Federkräfte, Tempo (306 km/h) und Drehraten und setzt bei ungültigem Zustand (NaN, Katapult) auf den letzten guten Stand zurück.
- **Motorklang:** Zündimpulse je Zylinder durch Auspuff (Rohrresonanz, Schalldämpfer), Ansauggeräusch, Ventiltrieb/Dieselnageln, Schubbetrieb und unrunder Leerlauf, Reifen- und Windgeräusch, Regen.
- Test: `run.bat --drivetest` (Schub in verschiedenen Gängen, Money-Shift mit Protokoll in der Konsole).

## Bäume und Wälder

- Sechs prozedurale Arten (Linde, Buche, Birke, Fichte, Kiefer, Pappel) mit Stamm, Ästen und Kronen aus vielen **Blattkarten**: eine beim Start erzeugte
  Textur mit einzelnen Blättern bzw. Nadelzweigen (Alpha-Test), weich beleuchtet mit durchscheinendem Gegenlicht. Bis 220 m volles Modell, dahinter
  wenige große Karten (Instanced Rendering). Die alten kantigen `assets/trees/*.glb` werden nicht mehr verwendet.
- **Wald nur auf Waldflächen:** Landnutzung aus OpenStreetMap (`landuse=forest`, `natural=wood`, Acker, Wiese, Obst/Wein, bebaut) wird je Kachel auf ein
  ca. 5-m-Raster gezeichnet (Cache `cache/osm/land_14_*.json`). Auf Äckern, Wiesen, Parks und bebauten Flächen stehen keine Waldbäume mehr; nur wo
  OSM nichts kennt, entscheidet wie früher das dunkelgrüne Satellitenbild.
- **Feldfarben:** Blasse bzw. verschneite Luftbilder (Winteraufnahmen) werden auf Äckern (Farbe je Parzelle), Wiesen und im Wald in passende Farben
  umgefärbt; die Struktur des Bildes bleibt erhalten.

## Schilder, Wechselverkehrszeichen, Abfahrten

- Tempolimit-Schilder aus `maxspeed`-Änderungen, Autobahn-Wegweiserbrücken mit Anzeige (`destination`, `junction:ref`) 420 m vor Abfahrten. Die
  Anzeigen wechseln simuliert (Aus / 100 / 80 / 60 + STAU / Spur gesperrt); das angezeigte Limit zählt für HUD und Fahrstunden. Test: `WR_VMS=1..4`.
- Rampen (`*_link`) werden von der Hauptfahrbahn seitlich getrennt (Abstand wächst über ca. 90 m) statt sich zu überlagern.
- Mehrspieler: Das Paket enthält jetzt Kopfdrehung der Spieler (VR-Kopf folgt dem echten Kopf); alle müssen dieselbe Version nutzen.

## Tageszeit und Wetter

- Einstellungen → **Tageszeit** (Jetzt / Morgen / Mittag / Abend / Dämmerung / Nacht), **Wetter** (Klar, Wolkig, Regen, Nebel, Gewitter, Schnee) und **Zeitablauf**
  (Uhr steht, Echtzeit, 30-fach, 120-fach). Sonne, Mond, Sterne, Himmelsfarben, Dämmerung, Nebel, Regen-/Schneepartikel und beleuchtete Fenster folgen daraus.
- Bei Dunkelheit schalten Licht und Scheinwerferkegel automatisch ein (Taste für Licht wie gewohnt). Nasse Straße und Schnee senken die Haftung (bis ca. 50 %).
- Mehrspieler: Der Host bestimmt Tageszeit und Wetter für alle.
- **Echte Zeit & Wetter am Ort** (Einstellungen): Uhrzeit, Sonnenstand (Höhe und Richtung nach Datum und Ort) und das aktuelle Wetter am Kartenort
  (open-meteo.com, alle 15 min; gesendet werden nur die Koordinaten der Karte). Tageszeit, Wetter und Zeitablauf sind dann fest.
- **Nacht:** dunkleres Umgebungslicht, **Straßenlaternen** nur innerorts (Straßen mit Gehsteig oder Tempo 50) mit Dämmerungsschalter: die 24 nächsten
  beleuchten Straße, Gelände, Gebäude, Bäume und Autos (warmes Licht, auf nasser Straße stärker), alle bis 450 m zeigen einen Lichthof.
- Testhilfen: `WR_HOUR=22.5` (feste Uhrzeit), `WR_REALENV=1` (echte Zeit und Wetter).

## Verkehr und Fußgänger im Mehrspiel

Der Host simuliert KI-Verkehr und Fußgänger und schickt sie mit 10 Hz an alle Mitspieler; die sehen genau dieselben Fahrzeuge und Personen (auch Unfälle
von Fußgängern). Grenze: Der Verkehr entsteht rund um den Host; ein Mitspieler weit entfernt vom Host (oder auf einem eigenständigen Server ohne Host-Spieler)
sieht keinen gemeinsamen Verkehr, sondern fährt wie im Einzelspiel mit lokal simuliertem. Mitspieler bewegen sich jetzt ohne Ruckeln (Fortschreibung + weiches Nachführen).

## Schilder, Wegweiser, Unterführungen (Stand 14.11.)

- **Schilder in echten Formen:** Stopp (Achteck), Vorrang geben (Dreieck), Tempolimit, Einbahn, Einfahrt verboten, Kreisverkehr (mit Vorrang geben),
  Autobahn-Beginn, Fußgängerübergang (dazu Zebrastreifen auf der Fahrbahn aus `crossing=zebra/marked`). Nachts leicht gedimmt.
- **Autobahn/Schnellstraße:** an jeder Ausfahrt Vorwegweiser (1000 m), Wegweiserbrücke mit Wechselanzeige (450 m), Baken (300/200/100 m) und
  Ausfahrtstafel an der Rampe. Ziele aus `destination`, sonst aus der Straße, zu der die Rampe führt; Name der Anschlussstelle aus `motorway_junction`.
- **Unterführungen:** Straßen mit `layer<0`/`covered=yes` und Straßen unter Bahnbrücken werden abgesenkt (mind. 4,8 m unter den Gleisen),
  das Gelände wird ausgeschnitten, die Bahnbrücke als Platte mit Schienen gezeichnet.
- **Brücken:** Die Fahrbahn auf Brücken wird nach der Brückenplatte gezeichnet (Markierungen bleiben sichtbar); Dammböschungen sind geglättet.
- **Kachelgrenzen:** OSM-Abfrage mit 450 m Rand, damit Höhen an Kachelgrenzen übereinstimmen (Zwischenspeicher jetzt `cache/osm2`).
- **Himmel:** grobe Geländestufen werden um die Kamera abgesenkt, wenn die feine geladen ist (kein braun-graues Flackern mehr am Himmel).
- **Wasser:** liegt als Tuch auf dem Gelände, offene Umrisse und Bäche/verrohrte Gewässer werden nicht mehr gefüllt.

## Studio: Straßen wie in Cities Skylines, gemeinsames Bauen

- Straßen rasten an Punkten **und mitten auf bestehenden Straßen** ein; dort entsteht automatisch eine Kreuzung mit ausgerundeten Ecken,
  durchlaufenden Gehsteigen, Haltelinien und Richtungspfeilen je Spur (aus den möglichen Abbiegerichtungen berechnet).
- Straßenende anklicken: **Richtungspfeile je Spur** einstellen (automatisch, links, geradeaus, rechts, Kombinationen, kein Pfeil).
- **Mehrspieler:** Änderungen im Studio gehen an alle Mitspieler (über den Host), Neue bekommen beim Beitreten den Kartenstand des Hosts.
  Gespeichert wird nur, wer auf „Speichern“ drückt. Bei gleichzeitigen Änderungen gilt die letzte.
- Testhilfe: `WR_MAP=pfad` lädt/speichert eine andere Kartendatei.

## Spurketten und Linux

- **Spurketten:** Spurzahl und Breite laufen entlang einer Straße stetig. Kurze Ausreißer (< 60 m, beide Nachbarn gleich) übernehmen die Spurzahl der
  Nachbarn. Wo die Spurzahl wirklich wechselt, wird der breitere Abschnitt über bis zu 1,5-fache Keillänge (bis 85 % seiner Länge) schmaler; dabei sinkt die
  **Spurzahl im Shader stetig mit der Breite**, die Spurbreite bleibt gleich und die äußerste Spur läuft aus, statt dass Linien springen.
- **Linux (experimentell):** `cmake -S . -B build -G Ninja && cmake --build build` mit SDL3-Abhängigkeiten, OpenGL und libcurl; ohne VR.
  Die GitHub-CI baut nur noch Windows; Linux muss man selbst bauen.

## Mehrspieler (Details)

Menü → Mehrspieler → „Spiel hosten“ zeigt die eigene Adresse; die anderen wählen „Beitreten“ und tippen sie ein.
Oder per Kommandozeile: `run.bat --host --name Anna` und `run.bat --join 192.168.0.40 --name Ben`.
Im selben Netzwerk geht das direkt. Über das Internet muss der Host den UDP-Port 27015 freigeben
(oder alle nutzen ein VPN wie Tailscale). Die Autos fahren durcheinander hindurch (keine Kollision zwischen Spielern),
und jeder sieht nur seine eigene `maps/welt.json`.

## VR (Meta Quest über Meta Horizon Link)

1. Meta Horizon Link (PC-App) starten, Quest per Link/Air Link verbinden.
2. In der PC-App unter Einstellungen → Allgemein „Meta Horizon Link als aktive OpenXR-Laufzeit festlegen“.
3. `run.bat --vr` starten, Headset aufsetzen, mit F5 die Sitzposition zentrieren.

## Daten

- Satellitenbilder: Esri World Imagery (Standard) oder Google Map Tiles API (`google_maps_api_key` in `config.lua`)
- Straßen, Gebäude, Ampeln, Tempolimits: OpenStreetMap über die Overpass-API
- Höhen: Mapzen/AWS Terrain Tiles
- Alles wird unter `cache/` zwischengespeichert (Google-Kacheln nicht).

## Eigene Fahrstunden

Eine Fahrstunde ist eine Lua-Tabelle mit `title` und `steps` (siehe `scripts/lessons`). Jeder Schritt hat einen `text`
und eine Funktion `done(ctx)`, die den Zustand in der Tabelle `car` prüft (`speed_kmh`, `rpm`, `gear`, `clutch`,
`blinker`, `on_road`, `speed_limit`, `lane_offset`, ...). Neue Datei in `scripts/main.lua` eintragen.

## Kartenformat (Git) und World Studio

Karten liegen als Ordner im Format **worldridr-map** vor (Standard: `maps/world`, anderer Ordner mit `WR_MAPDIR=pfad`): ein Manifest
`worldridr-map.json` plus eine Datei pro Kachel in `tiles/` mit je einer Zeile pro Objekt/Straße, sortiert und gerundet. Das ist
für Git gemacht: kleine Diffs, kaum Merge-Konflikte (andere Gegend = andere Datei), jeder kann per Pull Request Änderungen vorschlagen.
Existiert der Ordner, lädt das Spiel ihn statt `maps/welt.json`, und das Studio (F2, Strg+S) speichert wieder dorthin (neue Objekte
bekommen eine stabile ID). Erstellt und bearbeitet werden Karten auch mit dem eigenständigen **World Studio**
(Repository `worldridr-editor`, Format-Beschreibung in `FORMAT.md`). Die alte `maps/welt.json` lässt sich dort über *Datei → Import* übernehmen.
Liegt im Kartenordner eine `terrain.json` (Gelände aus dem Studio), nutzt das Spiel diese Höhen statt der Online-Daten; Modelle aus `<Karte>/assets/models` werden im Studio-Menü mit angeboten.

## Update-Rückfrage (GitHub)

Beim Start und danach alle 10 Minuten fragt das Spiel im Hintergrund GitHub (`flqriann/worldridr`, Zweig `main`), ob es Neues gibt.
Gibt es eine neuere Version, erscheint oben eine Rückfrage: **Herunterladen**, **Später** oder **Überspringen** (diese Version nie wieder anbieten).
Mit Git-Checkout läuft `git pull --ff-only` (bricht ab statt lokale Änderungen zu überschreiben); sonst wird ein ZIP nach `update/` geladen.
Hat sich Programmcode geändert, einmal `build.bat` ausführen und neu starten; Karten, Assets und Skripte gelten ab dem nächsten Start.
Abschalten mit `WR_UPDATE=0`, anderes Repository mit `WR_UPDATE_REPO=besitzer/name` (`WR_UPDATE_BRANCH` für den Zweig).
