# Flugzeugradar

Die Flugzeuge, die gerade rund um dein Zuhause am Himmel sind, auf einem Radar, mit Foto und Route des nächsten.

- **Ein Radar, der dunkel bleibt**, im hellen wie im dunklen Design, mit einem Ring bei einem und bei zwei Dritteln der
  Reichweite, Norden oben und deinem Zuhause in der Mitte. Jedes Flugzeug zeigt in seine Flugrichtung; das nächste
  leuchtet, mit seinem Namen daneben.
- **Antippen macht ihn live.** Fünf Minuten lang, oder so lange du willst, dann pausiert er bis zum nächsten Antippen.
  Ein pausierter Radar fragt nichts im Internet ab, also hat adsb.lol keinen Grund, dich zu sperren.
- **Sie bewegen sich.** Solange er live ist, kommen etwa jede halbe Minute neue Positionen, und dazwischen schiebt der
  Bildschirm jedes Flugzeug jede Sekunde mit seinem Tempo auf seinem Kurs weiter.
- **Je größer die Kachel, desto mehr zeigt sie.** Ein Feld zeigt den Radar und das nächste Flugzeug. Größere Kacheln
  zeigen dazu Route, Entfernung, Höhe und Tempo, und das Foto, wo Platz ist.
- **Noch ein Tippen öffnet den ganzen Himmel.** Die Karte zeigt den Radar groß und eine Liste der Flugzeuge, das nächste
  zuerst. Tippe eines an, auf dem Radar oder in der Liste, und du siehst Foto, Fluggesellschaft und Typ, woher es kommt
  und wohin es fliegt, und seine Werte.

## Einrichten

1. Füge das Plugin in der Tessera-App einem Bildschirm hinzu.
2. Lege die Kachel Flugzeugradar auf eine Seite.
3. Er steht bei dir zu Hause (die Zone Zuhause von Home Assistant), außer du wählst in den Einstellungen der Kachel einen
   anderen **Ort**: eine Zone, oder eine Person oder einen Tracker, der sich bewegt, dann wandert der Radar mit.
4. Wähle die **Reichweite** (10, 25 oder 50 km) und die **Einheiten**: metrisch (km, m, km/h) oder Luftfahrt (nm, ft, kt).
5. Wähle bei **Live nach Antippen**, wie lange er live bleibt: 2, 5 oder 10 Minuten, oder solange er sichtbar ist.

## Woher die Daten kommen

| Was | Von | Bedingungen |
|---|---|---|
| Positionen | [adsb.lol](https://adsb.lol), Live-ADS-B von Empfängern Freiwilliger | Offene Daten (ODbL) |
| Fotos | [planespotters.net](https://www.planespotters.net) | Jedes Foto nennt seinen Fotografen und planespotters.net |
| Routen und Typen | [adsbdb](https://www.adsbdb.com) | Kostenlos |

Flugzeuge am Boden und die Fahrzeuge eines Flughafens fehlen: Der Radar zeigt, was fliegt. Ein Flugzeug, dessen
Transponder keine Position sendet, wie manche militärischen, erscheint nicht. Eine Route ist das, was die Flugnummer
normalerweise fliegt; an einem besonderen Tag kann es eine andere sein.

## Was dein Zuhause verlässt

- An adsb.lol, etwa jede halbe Minute, solange der Radar live und sichtbar und der Bildschirm wach ist: die Position
  deines Ortes, auf zwei Nachkommastellen gerundet (etwa ein Kilometer), und die Reichweite. Sonst nichts.
- An planespotters.net und adsbdb, für das Flugzeug, das eine Kachel, die Karte oder ein Pop-up zeigt: sein
  Transpondercode und seine Flugnummer. Dein Ort geht nicht dorthin.

Die Tessera-App fragt diese Dienste ab; der Bildschirm selbst erreicht keinen davon.
