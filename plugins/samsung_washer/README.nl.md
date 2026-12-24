# Samsung-wasmachine

Wat je Samsung-wasmachine doet en hoe lang hij nog moet, in Home Assistant. Werkt met de integratie **SmartThings** en
met [LocalThings](https://github.com/mbillow/localthings), dat de machine over je eigen netwerk uitleest, zonder cloud.

- **Een machine die doet wat de jouwe doet.** De was tuimelt door het sop tijdens het wassen, door meer en helder water
  tijdens het spoelen, en plakt tegen de trommelwand tijdens het centrifugeren. De ring om de deur is hoe ver hij is.
- **De tijd die hij nog nodig heeft**, op de tegel en in de bovenbalk, en hoe laat hij klaar is.
- **Klaar blijft klaar.** De tegel wordt groen en blijft dat tot je op dat scherm zegt dat de machine leeg is, tot de
  volgende was, of twaalf uur lang.
- **Een tik opent het detailvenster**: de machine groot, met wanneer hij begon, hoe ver hij is, het water en de toeren.
- **Een popup als de was klaar is**, als je die aanzet.

Home Assistant heeft geen eigen soort voor een wasmachine, dus de plugin leest de sensoren die deze twee ervan maken. Een
wasmachine van een ander merk heeft andere sensoren en werkt er niet mee.

## Instellen

1. Zorg dat je wasmachine in Home Assistant staat, via **SmartThings** of **LocalThings**.
2. Voeg de plugin toe aan een scherm in de Tessera-app. Hij vraagt drie sensoren. Zoek op de naam van je wasmachine en
   kies:

   | De plugin vraagt | In SmartThings | In LocalThings |
   |---|---|---|
   | Machinestatus | Machinestatus | Machinestatus |
   | Taakstatus | Taakstatus | Voortgang (niet het percentage) |
   | Voltooiingstijd | Voltooiingstijd | Geschatte eindtijd |

3. Zet de tegel **Wasmachine** op een pagina. Die toont de machine die je net koos.
4. Optioneel: vul in de instellingen van de tegel de opties vanuit een apparaat en kies de wasmachine. De tegel toont dan
   ook de voortgang die de machine zelf geeft, de temperatuur en de centrifugesnelheid.
5. Optioneel: zet **Wasmachine: tijd tot klaar** in de bovenbalk van een pagina. Die staat er alleen als er iets te
   zeggen is.
6. Optioneel: zet **Popup als de was klaar is** aan in de instellingen van de plugin.

Stap je over van de ene integratie naar de andere? Houden de sensoren hun entiteits-id, dan hoef je niets te doen. Met
andere id's kies je de drie sensoren opnieuw in de instellingen van de plugin en bouw je het scherm.

## Goed om te weten

- De tijd is de schatting van de machine zelf. Die schuift tijdens een was een paar minuten.
- Alles aan de machine beweegt mee met wat hij doet: water, bellen, was, stoom en het display. Alleen dat stukje van het
  scherm wordt opnieuw getekend: zo'n dertig keer per seconde op een scherm dat foto's toont, vier keer per
  seconde op de andere en in de editor. Het gaat rustiger als het scherm het druk heeft, en staat stil onder een open kaart.
