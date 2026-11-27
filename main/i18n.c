/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * On-watch translations. All strings are UTF-8; the font (tools/gen_fonts.py)
 * is generated from the characters used here plus each language's alphabet,
 * so rerun it after adding a language or strings with new characters.
 *
 * Column order follows s_langs: en (UK, default), en-US, nb, nn, is, de, sv, da, pl, nl, fi.
 */

#include "i18n.h"

#include <string.h>

typedef struct {
    const char *code;
    const char *native;
} lang_t;

static const lang_t s_langs[] = {
    { "en", "English (UK)" },
    { "en-US", "English (US)" },
    { "nb", "Norsk bokmål" },
    { "nn", "Norsk nynorsk" },
    { "is", "Íslenska" },
    { "de", "Deutsch" },
    { "sv", "Svenska" },
    { "da", "Dansk" },
    { "pl", "Polski" },
    { "nl", "Nederlands" },
    { "fi", "Suomi" },
};

#define NLANG (sizeof(s_langs) / sizeof(s_langs[0]))

static const char *const s_str[S_COUNT][NLANG] = {
    [S_BLE_CONNECTED] = { "Bluetooth: connected", "Bluetooth: totally connected!", "Bluetooth: tilkoblet", "Bluetooth: tilkopla", "Bluetooth: tengt",
        "Bluetooth: verbunden", "Bluetooth: ansluten", "Bluetooth: forbundet",
        "Bluetooth: połączono", "Bluetooth: verbonden", "Bluetooth: yhdistetty" },
    [S_BLE_WAITING] = { "Bluetooth: waiting", "Bluetooth: just chillin'", "Bluetooth: venter", "Bluetooth: ventar", "Bluetooth: bíður",
        "Bluetooth: wartet", "Bluetooth: väntar", "Bluetooth: venter",
        "Bluetooth: oczekuje", "Bluetooth: wacht", "Bluetooth: odottaa" },
    [S_WIFI_OFF] = { "Wi-Fi: off", "Wi-Fi: off", "Wi-Fi: av", "Wi-Fi: av", "Wi-Fi: slökkt", "WLAN: aus", "Wi-Fi: av",
        "Wi-Fi: fra", "Wi-Fi: wyłączone", "Wi-Fi: uit", "Wi-Fi: pois" },
    [S_WIFI_CONNECTING] = { "Wi-Fi: connecting…", "Wi-Fi: hang tight…", "Wi-Fi: kobler til …", "Wi-Fi: koplar til …", "Wi-Fi: tengist …",
        "WLAN: verbinde …", "Wi-Fi: ansluter …", "Wi-Fi: forbinder …", "Wi-Fi: łączenie…",
        "Wi-Fi: verbinden…", "Wi-Fi: yhdistetään…" },
    [S_WIFI_CONNECTED] = { "Wi-Fi: connected", "Wi-Fi: locked and loaded", "Wi-Fi: tilkoblet", "Wi-Fi: tilkopla", "Wi-Fi: tengt",
        "WLAN: verbunden", "Wi-Fi: ansluten", "Wi-Fi: forbundet", "Wi-Fi: połączono",
        "Wi-Fi: verbonden", "Wi-Fi: yhdistetty" },
    [S_WIFI_SYNCED] = { "Wi-Fi: time synced", "Wi-Fi: time synced, baby!", "Wi-Fi: tid synket", "Wi-Fi: tida synkronisert", "Wi-Fi: tími samstilltur",
        "WLAN: Zeit synchronisiert", "Wi-Fi: tid synkad", "Wi-Fi: tid synkroniseret",
        "Wi-Fi: czas zsynchronizowany", "Wi-Fi: tijd gesynchroniseerd", "Wi-Fi: aika synkronoitu" },
    [S_WIFI_NO_CONFIG] = { "Wi-Fi: not set up", "Wi-Fi: not set up", "Wi-Fi: ikke satt opp", "Wi-Fi: ikkje sett opp", "Wi-Fi: ekki uppsett",
        "WLAN: nicht eingerichtet", "Wi-Fi: inte konfigurerat", "Wi-Fi: ikke sat op",
        "Wi-Fi: nieskonfigurowane", "Wi-Fi: niet ingesteld", "Wi-Fi: ei määritetty" },
    [S_WIFI_FAILED] = { "Wi-Fi: failed", "Wi-Fi: epic fail", "Wi-Fi: feilet", "Wi-Fi: feila", "Wi-Fi: mistókst", "WLAN: Fehler",
        "Wi-Fi: misslyckades", "Wi-Fi: mislykkedes", "Wi-Fi: błąd", "Wi-Fi: mislukt",
        "Wi-Fi: epäonnistui" },
    [S_FACE_FMT] = { "Face: %s", "Watch face: %s (awesome!)", "Urskive: %s", "Urskive: %s", "Skífa: %s", "Zifferblatt: %s", "Urtavla: %s",
        "Urskive: %s", "Tarcza: %s", "Wijzerplaat: %s", "Kellotaulu: %s" },
    [S_LANGUAGE] = { "Language", "Language", "Språk", "Språk", "Tungumál", "Sprache", "Språk", "Sprog", "Język",
        "Taal", "Kieli" },
    [S_SCANNING] = { "Searching for networks…", "Scoutin' for Wi-Fi, partner…", "Søker etter nettverk …", "Søkjer etter nettverk …", "Leita að netum …",
        "Suche nach Netzwerken …", "Söker efter nätverk …", "Søger efter netværk …",
        "Wyszukiwanie sieci…", "Zoeken naar netwerken…", "Etsitään verkkoja…" },
    [S_SCAN_START_FAILED] = { "Could not start search", "Could not start search", "Kunne ikke starte søket", "Kunne ikkje starte søket",
        "Ekki tókst að hefja leit", "Suche konnte nicht starten", "Kunde inte starta sökningen",
        "Kunne ikke starte søgningen", "Nie można rozpocząć wyszukiwania",
        "Kan zoeken niet starten", "Haun aloitus epäonnistui" },
    [S_PICK_NETWORK] = { "Choose a network:", "Choose a network:", "Velg nettverk:", "Vel nettverk:", "Veldu net:", "Netzwerk auswählen:",
        "Välj ett nätverk:", "Vælg et netværk:", "Wybierz sieć:", "Kies een netwerk:",
        "Valitse verkko:" },
    [S_NO_NETWORKS] = { "No networks found", "Nada. Zip. Zilch.", "Fant ingen nettverk", "Fann ingen nettverk", "Engin net fundust",
        "Keine Netzwerke gefunden", "Inga nätverk hittades", "Ingen netværk fundet",
        "Nie znaleziono sieci", "Geen netwerken gevonden", "Verkkoja ei löytynyt" },
    [S_SCAN_FAILED] = { "Search failed", "Search failed. Bummer!", "Søket feilet", "Søket feila", "Leit mistókst", "Suche fehlgeschlagen",
        "Sökningen misslyckades", "Søgningen mislykkedes", "Wyszukiwanie nie powiodło się",
        "Zoeken mislukt", "Haku epäonnistui" },
    [S_SEARCH_AGAIN] = { "Search again", "Search again", "Søk igjen", "Søk igjen", "Leita aftur", "Erneut suchen", "Sök igen",
        "Søg igen", "Szukaj ponownie", "Opnieuw zoeken", "Hae uudelleen" },
    [S_CANCEL] = { "Cancel", "Nah, cancel", "Avbryt", "Avbryt", "Hætta við", "Abbrechen", "Avbryt", "Annuller", "Anuluj",
        "Annuleren", "Peruuta" },
    [S_PASSWORD_FOR] = { "Password for %s", "Password for %s", "Passord for %s", "Passord for %s", "Lykilorð fyrir %s",
        "Passwort für %s", "Lösenord för %s", "Adgangskode til %s", "Hasło do %s",
        "Wachtwoord voor %s", "Salasana verkolle %s" },
    [S_PASSWORD] = { "password", "password", "passord", "passord", "lykilorð", "Passwort", "lösenord", "adgangskode",
        "hasło", "wachtwoord", "salasana" },
    [S_OPEN] = { "open", "open", "åpent", "ope", "opið", "offen", "öppet", "åbent", "otwarta", "open", "avoin" },
    [S_PAIR_QUESTION] = { "Pair with\n%s?", "Pair with\n%s? Sweet!", "Pare med\n%s?", "Pare med\n%s?", "Para við\n%s?", "Koppeln mit\n%s?",
        "Parkoppla med\n%s?", "Par med\n%s?", "Sparować z\n%s?", "Koppelen met\n%s?",
        "Muodostetaanko pari:\n%s?" },
    [S_PAIR_CODE] = { "code %06lu", "code %06lu", "kode %06lu", "kode %06lu", "kóði %06lu", "Code %06lu", "kod %06lu",
        "kode %06lu", "kod %06lu", "code %06lu", "koodi %06lu" },
    [S_YES] = { "Yes", "Heck yeah", "Ja", "Ja", "Já", "Ja", "Ja", "Ja", "Tak", "Ja", "Kyllä" },
    [S_NO] = { "No", "Nope", "Nei", "Nei", "Nei", "Nein", "Nej", "Nej", "Nie", "Nee", "Ei" },
    [S_UNKNOWN_DEVICE] = { "unknown device", "some random gizmo", "ukjent enhet", "ukjend eining", "óþekkt tæki", "unbekanntes Gerät",
        "okänd enhet", "ukendt enhed", "nieznane urządzenie", "onbekend apparaat",
        "tuntematon laite" },
    [S_FACE_CLASSIC] = { "Classic", "Classic (old school)", "Klassisk", "Klassisk", "Klassísk", "Klassisch", "Klassisk", "Klassisk",
        "Klasyczna", "Klassiek", "Klassinen" },
    [S_FACE_GUILLOCHE] = { "Guilloché", "Guilloché", "Guilloché", "Guilloché", "Guilloché", "Guilloché", "Guilloché",
        "Guilloché", "Guilloché", "Guilloché", "Guilloché" },
    [S_APPS] = { "Apps", "Apps, y'all", "Apper", "Appar", "Forrit", "Apps", "Appar", "Apps", "Aplikacje", "Apps", "Sovellukset" },
    [S_APP_DEBUG] = { "Debug", "Debug-o-matic", "Feilsøking", "Feilsøking", "Villuleit", "Diagnose", "Felsökning", "Fejlfinding", "Diagnostyka", "Diagnose", "Vianetsintä" },
    [S_DBG_TIME] = { "Time", "Time", "Tid", "Tid", "Tími", "Zeit", "Tid", "Tid", "Czas", "Tijd", "Aika" },
    [S_DBG_UPTIME] = { "Uptime", "Uptime", "Oppetid", "Oppetid", "Uppitími", "Laufzeit", "Drifttid", "Oppetid", "Czas pracy", "Bedrijfstijd", "Käyntiaika" },
    [S_DBG_BATTERY] = { "Battery", "Battery", "Batteri", "Batteri", "Rafhlaða", "Akku", "Batteri", "Batteri", "Bateria", "Batterij", "Akku" },
    [S_DBG_CHARGING] = { "charging", "juicin' up", "lader", "ladar", "í hleðslu", "lädt", "laddar", "oplader", "ładowanie", "laden", "latautuu" },
    [S_DBG_DISCHARGING] = { "discharging", "discharging", "utlades", "vert utlada", "afhleðsla", "entlädt", "laddas ur", "aflades", "rozładowywanie", "ontladen", "purkautuu" },
    [S_DBG_IDLE] = { "idle", "idle", "hviler", "kviler", "í bið", "Leerlauf", "vilar", "hviler", "bezczynny", "inactief", "lepotila" },
    [S_DBG_NO_BATTERY] = { "no battery", "no battery, dude", "ingen batteri", "ingen batteri", "engin rafhlaða", "kein Akku", "inget batteri", "intet batteri", "brak baterii", "geen batterij", "ei akkua" },
    [S_DBG_ACCEL] = { "Accelerometer", "Accelerometer", "Akselerometer", "Akselerometer", "Hröðunarmælir", "Beschleunigung", "Accelerometer", "Accelerometer", "Akcelerometr", "Versnellingsmeter", "Kiihtyvyysanturi" },
    [S_DBG_WRIST] = { "Wrist raises", "Wrist raises (gains!)", "Håndleddsløft", "Handleddsløft", "Úlnliðslyftingar", "Handgelenk-Gesten", "Handledslyft", "Håndledsløft", "Uniesienia nadgarstka", "Polsbewegingen", "Ranteen nostot" },
    [S_DBG_MEMORY] = { "Memory", "Memory", "Minne", "Minne", "Minni", "Speicher", "Minne", "Hukommelse", "Pamięć", "Geheugen", "Muisti" },
    [S_DBG_TOUCH] = { "Touch", "Touch", "Berøring", "Berøring", "Snerting", "Touch", "Pekskärm", "Berøring", "Dotyk", "Aanraking", "Kosketus" },
    [S_DBG_FIRMWARE] = { "Firmware", "Firmware", "Fastvare", "Fastvare", "Fastbúnaður", "Firmware", "Firmware", "Firmware", "Oprogramowanie", "Firmware", "Laiteohjelmisto" },
    [S_DBG_TEMP] = { "Temperature", "Temperature", "Temperatur", "Temperatur", "Hitastig", "Temperatur", "Temperatur", "Temperatur", "Temperatura", "Temperatuur", "Lämpötila" },
    [S_DBG_NONE] = { "none", "none", "ingen", "ingen", "ekkert", "keine", "ingen", "ingen", "brak", "geen", "ei mitään" },
    [S_DBG_SCREEN_ON] = { "Screen stays on while this app is open.", "Screen stays on while this app is open.", "Skjermen står på mens denne appen er åpen.", "Skjermen står på medan denne appen er open.", "Skjárinn helst kveiktur á meðan þetta forrit er opið.", "Der Bildschirm bleibt an, solange diese App offen ist.", "Skärmen är på medan appen är öppen.", "Skærmen forbliver tændt, mens appen er åben.", "Ekran pozostaje włączony, gdy ta aplikacja jest otwarta.", "Het scherm blijft aan zolang deze app open is.", "Näyttö pysyy päällä, kun sovellus on auki." },
    [S_HOLD_FOR_NETWORKS] = { "Hold to choose a network", "Hold to pick a network", "Hold for å velge nettverk", "Hald inne for å velje nettverk",
        "Haltu inni til að velja net", "Gedrückt halten für Netzwerkwahl", "Håll in för att välja nätverk",
        "Hold nede for at vælge netværk", "Przytrzymaj, aby wybrać sieć",
        "Ingedrukt houden om netwerk te kiezen", "Pidä painettuna valitaksesi verkon" },
    [S_DBG_SEC_TIME] = { "Clock", "Clock", "Klokke", "Klokke", "Klukka", "Uhr", "Klocka", "Ur", "Zegar", "Klok", "Kello" },
    [S_DBG_SEC_POWER] = { "Power", "Power", "Strøm", "Straum", "Orka", "Strom", "Ström", "Strøm", "Zasilanie", "Voeding", "Virta" },
    [S_DBG_SEC_MOTION] = { "Motion", "Motion", "Bevegelse", "Rørsle", "Hreyfing", "Bewegung", "Rörelse", "Bevægelse", "Ruch", "Beweging", "Liike" },
    [S_DBG_SEC_RADIO] = { "Radio", "Radio", "Radio", "Radio", "Þráðlaust", "Funk", "Radio", "Radio", "Łączność", "Radio", "Radio" },
    [S_DBG_SEC_SYSTEM] = { "System", "System", "System", "System", "Kerfi", "System", "System", "System", "System", "Systeem", "Järjestelmä" },
    [S_DBG_ARMED] = { "ready for a raise", "ready for a raise", "klar for løft", "klar for løft", "tilbúið fyrir lyftingu", "bereit für Geste", "redo för lyft", "klar til løft", "gotowy na uniesienie", "klaar voor beweging", "valmis nostoon" },
    [S_DBG_FACING] = { "facing up", "facing up", "vender opp", "vender opp", "snýr upp", "zeigt nach oben", "vänd uppåt", "vender opad", "skierowany w górę", "naar boven", "ylöspäin" },
    [S_DBG_SAMPLES] = { "samples", "samples", "målinger", "målingar", "mælingar", "Messungen", "mätningar", "målinger", "pomiarów", "metingen", "mittausta" },
    [S_DBG_LAST_CONTACT] = { "last contact %s ago", "last contact %s ago", "siste kontakt for %s siden", "siste kontakt for %s sidan", "síðasta tenging fyrir %s", "letzter Kontakt vor %s", "senaste kontakt för %s sedan", "sidste kontakt for %s siden", "ostatni kontakt %s temu", "laatste contact %s geleden", "viimeisin yhteys %s sitten" },
    [S_DBG_NEVER] = { "no contact since boot", "no contact since boot", "ingen kontakt siden oppstart", "ingen kontakt sidan oppstart", "engin tenging frá ræsingu", "kein Kontakt seit dem Start", "ingen kontakt sedan start", "ingen kontakt siden opstart", "brak kontaktu od uruchomienia", "geen contact sinds opstarten", "ei yhteyttä käynnistyksen jälkeen" },
    [S_DBG_PAIRED] = { "paired devices: %d", "paired devices: %d", "parede enheter: %d", "para einingar: %d", "paraðar einingar: %d", "gekoppelte Geräte: %d", "parkopplade enheter: %d", "parrede enheder: %d", "sparowane urządzenia: %d", "gekoppelde apparaten: %d", "pariliitetyt laitteet: %d" },
    [S_DBG_PSRAM] = { "PSRAM: none (the ESP32-C6 has none)", "PSRAM: none (the ESP32-C6 has none)", "PSRAM: ingen (ESP32-C6 har ikke PSRAM)", "PSRAM: ingen (ESP32-C6 har ikkje PSRAM)", "PSRAM: ekkert (ESP32-C6 hefur ekkert PSRAM)", "PSRAM: keiner (der ESP32-C6 hat keinen)", "PSRAM: inget (ESP32-C6 saknar PSRAM)", "PSRAM: ingen (ESP32-C6 har ingen PSRAM)", "PSRAM: brak (ESP32-C6 nie ma PSRAM)", "PSRAM: geen (de ESP32-C6 heeft geen PSRAM)", "PSRAM: ei ole (ESP32-C6:ssa ei ole PSRAMia)" },
    [S_DBG_KEEP_ON] = { "Keep screen on", "Keep screen on (24/7!)", "Hold skjermen på", "Hald skjermen på", "Halda skjánum kveiktum", "Bildschirm anlassen", "Håll skärmen på", "Hold skærmen tændt", "Nie wyłączaj ekranu", "Scherm aan houden", "Pidä näyttö päällä" },
    [S_DBG_HOLD_SETTINGS] = { "Hold for settings", "Hold for settings", "Hold inne for innstillinger", "Hald inne for innstillingar", "Haltu inni fyrir stillingar", "Gedrückt halten für Einstellungen", "Håll in för inställningar", "Hold nede for indstillinger", "Przytrzymaj, aby otworzyć ustawienia", "Ingedrukt houden voor instellingen", "Pidä painettuna asetuksia varten" },
    [S_SETTINGS] = { "Settings", "Settings", "Innstillinger", "Innstillingar", "Stillingar", "Einstellungen", "Inställningar", "Indstillinger", "Ustawienia", "Instellingen", "Asetukset" },
    [S_APP_SNAKE] = { "Snake", "Snake", "Snake", "Snake", "Snákur", "Snake", "Snake", "Snake", "Wąż", "Snake", "Matopeli" },
    [S_SNAKE_START] = { "Tap to start · swipe to steer · hold to pause", "Tap to start · swipe to steer · hold to pause. Go get 'em!", "Trykk for å starte · sveip for å styre · hold for pause", "Trykk for å starte · sveip for å styre · hald for pause", "Ýttu til að byrja · strjúktu til að stýra · haltu inni fyrir hlé", "Tippen zum Starten · wischen zum Lenken · halten für Pause", "Tryck för att starta · svep för att styra · håll för paus", "Tryk for at starte · stryg for at styre · hold for pause", "Dotknij, aby zacząć · przesuń, aby sterować · przytrzymaj, aby wstrzymać", "Tik om te starten · veeg om te sturen · houd vast voor pauze", "Aloita napauttamalla · ohjaa pyyhkäisemällä · pidä painettuna tauko" },
    [S_SNAKE_PAUSED] = { "Paused · tap to continue", "Time out! Tap to get back in the game", "Pause · trykk for å fortsette", "Pause · trykk for å halde fram", "Hlé · ýttu til að halda áfram", "Pause · tippen zum Weiterspielen", "Paus · tryck för att fortsätta", "Pause · tryk for at fortsætte", "Pauza · dotknij, aby kontynuować", "Pauze · tik om verder te gaan", "Tauko · jatka napauttamalla" },
    [S_SNAKE_OVER] = { "Game over", "GAME OVER, MAN!", "Spillet er over", "Spelet er over", "Leik lokið", "Spiel vorbei", "Spelet är slut", "Spillet er slut", "Koniec gry", "Game over", "Peli päättyi" },
    [S_SNAKE_SCORE] = { "Score %d · best %d", "Score %d · high score %d", "Poeng %d · rekord %d", "Poeng %d · rekord %d", "Stig %d · met %d", "Punkte %d · Rekord %d", "Poäng %d · rekord %d", "Point %d · rekord %d", "Wynik %d · rekord %d", "Score %d · record %d", "Pisteet %d · ennätys %d" },
    [S_APP_WEATHER] = { "Weather", "Weather, y'all", "Vær", "Vêr", "Veður", "Wetter", "Väder", "Vejr", "Pogoda", "Weer", "Sää" },
    [S_WX_NO_DATA] = { "No forecast yet. Open the rorawatch app on your phone.", "No forecast yet. Fire up the rorawatch app on your phone, buddy!", "Ingen værmelding ennå. Åpne rorawatch-appen på telefonen.", "Inga vêrmelding enno. Opne rorawatch-appen på telefonen.", "Engin veðurspá enn. Opnaðu rorawatch-forritið í símanum.", "Noch keine Vorhersage. Öffne die rorawatch-App auf dem Telefon.", "Ingen prognos än. Öppna rorawatch-appen i telefonen.", "Ingen vejrudsigt endnu. Åbn rorawatch-appen på telefonen.", "Brak prognozy. Otwórz aplikację rorawatch w telefonie.", "Nog geen weerbericht. Open de rorawatch-app op je telefoon.", "Ei vielä ennustetta. Avaa rorawatch-sovellus puhelimessa." },
    [S_WX_UPDATED] = { "Updated %s", "Updated %s", "Oppdatert %s", "Oppdatert %s", "Uppfært %s", "Aktualisiert %s", "Uppdaterad %s", "Opdateret %s", "Zaktualizowano %s", "Bijgewerkt %s", "Päivitetty %s" },
    [S_WX_SOURCE] = { "Data: MET Norway (yr.no)", "Data: MET Norway (yr.no)", "Data: Meteorologisk institutt (yr.no)", "Data: Meteorologisk institutt (yr.no)", "Gögn: MET Norway (yr.no)", "Daten: MET Norway (yr.no)", "Data: MET Norway (yr.no)", "Data: MET Norway (yr.no)", "Dane: MET Norway (yr.no)", "Gegevens: MET Norway (yr.no)", "Tiedot: MET Norway (yr.no)" },
    [S_WX_TODAY] = { "Today", "Today", "I dag", "I dag", "Í dag", "Heute", "I dag", "I dag", "Dziś", "Vandaag", "Tänään" },
    [S_WEEKDAYS] = { "Sun,Mon,Tue,Wed,Thu,Fri,Sat", "Sun,Mon,Tue,Wed,Thu,Fri,Sat", "søn,man,tir,ons,tor,fre,lør", "sun,mån,tys,ons,tor,fre,lau", "sun,mán,þri,mið,fim,fös,lau", "So,Mo,Di,Mi,Do,Fr,Sa", "sön,mån,tis,ons,tor,fre,lör", "søn,man,tir,ons,tor,fre,lør", "nd,pn,wt,śr,cz,pt,sb", "zo,ma,di,wo,do,vr,za", "su,ma,ti,ke,to,pe,la" },
    [S_SCREEN_OFF_FMT] = { "Screen off: %s", "Screen off: %s", "Skjerm av: %s", "Skjerm av: %s", "Slökkva á skjá: %s", "Bildschirm aus: %s", "Skärm av: %s", "Skærm slukkes: %s", "Wyłączanie ekranu: %s", "Scherm uit: %s", "Näyttö pois: %s" },
    [S_SCR_ALWAYS] = { "always", "always", "alltid", "alltid", "alltaf", "immer", "alltid", "altid", "zawsze", "altijd", "aina" },
    [S_SCR_BATTERY] = { "on battery", "on battery", "på batteri", "på batteri", "á rafhlöðu", "im Akkubetrieb", "på batteri", "på batteri", "na baterii", "op batterij", "akulla" },
    [S_SCR_NEVER] = { "never", "never, ever", "aldri", "aldri", "aldrei", "nie", "aldrig", "aldrig", "nigdy", "nooit", "ei koskaan" },
    [S_MONTHS] = { "January,February,March,April,May,June,July,August,September,October,November,December", "January,February,March,April,May,June,July,August,September,October,November,December", "januar,februar,mars,april,mai,juni,juli,august,september,oktober,november,desember", "januar,februar,mars,april,mai,juni,juli,august,september,oktober,november,desember", "janúar,febrúar,mars,apríl,maí,júní,júlí,ágúst,september,október,nóvember,desember", "Januar,Februar,März,April,Mai,Juni,Juli,August,September,Oktober,November,Dezember", "januari,februari,mars,april,maj,juni,juli,augusti,september,oktober,november,december", "januar,februar,marts,april,maj,juni,juli,august,september,oktober,november,december", "styczeń,luty,marzec,kwiecień,maj,czerwiec,lipiec,sierpień,wrzesień,październik,listopad,grudzień", "januari,februari,maart,april,mei,juni,juli,augustus,september,oktober,november,december", "tammikuu,helmikuu,maaliskuu,huhtikuu,toukokuu,kesäkuu,heinäkuu,elokuu,syyskuu,lokakuu,marraskuu,joulukuu" },
    [S_WATCH_FACE] = { "Watch face", "Watch face", "Urskive", "Urskive", "Úrskífa", "Zifferblatt", "Urtavla", "Urskive", "Tarcza", "Wijzerplaat", "Kellotaulu" },
    [S_SCREEN_OFF] = { "Screen off", "Screen off", "Skjerm av", "Skjerm av", "Slökkva á skjá", "Bildschirm aus", "Skärm av", "Skærm slukkes", "Wyłączanie ekranu", "Scherm uit", "Näyttö pois" },
    [S_UNITS] = { "Units", "Units", "Enheter", "Einingar", "Einingar", "Einheiten", "Enheter", "Enheder", "Jednostki", "Eenheden", "Yksiköt" },
    [S_UNITS_FMT] = { "Units: %s", "Units: %s", "Enheter: %s", "Einingar: %s", "Einingar: %s", "Einheiten: %s", "Enheter: %s", "Enheder: %s", "Jednostki: %s", "Eenheden: %s", "Yksiköt: %s" },
    [S_UNITS_AUTO] = { "Automatic (follows language)", "Automatic (follows language)", "Automatisk (følger språket)", "Automatisk (følgjer språket)", "Sjálfvirkt (fylgir tungumáli)", "Automatisch (nach Sprache)", "Automatiskt (följer språket)", "Automatisk (følger sproget)", "Automatycznie (wg języka)", "Automatisch (volgt taal)", "Automaattinen (kielen mukaan)" },
    [S_UNITS_METRIC] = { "Metric (°C, m/s, mm)", "Metric (°C, m/s, mm)", "Metrisk (°C, m/s, mm)", "Metrisk (°C, m/s, mm)", "Metrakerfi (°C, m/s, mm)", "Metrisch (°C, m/s, mm)", "Metriskt (°C, m/s, mm)", "Metrisk (°C, m/s, mm)", "Metryczne (°C, m/s, mm)", "Metrisch (°C, m/s, mm)", "Metrinen (°C, m/s, mm)" },
    [S_UNITS_UK] = { "British (°C, mph, mm)", "British (°C, mph, mm)", "Britisk (°C, mph, mm)", "Britisk (°C, mph, mm)", "Breskt (°C, mph, mm)", "Britisch (°C, mph, mm)", "Brittiskt (°C, mph, mm)", "Britisk (°C, mph, mm)", "Brytyjskie (°C, mph, mm)", "Brits (°C, mph, mm)", "Brittiläinen (°C, mph, mm)" },
    [S_UNITS_US] = { "US (°F, mph, in)", "Freedom units (°F, mph, in)", "Amerikansk (°F, mph, in)", "Amerikansk (°F, mph, in)", "Bandarískt (°F, mph, in)", "US-amerikanisch (°F, mph, in)", "Amerikanskt (°F, mph, in)", "Amerikansk (°F, mph, in)", "Amerykańskie (°F, mph, in)", "Amerikaans (°F, mph, in)", "Amerikkalainen (°F, mph, in)" },
    [S_WIFI_MODE] = { "Wi-Fi mode", "Wi-Fi mode", "Wi-Fi-modus", "Wi-Fi-modus", "Wi-Fi-hamur", "WLAN-Modus", "Wi-Fi-läge",
        "Wi-Fi-tilstand", "Tryb Wi-Fi", "Wifi-modus", "Wi-Fi-tila" },
    [S_WIFI_MODE_FMT] = { "Mode: %s", "Mode: %s", "Modus: %s", "Modus: %s", "Hamur: %s", "Modus: %s", "Läge: %s",
        "Tilstand: %s", "Tryb: %s", "Modus: %s", "Tila: %s" },
    [S_WIFI_MODE_OFF] = { "Off", "Off", "Av", "Av", "Slökkt", "Aus", "Av", "Fra", "Wyłączone", "Uit", "Pois" },
    [S_WIFI_MODE_ON] = { "Always on", "Always on, baby", "Alltid på", "Alltid på", "Alltaf kveikt", "Immer an", "Alltid på",
        "Altid tændt", "Zawsze włączone", "Altijd aan", "Aina päällä" },
    [S_WIFI_MODE_PERIODIC] = { "Sync every few hours", "Sync every few hours", "Synk med noen timers mellomrom",
        "Synk med nokre timars mellomrom", "Samstilla á nokkurra tíma fresti", "Alle paar Stunden synchronisieren",
        "Synka med några timmars mellanrum", "Synk med få timers mellemrum", "Synchronizuj co kilka godzin",
        "Om de paar uur synchroniseren", "Synkronoi muutaman tunnin välein" },
};

static int s_cur = 0;

int i18n_lang_count(void) { return NLANG; }

const char *i18n_lang_code(int idx)
{
    return (idx >= 0 && idx < (int)NLANG) ? s_langs[idx].code : s_langs[0].code;
}

const char *i18n_lang_native_name(int idx)
{
    return (idx >= 0 && idx < (int)NLANG) ? s_langs[idx].native : s_langs[0].native;
}

int i18n_lang_find(const char *code)
{
    for (int i = 0; code && i < (int)NLANG; i++) {
        if (strcmp(code, s_langs[i].code) == 0) {
            return i;
        }
    }
    return -1;
}

void i18n_set_lang(const char *code)
{
    int i = i18n_lang_find(code);
    s_cur = i < 0 ? 0 : i;
}

const char *tr(i18n_str_t s)
{
    if (s < 0 || s >= S_COUNT) {
        return "";
    }
    const char *t = s_str[s][s_cur];
    return t ? t : s_str[s][0];
}
