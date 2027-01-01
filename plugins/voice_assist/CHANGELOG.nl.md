# Wijzigingen

## 0.6.1 - 2027-01-01

- Bouwt zonder de waarschuwingen van een oudere manier om LVGL aan te roepen. Op het scherm verandert niets. Vraagt
  Tessera 0.4.114 of nieuwer.

## 0.6.0 - 2026-12-07
- Een nieuwe Assistent-tegel. Terwijl een timer loopt, toont hij een ring die leegloopt naarmate de tijd verstrijkt, met de resterende tijd in grote cijfers erin en ernaast de naam van de timer en wanneer hij klaar is. Andere timers staan in rijen ernaast of eronder, elk met de resterende tijd en een balk; op een kleine tegel telt een badge ze.
- In rust zegt de tegel hoe je iets vraagt, met een microfoon in een lichtblauwe schijf. Tijdens een vraag is de schijf blauw zolang hij luistert en antwoordt en amber zolang hij nadenkt, met ernaast wat hij hoorde of het antwoord. Een timer die afliep maakt de hele tegel blauw, met een bel en hoe je hem stopt.
- Heeft Tessera met plugin-API 0.26 nodig; werk het scherm daarmee bij.

## 0.5.0 - 2026-12-07
- Timers met je stem: "Okay Nabu, zet een timer van 10 minuten". Het scherm vertelt Home Assistant nu dat het timers bijhoudt, dus Assist zet ze erop in plaats van te zeggen dat het apparaat geen timers ondersteunt.
- Als een timer afloopt, gaat het scherm af: elke drie seconden een bel, een popup met de naam en de lengte van de timer, en de tegel en het item in de bovenbalk zeggen het ook. Een tik op de popup of de tegel stopt hem, en ook de wekzin en "stop" tussen twee bellen in, zolang het wekwoord luistert. Na 15 minuten stopt hij vanzelf.
- Terwijl een timer loopt, tellen de tegel en het item in de bovenbalk de eerstvolgende af.
- Een nieuwe entiteit in Home Assistant, Timer ringing: aan zolang een timer afgaat. Zet hem uit om de bel te stoppen, of aan om de bel te proberen.
- Werk het scherm bij om het te krijgen.

## 0.4.0 - 2026-10-25
- De spraakassistent wacht zijn beurt af met de andere geluiden van het scherm. Een deurbel stopt het wekwoord zolang er iemand voor de deur staat en laat het daarna weer luisteren; een vraag pauzeert muziek die speelt, en de muziek blijft na het antwoord gepauzeerd, net als na de deurbel.
- Heeft Tessera met plugin-API 0.19 (dev) nodig; werk het scherm daarmee bij.

## 0.3.0 - 2026-10-20
- Een popup over het scherm terwijl het luistert, nadenkt en antwoordt, ook als het scherm donker was of sliep: ringen die rimpelen tijdens het luisteren, een boog die draait tijdens het nadenken, wat het hoorde en het antwoord woord voor woord terwijl het wordt uitgesproken. Hij blijft 30 seconden staan na het antwoord, met een sluitknop. Een nieuwe instelling, Popup tonen, zet hem uit.
- Het denkgeluid stopt zodra een lang antwoord begint te spelen, in plaats van door de eerste woorden heen te gaan.
- Heeft Tessera met plugin-API 0.18 nodig.

## 0.2.3 - 2026-10-10
- Een nieuw geluid voor wakker worden.

## 0.2.2 - 2026-10-10
- Nieuwe geluiden voor wakker worden en nadenken. Het denkgeluid speelt opnieuw zodra het afgelopen is, dus de eigen lengte bepaalt het ritme.

## 0.2.1 - 2026-10-10
- De geluiden spelen via de eigen geluidsspeler van Tessera; op een scherm waarvan de microfoon en de luidspreker een bus delen, valt een geluid weg dat niet kan spelen zolang hij luistert.

## 0.2.0 - 2026-10-10
- Een kort geluid als het scherm begint te luisteren, en een zacht plopje steeds opnieuw zolang Assist nadenkt, elk met een instelling om het uit te zetten (Wekgeluid, Denkgeluid).
- In de bovenbalk en op de tegel een microfoon die oplicht zolang hij luistert, stipjes in amber zolang hij nadenkt en een luidspreker zolang hij antwoordt; het item in de bovenbalk kan alleen zijn icoon tonen.
- Heeft ook de luidspreker van het scherm nodig.

## 0.1.0 - 2026-10-10
- Eerste versie: Assist van Home Assistant op het scherm, met een wekzin die het scherm zelf herkent, een tegel, een item voor de bovenbalk en twee instellingen.
