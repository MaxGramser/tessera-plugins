# Changelog

## 0.5.3 - 2027-01-01

- Bouwt zonder de waarschuwingen van een oudere manier om LVGL aan te roepen. Op het scherm verandert niets.

## 0.5.1 - 2026-12-29

- De radar zit niet meer halverwege de dag zonder vliegtuigen. De gratis dienst erachter, adsb.lol, staat nu 500 vragen per dag per huis toe, en die gingen op doordat de radar elke 30 seconden vroeg, ook als niemand keek. Hij vraagt nu alleen als hij in beeld is op een scherm dat wakker is: eerst elke minuut, en elke drie minuten als hij tien minuten in beeld is. Daartussen vliegt elk toestel verder langs zijn koers, zoals voorheen.
- Over de hele pagina komt de radar sneller in beeld: de ringen buiten je bereik zijn nu fijne stippen, en die kosten veel minder tekenwerk dan hele cirkels.
- Een lege radar zegt waarom hij leeg is. "Vliegtuigen ophalen": het eerste antwoord is onderweg. "Geen vliegtuigen": er vliegt niets binnen je bereik. "Nu geen gegevens": de vliegtuigdienst antwoordt niet. "Geen verbinding": de Tessera-app antwoordt niet. Voorheen stond er bij alles behalve het tweede "Zoeken".
- Radars met een andere plek of een ander bereik vragen elk voor zich; met dezelfde plek en hetzelfde bereik delen al je schermen één antwoord.

## 0.5.0 - 2026-12-29

- De radar neemt de pagina over: als tegel over de hele pagina loopt hij door achter de bovenbalk en de paginaknoppen, tot elke rand van het glas. Uitzetten kan met Takeover in de instellingen van de tegel. Vegen, de paginaknoppen en de bovenbalk werken zoals altijd. Vraagt plugin-API 0.38.

## 0.4.0 - 2026-11-15

- De radar kan de hele tegel zijn, en is dat eerst: het vlak loopt tot elke rand, donker in beide standen, en wat boven je vliegt ligt op een kaartje onderaan, zoals bij een kaart (waar het heen gaat, de vlucht, hoe ver en hoe hoog), waar de tegel groot genoeg is. Een tik op een toestel of op het kaartje opent het, elders de kaart met de hele lucht. De radar met details, zoals eerst, is de andere keuze van de nieuwe instelling Weergave. Vraagt plugin-API 0.28. De foto komt nu echt: het adres kwam afgekapt op 48 tekens bij het scherm, waardoor planespotters "niet gevonden" antwoordde.

## 0.3.0 - 2026-11-15

- Wat er boven je vliegt: onder of naast de radar, waar de tegel ruimte heeft, het dichtstbijzijnde toestel binnen een afstand die je kiest (1, 2, 3, 5 of 10 km, of het hele bereik; eerst 3 km), met route, foto en getallen; verder weg zegt de tegel hoe ver het dichtstbijzijnde is. Twee nieuwe instellingen: Laat zien wat overvliegt (uit: alleen de radar, zo groot als de tegel) en Boven je is binnen. Een tik op een toestel op de tegel, of op de tekst en foto van het getoonde, opent dat toestel meteen; elders de kaart met de hele lucht.

## 0.2.0 - 2026-11-15

- Waar een toestel vandaan komt en heen gaat staat voorop: de tegel, de lijst op de kaart en de pop-up beginnen met de route ("Milaan naar Chicago", of de codes van de luchthavens waar de steden niet passen), met vlucht en maatschappij eronder, en de radar zegt waar het dichtstbijzijnde heen gaat. De foto staat hoger: boven de tekst waar een tegel er plek voor heeft, en direct onder de route in de pop-up. Het aantal toestellen staat nu onderaan.

## 0.1.1 - 2026-11-15

- Het getal zegt hoeveel toestellen de radar toont, binnen zijn bereik van de plek, niet hoeveel de dienst stuurde.

## 0.1.0 - 2026-11-15

- De eerste versie: een radar van de vliegtuigen rond je huis, met foto en route van het dichtstbijzijnde, een kaart met
  alle toestellen en een pop-up per toestel. Heeft plugin-API 0.27 nodig.
