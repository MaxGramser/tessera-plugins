# Changelog

## 0.3.2 - 2027-01-01

- Bouwt zonder de waarschuwingen van een oudere manier om LVGL aan te roepen. Op het scherm verandert niets. Vraagt
  Tessera 0.4.114 of nieuwer.

## 0.3.0 - 2026-12-12

- Radon heeft een tweede eigen grens: **Radon slecht vanaf**, naast **Radon goed tot**. Waar slecht begint verschilt
  per land, dus je kunt de grens van jouw land invullen. Laat je hem leeg, dan verandert er niets.

## 0.2.0 - 2026-12-12

- Radon, voor wie het meet: kies een radonsensor (Bq/m³ of pCi/L) en hij telt mee in het oordeel en de score, met een
  eigen boog, waarde en uitleg. Goed tot 100 Bq/m³, slecht vanaf 300, of een eigen grens. Kies een gemiddelde van een
  dag of langer als je sensor dat heeft. Zonder radonsensor blijft de tegel zoals hij was.
- De kaart op een klein scherm met zeven sensoren of meer: een naam loopt niet meer in zijn waarde, hij staat erboven.

## 0.1.1 - 2026-11-14

- De tegel gaf op dat hij 12 KB in de chip houdt, waardoor een scherm met een paar andere tegels hem weigerde. Hij houdt daar bijna niets: zijn onderdelen staan in het grotere geheugen naast de chip. Een scherm neemt hem nu als elke andere tegel.

## 0.1.0 - 2026-11-14

- De eerste versie. Eén tegel voor de lucht in een ruimte: een oordeel in de kleur van de kaart, een ring met een boog
  per sensor, een cel per waarde op grotere tegels, een kaart met alle waarden, en uitleg per waarde met waar het
  vandaan komt, een eerste stap en de laatste 24 uur. Acht soorten ruimtes, eigen grenzen, en de sensoren van één
  apparaat in één keer ingevuld. Heeft plugin-API 0.26 nodig.
