# Wijzigingen

## 2.1.1 - 2027-01-01
- De tekening verspringt niet meer terwijl de tijd aftelt. Elk cijfer is nu even breed, en het voertuig, de halte en de woorden naast de tijd blijven op hun plek van de eerste minuut tot de laatste seconde.
- De straat en het spoor zijn donkerder, zodat de kaart onderaan een duidelijke rand houdt.

## 2.1.0 - 2027-01-01
- **Je bus, tram, metro, trein of pont staat op de tegel.** Hij komt de laatste tien minuten van de rand aanrijden en staat bij de halte als hij vertrekt, dus je ziet in één blik hoe dichtbij hij is. Ze zijn getekend naar de echte, in de kleuren van het bedrijf dat je lijn rijdt: GVB, RET, HTM, EBS, Qbuzz, Connexxion, Arriva, Keolis en de Utrechtse trams.
- Een bus en een tram stoppen bij het blauwe bord met de H, een metro bij de stationsklok, die de tijd aanwijst.
- De tegel werkt nu zoals een Timey: hij telt altijd af tot het vertrek, op de seconde. Die tijd blijft staan als je weg moet; er komen geen woorden voor in de plaats.
- De kleur zegt of je hem nog haalt: groen is ruim op tijd, oranje is nu gaan (één minuut), rood is te laat.
- **Reistijd naar de halte** stel je in op de halve minuut, en geldt precies zoals je hem instelt. Eerder telde de tegel er stilletjes een halve minuut bij. Lopend of op de fiets: de tegel zegt "Nu gaan" en "Weg om 14:32" in plaats van lopen en rennen.
- Nieuw: de **Smart-modus** toont alleen vertrekken die je nog haalt. Uit toont de tegel het eerstvolgende vertrek, ook als je dat mist. Op je tegel staat hij eerst uit.
- De balk met het lopende figuurtje is weg.
- **Seconden** staan er nu altijd, tenzij je anders koos, ook bij een rit volgens de dienstregeling.
- **Op een scherm van 4 MB (een CYD) is weinig ruimte.** Timey neemt daar 70 KB, en als eerste plugin nog 34 KB extra. Alleen past hij, met 1 % over; naast andere plugins misschien niet. Een update die niet past, laat het scherm op de versie die het draait.

## 2.0.1 - 2027-01-01
- De grote aftelklok zegt waar hij naartoe telt zodra je moet rennen: het vertrek, en niet langer het moment om de deur uit te gaan.
- De grote aftelklok zegt voluit "Tijden mogelijk oud" als daar ruimte voor is.
- "Geen tijden gevonden" geeft niet langer alleen je haltecode de schuld: vóór het eerste antwoord ziet een storing van de dienst er hetzelfde uit.
- Bij de halte waar een rit begint (een pont, een eindpunt) zegt de tegel niet meer dat hij te vroeg vertrekt terwijl hij alleen ligt te wachten.
- De kaart zegt daar dat hij er begint, en wanneer de volgende gaat.
- De grootte op een scherm van 4 MB staat er zoals gemeten: 90 KB.

## 2.0.0 - 2027-01-01
- Nieuw ontwerp, en een nieuwe naam: Timey. De tegel telt groot af tot je de deur uit moet, met de vertraging, het lopen en de volgende rit, op elk formaat van één cel tot de hele pagina.
- De kaart wordt oranje als je moet gaan lopen, en rood als je moet rennen.
- Een rit die vervalt wordt genoemd, en de tegel telt af naar de volgende die je haalt. Ritten waar je hier niet kunt instappen, staan er niet meer bij.
- Seconden staan er in de laatste vijf minuten, en alleen bij een rit met live tijden.
- Tik op de tegel om te zien waar je bus of tram nu is: de haltes voor de jouwe, met de vertraging bij elk.
- Kies per tegel wat hij toont: wanneer je weg moet, een grote aftelklok, of meer vertrekken. En of je seconden wilt.
- De tegel zegt het verschil tussen "er rijdt nu niets", "deze code klopt niet" en "de dienst antwoordt niet".
- Zoek je haltecode op timey.club/tessera. De code die je al had ingevuld, blijft werken.
- De instelling **Vertraging tonen** is weg: de vertraging hoort nu bij het ontwerp.
- Vraagt een Tessera met plugin-API 0.39: werk eerst de app en het scherm bij.

## 1.2.4 - 2026-10-11
- Op een smalle tegel (een fijn raster) blijft de regel met de volgende tijden op de tegel, afgekapt met puntjes, in plaats van eronder te lopen.

## 1.2.3 - 2026-10-09
- Staat onder het onderwerp Onderweg op de pagina Plugins.
- Vraagt een Tessera met plugin-API 0.7: werk eerst de app en het scherm bij.

## 1.2.2 - 2026-10-08
- Staat in de app als Voorbeeld.

## 1.2.1 - 2026-10-08
- De README zegt wanneer het aftellen "nu" zegt.

## 1.2.0 - 2026-10-08
- Het eerstvolgende vertrek dat je haalt telt af tot op de seconde (12:05, dan 0:42); de vertrekken erna blijven in
  minuten.

## 1.1.0 - 2026-10-07
- Een vertrek dat een minuut of meer te laat is, zegt hoeveel ("+2").
- Nieuw in de inspector: **Vertraging tonen**, standaard aan.

## 1.0.0 - 2026-10-07
- Eerste versie: de volgende vertrekken vanaf je halte, live van OVapi, met de looptijd naar de halte er al af.
- Op één cel is de tijd zo groot als de cel toelaat; op een bredere tegel is het een lijst.
- De editor toont een voorbeeld van de tegel.
