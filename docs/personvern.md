---
title: OpenESPWatch – Personvernerklæring
---

# OpenESPWatch – Personvernerklæring

*Sist oppdatert: 5. desember 2026* · [English](privacy.html)

OpenESPWatch er en følgeapp med åpen kildekode for OpenESPWatch-firmwaren
på klokkene Waveshare ESP32-C6- og ESP32-S3-Touch-AMOLED-2.06. Kildekoden ligger åpent på
<https://github.com/rkarlsba/OpenESPWatch>.

**Utvikleren samler ikke inn noen data.** Appen har ingen brukerkontoer,
ingen analyse, ingen reklame og ingen krasjrapportering, og den sender
aldri noe til utvikleren. Alt appen vet, ligger på telefonen og på klokka
di.

## Hva appen håndterer, og hvor det går

| Data | Brukes til | Forlater telefonen til |
|---|---|---|
| Omtrentlig posisjon (bare hvis du velger «telefonens posisjon» for været) | Værmelding der du er, og å fortelle klokka hvor telefonen er | [Meteorologisk institutt](https://api.met.no/doc/TermsOfService) (værmelding), telefonens innebygde geokoder (stedsnavn) og klokka over Bluetooth |
| Stedssøk du skriver inn | Å finne et fast sted for været | yr.no (MET / NRK) |
| Varsler fra appene du velger (Signal og Messenger som standard) | Å vise dem på klokka og sende svarene dine | Bare klokka, over Bluetooth |
| Feed-adresser og artikler du åpner i Leseren | Å vise nyheter på klokka | Nettstedene du har lagt til |
| Klokkas logglinjer (bare hvis du har satt en syslog-server på klokka) | Feilsøking | Syslog-serveren du har oppgitt, over ukryptert UDP |
| Wi-Fi-navn og passord du legger inn for klokka | At klokka kan bruke Wi-Fi | Bare klokka, over Bluetooth |

- Appen ber bare om *omtrentlig* posisjon, og bare når du velger å bruke
  telefonens posisjon for været. Du kan bruke et fast sted i stedet.
- Værmeldinger og søk går over HTTPS. Tjenestene får det alle nettsteder
  får (IP-adressen din og forespørselen), og har egne personvernregler;
  appen sender ingen identifikator for deg.
- Varseltilgangen brukes bare til å sende varsler fra appene du har valgt,
  til din egen klokke. Ingenting lagres utover det klokka viser, og
  ingenting sendes andre steder.
- Bluetooth-paring skjer med Androids system for følgeenheter og en
  kryptert, paret forbindelse.

## Lagring og sletting

Innstillinger, feeder og valgt sted lagres i appens private lagring på
telefonen. Avinstallerer du appen eller sletter dataene dens, forsvinner
de. Klokkas egne innstillinger kan nullstilles på klokka.

## Barn

Appen er ikke rettet mot barn og samler ikke inn data fra noen.

## Endringer og kontakt

Endringer i denne erklæringen publiseres på denne siden og i prosjektets
historikk på GitHub. Spørsmål: opprett en sak på
<https://github.com/rkarlsba/OpenESPWatch/issues>.
