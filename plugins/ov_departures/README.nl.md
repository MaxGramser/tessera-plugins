# Timey

Openbaar vervoer in Nederland, zoals je het thuis wilt weten: wanneer moet ik de deur uit? De tegel telt af tot dat moment, voor je
bus, tram, metro of veerboot, met de vertraging van nu. De tijden komen live van [OVapi](http://v0.ovapi.nl), de open dienst achter veel
Nederlandse vertrekborden. Je hebt geen account of sleutel nodig.

## Instellen

1. Zoek je halte op [timey.club/tessera](https://timey.club/tessera) en kopieer de haltecode (acht cijfers, zoals `30003025`). Een halte
   heeft een code per richting: kies de kant waar je instapt.
2. Voeg de plugin in Tessera toe aan een scherm (Plugins, of de tab Plugins van het scherm). Het scherm wordt één keer gebouwd.
3. Zet in Indeling de tegel **Eerstvolgende vertrek** uit de groep Plugins van de bibliotheek op een pagina.
4. Plak de code in de inspector bij **Haltecode**. De lijst **Lijn** vult zich dan met de lijnen die daar stoppen. Laat hem leeg voor alle
   lijnen: een grote tegel wordt dan een vertrekbord.
5. Stel bij **Lopen naar de halte** in hoeveel minuten je loopt. Met 0 telt de tegel af tot het vertrek zelf.

6. Kies bij **Toon** wat je het liefst ziet: **Wanneer je weg moet** (de standaard), de **Grote aftelklok** (alleen het getal, zo groot als
   het past) of **Meer vertrekken** (ook de ritten erna, op een kleine tegel de eerstvolgende).
7. Bij **Seconden** kies je of ze er de laatste vijf minuten staan, altijd of nooit.

## Wat je ziet

- **Groot: de minuten tot je weg moet.** Dat is het vertrek min het lopen, met een halve minuut speling, omdat bussen vaak iets eerder
  rijden dan voorspeld.
- **Seconden in de laatste vijf minuten** (of wat je zelf kiest), en alleen bij een rit met live tijden. Verder vooruit zit de voorspelling er zelf al snel een
  minuut naast.
- **De balk** is je tijd: thuis, dan gearceerd de minuten die de vertraging je geeft, dan het lopen.
- **Oranje, Nu lopen**: nog anderhalve minuut of minder. **Rood, Rennen**: lopend haal je hem niet meer, rennend wel. Daarna telt de
  tegel af naar de volgende.
- Een rit die **vervalt** of **te vroeg** rijdt, staat in rood.
- **Tik op de tegel** en je ziet waar hij nu is: de laatste haltes voor de jouwe, met de vertraging bij elk. Dat kan zodra hij rijdt.

## Goed om te weten

- Tessera vraagt OVapi één keer per minuut per halte op, voor alle schermen en tegels samen. Zolang de kaart van een rit open is, vraagt
  hij ook elke halve minuut de haltes van die rit op.
- Ritten die op jouw halte eindigen, staan er niet bij.
- Een vertrek over een uur of meer staat er als tijdstip.
- OVapi kijkt ongeveer anderhalf uur vooruit. Rijdt er dan niets, dan zegt de tegel dat.

## Als er geen tijden staan

- **Geen vertrek in zicht**, of **Lijn 36 rijdt nu niet**: OVapi antwoordt gewoon, er rijdt het komende anderhalf uur niets.
- **Alles vervalt**: er stonden wel ritten, maar ze zijn allemaal geschrapt.
- **Code klopt niet**: dit is geen haltecode van acht cijfers.
- **Geen tijden gevonden**: er kwam nog nooit een antwoord. Meestal klopt de code niet. Het kan ook een heel druk busstation zijn, met te veel
  tijden voor één vraag: neem dan de code van één perron. Of OVapi ligt eruit: dan komt het vanzelf goed.
- **Even geen tijden**: OVapi antwoordde eerst wel en nu niet. Bij één gemiste vraag merk je niets: de tegel telt door met de laatste
  tijden. Na drie minuten zegt hij dat ze oud kunnen zijn en laat hij de seconden weg. Tessera vraagt het na 1, 2, 5 en dan elke 15
  minuten opnieuw.
- Treinen van NS zitten er niet in: die staan niet in OVapi.

## Privacy

Tessera (de app in Home Assistant, niet het scherm) vraagt `v0.ovapi.nl` om de vertrektijden van de haltecodes die je invult, en om de
haltes van een rit als je die opent. OVapi ziet het adres van je Home Assistant, die haltecodes en die ritten, verder niets. Er gaat geen
sleutel, account of persoonlijke informatie mee. De vraag gaat over gewoon http, omdat het https-certificaat van OVapi niet bij zijn naam
past; de plugin stuurt niets geheims. timey.club is alleen om je code te zoeken: de plugin praat er niet mee.
