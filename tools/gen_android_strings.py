# Generates android/app/src/main/res/values*/strings.xml from one table so all
# languages always have the same keys. Order: en(UK) en-US nb nn is de sv da pl nl fi.
# US English defaults to the UK text, with a few overrides in US.
import os
from xml.sax.saxutils import escape

RES = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'android', 'app', 'src', 'main', 'res')
LANGS = ['en', 'en-US', 'nb', 'nn', 'is', 'de', 'sv', 'da', 'pl', 'nl', 'fi']

S = {
 'auto_sync_hint': ["The time is synced automatically when the watch comes into range.", "Tiden synkes automatisk når klokka kommer innen rekkevidde.", "Tida blir synkronisert automatisk når klokka kjem innan rekkjevidd.", "Tíminn er samstilltur sjálfkrafa þegar úrið kemur innan seilingar.", "Die Zeit wird automatisch synchronisiert, sobald die Uhr in Reichweite ist.", "Tiden synkas automatiskt när klockan kommer inom räckvidd.", "Tiden synkroniseres automatisk, når uret kommer inden for rækkevidde.", "Czas synchronizuje się automatycznie, gdy zegarek jest w zasięgu.", "De tijd wordt automatisch gesynchroniseerd zodra het horloge binnen bereik is.", "Aika synkronoidaan automaattisesti, kun kello tulee kantaman sisälle."],
 'disconnect_watch': ["Disconnect watch from app", "Koble klokka fra appen", "Kople klokka frå appen", "Aftengja úrið frá appinu", "Uhr von der App trennen", "Koppla bort klockan från appen", "Fjern uret fra appen", "Odłącz zegarek od aplikacji", "Horloge ontkoppelen van de app", "Irrota kello sovelluksesta"],
 'error_disconnected': ["Disconnected (status %1$d)", "Frakoblet (status %1$d)", "Fråkopla (status %1$d)", "Aftengt (staða %1$d)", "Verbindung getrennt (Status %1$d)", "Frånkopplad (status %1$d)", "Afbrudt (status %1$d)", "Rozłączono (status %1$d)", "Verbinding verbroken (status %1$d)", "Yhteys katkesi (tila %1$d)"],
 'error_discovery': ["Service discovery failed (%1$d)", "Tjenestesøk feilet (%1$d)", "Tenestesøk feila (%1$d)", "Þjónustuleit mistókst (%1$d)", "Dienstsuche fehlgeschlagen (%1$d)", "Tjänstesökning misslyckades (%1$d)", "Tjenestesøgning mislykkedes (%1$d)", "Wykrywanie usług nie powiodło się (%1$d)", "Services zoeken mislukt (%1$d)", "Palveluiden haku epäonnistui (%1$d)"],
 'error_gatt': ["Bluetooth error %1$d", "Bluetooth-feil %1$d", "Bluetooth-feil %1$d", "Bluetooth-villa %1$d", "Bluetooth-Fehler %1$d", "Bluetooth-fel %1$d", "Bluetooth-fejl %1$d", "Błąd Bluetooth %1$d", "Bluetooth-fout %1$d", "Bluetooth-virhe %1$d"],
 'error_gatt_start': ["Could not start the Bluetooth operation", "Kunne ikke starte Bluetooth-operasjonen", "Kunne ikkje starte Bluetooth-operasjonen", "Ekki tókst að hefja Bluetooth-aðgerð", "Bluetooth-Vorgang konnte nicht gestartet werden", "Kunde inte starta Bluetooth-åtgärden", "Kunne ikke starte Bluetooth-handlingen", "Nie można rozpocząć operacji Bluetooth", "Kan Bluetooth-actie niet starten", "Bluetooth-toimintoa ei voitu aloittaa"],
 'error_missing_characteristic': ["The watch lacks %1$s – old firmware?", "Klokka mangler %1$s – gammel fastvare?", "Klokka manglar %1$s – gammal fastvare?", "Úrið vantar %1$s – gamall fastbúnaður?", "Der Uhr fehlt %1$s – alte Firmware?", "Klockan saknar %1$s – gammal firmware?", "Uret mangler %1$s – gammel firmware?", "Zegarkowi brakuje %1$s – stare oprogramowanie?", "Het horloge mist %1$s – oude firmware?", "Kellosta puuttuu %1$s – vanha laiteohjelmisto?"],
 'error_password_length': ["The password can be at most 64 bytes", "Passordet kan være maks 64 byte", "Passordet kan vere maks 64 byte", "Lykilorðið má vera að hámarki 64 bæti", "Das Passwort darf höchstens 64 Byte lang sein", "Lösenordet får vara högst 64 byte", "Adgangskoden må højst være 64 byte", "Hasło może mieć maksymalnie 64 bajty", "Het wachtwoord mag maximaal 64 bytes zijn", "Salasana voi olla enintään 64 tavua"],
 'error_prefix': ["Error: %1$s", "Feil: %1$s", "Feil: %1$s", "Villa: %1$s", "Fehler: %1$s", "Fel: %1$s", "Fejl: %1$s", "Błąd: %1$s", "Fout: %1$s", "Virhe: %1$s"],
 'error_scan_failed': ["The search failed on the watch", "Søket feilet på klokka", "Søket feila på klokka", "Leitin mistókst á úrinu", "Die Suche auf der Uhr ist fehlgeschlagen", "Sökningen misslyckades på klockan", "Søgningen mislykkedes på uret", "Wyszukiwanie na zegarku nie powiodło się", "Zoeken op het horloge is mislukt", "Haku epäonnistui kellossa"],
 'error_scan_timeout': ["The search timed out", "Søket tok for lang tid", "Søket tok for lang tid", "Leitin rann út á tíma", "Zeitüberschreitung bei der Suche", "Sökningen tog för lång tid", "Søgningen tog for lang tid", "Przekroczono czas wyszukiwania", "Zoeken duurde te lang", "Haku aikakatkaistiin"],
 'error_setting_rejected': ["The watch rejected “%1$s”", "Klokka avviste «%1$s»", "Klokka avviste «%1$s»", "Úrið hafnaði „%1$s“", "Die Uhr hat „%1$s“ abgelehnt", "Klockan avvisade ”%1$s”", "Uret afviste »%1$s«", "Zegarek odrzucił „%1$s”", "Het horloge heeft ‘%1$s’ geweigerd", "Kello hylkäsi arvon ”%1$s”"],
 'error_ssid_length': ["The network name must be 1–32 bytes", "Nettverksnavnet må være 1–32 byte", "Nettverksnamnet må vere 1–32 byte", "Heiti netsins verður að vera 1–32 bæti", "Der Netzwerkname muss 1–32 Byte lang sein", "Nätverksnamnet måste vara 1–32 byte", "Netværksnavnet skal være 1–32 byte", "Nazwa sieci musi mieć 1–32 bajty", "De netwerknaam moet 1–32 bytes zijn", "Verkon nimen on oltava 1–32 tavua"],
 'error_timeout': ["The watch did not respond in time", "Klokka svarte ikke i tide", "Klokka svarte ikkje i tide", "Úrið svaraði ekki í tæka tíð", "Die Uhr hat nicht rechtzeitig geantwortet", "Klockan svarade inte i tid", "Uret svarede ikke i tide", "Zegarek nie odpowiedział na czas", "Het horloge reageerde niet op tijd", "Kello ei vastannut ajoissa"],
 'error_unknown': ["unknown error", "ukjent feil", "ukjend feil", "óþekkt villa", "unbekannter Fehler", "okänt fel", "ukendt fejl", "nieznany błąd", "onbekende fout", "tuntematon virhe"],
 'face_classic': ["Classic", "Klassisk", "Klassisk", "Klassísk", "Klassisch", "Klassisk", "Klassisk", "Klasyczna", "Klassiek", "Klassinen"],
 'face_guilloche': ["Guilloché"] * 10,
 'find_watch': ["Find and connect the watch", "Finn og koble til klokka", "Finn og kople til klokka", "Finna og tengja úrið", "Uhr suchen und verbinden", "Hitta och anslut klockan", "Find og forbind uret", "Znajdź i połącz zegarek", "Horloge zoeken en verbinden", "Etsi ja yhdistä kello"],
 'grant_permission': ["Grant access", "Gi tilgang", "Gje tilgang", "Veita aðgang", "Zugriff erlauben", "Ge åtkomst", "Giv adgang", "Zezwól na dostęp", "Toegang verlenen", "Salli käyttö"],
 'hidden_ssid': ["Network name (SSID)", "Nettverksnavn (SSID)", "Nettverksnamn (SSID)", "Heiti nets (SSID)", "Netzwerkname (SSID)", "Nätverksnamn (SSID)", "Netværksnavn (SSID)", "Nazwa sieci (SSID)", "Netwerknaam (SSID)", "Verkon nimi (SSID)"],
 'hide': ["Hide", "Skjul", "Gøym", "Fela", "Verbergen", "Dölj", "Skjul", "Ukryj", "Verbergen", "Piilota"],
 'show': ["Show", "Vis", "Vis", "Sýna", "Anzeigen", "Visa", "Vis", "Pokaż", "Tonen", "Näytä"],
 'last_synced': ["Last synced: %1$s", "Sist synket: %1$s", "Sist synkronisert: %1$s", "Síðast samstillt: %1$s", "Zuletzt synchronisiert: %1$s", "Senast synkad: %1$s", "Sidst synkroniseret: %1$s", "Ostatnia synchronizacja: %1$s", "Laatst gesynchroniseerd: %1$s", "Viimeksi synkronoitu: %1$s"],
 'need_bt_permission': ["The app needs Bluetooth access.", "Appen trenger Bluetooth-tilgang.", "Appen treng tilgang til Bluetooth.", "Appið þarf aðgang að Bluetooth.", "Die App benötigt Bluetooth-Zugriff.", "Appen behöver Bluetooth-åtkomst.", "Appen skal have adgang til Bluetooth.", "Aplikacja potrzebuje dostępu do Bluetooth.", "De app heeft Bluetooth-toegang nodig.", "Sovellus tarvitsee Bluetooth-käyttöoikeuden."],
 'net_open': ["Open network", "Åpent nettverk", "Ope nettverk", "Opið net", "Offenes Netzwerk", "Öppet nätverk", "Åbent netværk", "Sieć otwarta", "Open netwerk", "Avoin verkko"],
 'net_secured': ["Password protected", "Passordbeskyttet", "Passordverna", "Varið með lykilorði", "Passwortgeschützt", "Lösenordsskyddat", "Beskyttet med adgangskode", "Chroniona hasłem", "Beveiligd met wachtwoord", "Salasanasuojattu"],
 'no_networks': ["The watch found no networks.", "Klokka fant ingen nettverk.", "Klokka fann ingen nettverk.", "Úrið fann engin net.", "Die Uhr hat keine Netzwerke gefunden.", "Klockan hittade inga nätverk.", "Uret fandt ingen netværk.", "Zegarek nie znalazł żadnych sieci.", "Het horloge heeft geen netwerken gevonden.", "Kello ei löytänyt verkkoja."],
 'no_watch_yet': ["No watch connected to the app yet.", "Ingen klokke koblet til appen ennå.", "Inga klokke kopla til appen enno.", "Ekkert úr tengt við appið enn.", "Noch keine Uhr mit der App verbunden.", "Ingen klocka ansluten till appen ännu.", "Intet ur forbundet til appen endnu.", "Żaden zegarek nie jest jeszcze połączony z aplikacją.", "Nog geen horloge aan de app gekoppeld.", "Sovellukseen ei ole vielä yhdistetty kelloa."],
 'not_synced_yet': ["Not synced yet", "Ikke synket ennå", "Ikkje synkronisert enno", "Ekki samstillt enn", "Noch nicht synchronisiert", "Inte synkad än", "Ikke synkroniseret endnu", "Jeszcze nie zsynchronizowano", "Nog niet gesynchroniseerd", "Ei vielä synkronoitu"],
 'other_network': ["Other or hidden network…", "Annet eller skjult nettverk …", "Anna eller skjult nettverk …", "Annað eða falið net …", "Anderes oder verstecktes Netzwerk …", "Annat eller dolt nätverk …", "Andet eller skjult netværk …", "Inna lub ukryta sieć…", "Ander of verborgen netwerk…", "Muu tai piilotettu verkko…"],
 'pairing_hint': ["The first time, the phone asks to pair: check that the code matches and tap Yes on the watch.", "Første gang ber telefonen om paring: sjekk at koden er lik, og trykk Ja på klokka.", "Første gongen ber telefonen om paring: sjekk at koden er lik, og trykk Ja på klokka.", "Í fyrsta skipti biður síminn um pörun: athugaðu að kóðinn sé sá sami og ýttu á Já á úrinu.", "Beim ersten Mal fragt das Telefon nach einer Kopplung: Prüfe, ob der Code übereinstimmt, und tippe auf der Uhr auf Ja.", "Första gången ber telefonen om parkoppling: kontrollera att koden stämmer och tryck Ja på klockan.", "Første gang beder telefonen om parring: tjek, at koden er ens, og tryk Ja på uret.", "Za pierwszym razem telefon poprosi o sparowanie: sprawdź, czy kod się zgadza, i dotknij Tak na zegarku.", "De eerste keer vraagt de telefoon om te koppelen: controleer of de code overeenkomt en tik op Ja op het horloge.", "Ensimmäisellä kerralla puhelin pyytää pariliitosta: tarkista, että koodi täsmää, ja napauta kellosta Kyllä."],
 'password_for': ["Password for %1$s", "Passord for %1$s", "Passord for %1$s", "Lykilorð fyrir %1$s", "Passwort für %1$s", "Lösenord för %1$s", "Adgangskode til %1$s", "Hasło do %1$s", "Wachtwoord voor %1$s", "Verkon %1$s salasana"],
 'presence_synced_no_time': ["%1$s (the watch had no time)", "%1$s (klokka hadde ingen tid)", "%1$s (klokka hadde inga tid)", "%1$s (úrið hafði engan tíma)", "%1$s (die Uhr hatte keine Zeit)", "%1$s (klockan hade ingen tid)", "%1$s (uret havde ingen tid)", "%1$s (zegarek nie miał ustawionego czasu)", "%1$s (het horloge had geen tijd)", "%1$s (kellossa ei ollut aikaa)"],
 'presence_synced_offset': ["%1$s (off by %2$d s)", "%1$s (avvik %2$d s)", "%1$s (avvik %2$d s)", "%1$s (frávik %2$d s)", "%1$s (Abweichung %2$d s)", "%1$s (avvikelse %2$d s)", "%1$s (afvigelse %2$d s)", "%1$s (odchylenie %2$d s)", "%1$s (afwijking %2$d s)", "%1$s (poikkeama %2$d s)"],
 'refresh_status': ["Status", "Status", "Status", "Staða", "Status", "Status", "Status", "Stan", "Status", "Tila"],
 'save_and_connect': ["Save and connect", "Lagre og koble til", "Lagre og kople til", "Vista og tengjast", "Speichern und verbinden", "Spara och anslut", "Gem og forbind", "Zapisz i połącz", "Opslaan en verbinden", "Tallenna ja yhdistä"],
 'scan': ["Search", "Søk", "Søk", "Leita", "Suchen", "Sök", "Søg", "Szukaj", "Zoeken", "Hae"],
 'section_watch': ["Watch", "Klokke", "Klokke", "Úr", "Uhr", "Klocka", "Ur", "Zegarek", "Horloge", "Kello"],
 'section_wifi': ["Wi-Fi on the watch", "Wi-Fi på klokka", "Wi-Fi på klokka", "Wi-Fi á úrinu", "WLAN auf der Uhr", "Wi-Fi på klockan", "Wi-Fi på uret", "Wi-Fi w zegarku", "Wifi op het horloge", "Kellon Wi-Fi"],
 'status_network_saved': ["Saved. Wi-Fi: %1$s", "Lagret. Wi-Fi: %1$s", "Lagra. Wi-Fi: %1$s", "Vistað. Wi-Fi: %1$s", "Gespeichert. WLAN: %1$s", "Sparat. Wi-Fi: %1$s", "Gemt. Wi-Fi: %1$s", "Zapisano. Wi-Fi: %1$s", "Opgeslagen. Wifi: %1$s", "Tallennettu. Wi-Fi: %1$s"],
 'status_reading': ["Reading from the watch…", "Leser fra klokka …", "Les frå klokka …", "Les af úrinu …", "Lese von der Uhr …", "Läser från klockan …", "Læser fra uret …", "Odczyt z zegarka…", "Lezen van het horloge…", "Luetaan kellosta…"],
 'status_ready': ["Connected to the watch.", "Koblet til klokka.", "Kopla til klokka.", "Tengt við úrið.", "Mit der Uhr verbunden.", "Ansluten till klockan.", "Forbundet til uret.", "Połączono z zegarkiem.", "Verbonden met het horloge.", "Yhdistetty kelloon."],
 'status_saved': ["Saved.", "Lagret.", "Lagra.", "Vistað.", "Gespeichert.", "Sparat.", "Gemt.", "Zapisano.", "Opgeslagen.", "Tallennettu."],
 'status_saving': ["Saving…", "Lagrer …", "Lagrar …", "Vista …", "Speichere …", "Sparar …", "Gemmer …", "Zapisywanie…", "Opslaan…", "Tallennetaan…"],
 'status_saving_network': ["Saving network…", "Lagrer nettverk …", "Lagrar nettverk …", "Vista net …", "Speichere Netzwerk …", "Sparar nätverk …", "Gemmer netværk …", "Zapisywanie sieci…", "Netwerk opslaan…", "Tallennetaan verkkoa…"],
 'status_scanning': ["Searching for networks…", "Søker etter nettverk …", "Søkjer etter nettverk …", "Leita að netum …", "Suche nach Netzwerken …", "Söker efter nätverk …", "Søger efter netværk …", "Wyszukiwanie sieci…", "Zoeken naar netwerken…", "Etsitään verkkoja…"],
 'status_syncing': ["Syncing time…", "Synker tid …", "Synkroniserer tida …", "Samstilli tíma …", "Synchronisiere Zeit …", "Synkar tid …", "Synkroniserer tid …", "Synchronizacja czasu…", "Tijd synchroniseren…", "Synkronoidaan aikaa…"],
 'status_time_ok': ["Time OK. Off by %1$d s before sync.", "Tid OK. Avvik før synk: %1$d s.", "Tida er OK. Avvik før synkronisering: %1$d s.", "Tími í lagi. Frávik fyrir samstillingu: %1$d s.", "Zeit OK. Abweichung vor der Synchronisierung: %1$d s.", "Tiden OK. Avvikelse före synk: %1$d s.", "Tid OK. Afvigelse før synkronisering: %1$d s.", "Czas OK. Odchylenie przed synchronizacją: %1$d s.", "Tijd OK. Afwijking vóór synchronisatie: %1$d s.", "Aika OK. Poikkeama ennen synkronointia: %1$d s."],
 'status_time_set_no_time': ["Time set (the watch had no time).", "Tid satt (klokka hadde ingen tid).", "Tida er sett (klokka hadde inga tid).", "Tími stilltur (úrið hafði engan tíma).", "Zeit gesetzt (die Uhr hatte keine Zeit).", "Tiden inställd (klockan hade ingen tid).", "Tid indstillet (uret havde ingen tid).", "Ustawiono czas (zegarek nie miał czasu).", "Tijd ingesteld (het horloge had geen tijd).", "Aika asetettu (kellossa ei ollut aikaa)."],
 'status_updated': ["Status updated.", "Status oppdatert.", "Status oppdatert.", "Staða uppfærð.", "Status aktualisiert.", "Status uppdaterad.", "Status opdateret.", "Zaktualizowano stan.", "Status bijgewerkt.", "Tila päivitetty."],
 'status_watch_forgotten': ["The app has forgotten the watch. Remove the pairing in the Bluetooth settings too.", "Appen har glemt klokka. Fjern paringen i Bluetooth-innstillingene også.", "Appen har gløymt klokka. Fjern paringa i Bluetooth-innstillingane òg.", "Appið hefur gleymt úrinu. Fjarlægðu líka pörunina í Bluetooth-stillingum.", "Die App hat die Uhr vergessen. Entferne auch die Kopplung in den Bluetooth-Einstellungen.", "Appen har glömt klockan. Ta även bort parkopplingen i Bluetooth-inställningarna.", "Appen har glemt uret. Fjern også parringen i Bluetooth-indstillingerne.", "Aplikacja zapomniała zegarek. Usuń też parowanie w ustawieniach Bluetooth.", "De app is het horloge vergeten. Verwijder ook de koppeling in de Bluetooth-instellingen.", "Sovellus unohti kellon. Poista myös pariliitos Bluetooth-asetuksista."],
 'status_watch_not_found': ["Could not find the watch: %1$s", "Fant ikke klokka: %1$s", "Fann ikkje klokka: %1$s", "Fann ekki úrið: %1$s", "Uhr nicht gefunden: %1$s", "Hittade inte klockan: %1$s", "Kunne ikke finde uret: %1$s", "Nie znaleziono zegarka: %1$s", "Horloge niet gevonden: %1$s", "Kelloa ei löytynyt: %1$s"],
 'status_wifi_forgotten': ["The network is forgotten.", "Nettverket er glemt.", "Nettverket er gløymt.", "Netinu hefur verið gleymt.", "Das Netzwerk wurde vergessen.", "Nätverket är glömt.", "Netværket er glemt.", "Sieć została zapomniana.", "Het netwerk is vergeten.", "Verkko unohdettiin."],
 'status_wifi_off': ["Wi-Fi turned off.", "Wi-Fi slått av.", "Wi-Fi slått av.", "Slökkt á Wi-Fi.", "WLAN ausgeschaltet.", "Wi-Fi avstängt.", "Wi-Fi slået fra.", "Wyłączono Wi-Fi.", "Wifi uitgeschakeld.", "Wi-Fi kytketty pois."],
 'status_wifi_on': ["Turning Wi-Fi on.", "Slår på Wi-Fi.", "Slår på Wi-Fi.", "Kveiki á Wi-Fi.", "WLAN wird eingeschaltet.", "Slår på Wi-Fi.", "Tænder Wi-Fi.", "Włączanie Wi-Fi.", "Wifi wordt ingeschakeld.", "Wi-Fi kytketään päälle."],
 'status_working': ["Working…", "Jobber …", "Arbeider …", "Vinn …", "Bitte warten …", "Arbetar …", "Arbejder …", "Trwa…", "Bezig…", "Odota…"],
 'sync_now': ["Sync time now", "Synk tid nå", "Synkroniser tida no", "Samstilla tíma núna", "Zeit jetzt synchronisieren", "Synka tiden nu", "Synkroniser tid nu", "Synchronizuj czas teraz", "Tijd nu synchroniseren", "Synkronoi aika nyt"],
 'watch_address': ["Watch: %1$s", "Klokke: %1$s", "Klokke: %1$s", "Úr: %1$s", "Uhr: %1$s", "Klocka: %1$s", "Ur: %1$s", "Zegarek: %1$s", "Horloge: %1$s", "Kello: %1$s"],
 'watch_face': ["Watch face", "Urskive", "Urskive", "Úrskífa", "Zifferblatt", "Urtavla", "Urskive", "Tarcza", "Wijzerplaat", "Kellotaulu"],
 'watch_language': ["Language on the watch", "Språk på klokka", "Språk på klokka", "Tungumál á úrinu", "Sprache der Uhr", "Språk på klockan", "Sprog på uret", "Język zegarka", "Taal op het horloge", "Kellon kieli"],
 'wifi_forget': ["Forget", "Glem", "Gløym", "Gleyma", "Vergessen", "Glöm", "Glem", "Zapomnij", "Vergeten", "Unohda"],
 'wifi_network': ["Network: %1$s", "Nettverk: %1$s", "Nettverk: %1$s", "Net: %1$s", "Netzwerk: %1$s", "Nätverk: %1$s", "Netværk: %1$s", "Sieć: %1$s", "Netwerk: %1$s", "Verkko: %1$s"],
 'wifi_ntp_synced': ["Time synced over the internet (NTP)", "Tid synket over internett (NTP)", "Tida synkronisert over internett (NTP)", "Tími samstilltur um netið (NTP)", "Zeit über das Internet synchronisiert (NTP)", "Tid synkad via internet (NTP)", "Tid synkroniseret via internettet (NTP)", "Czas zsynchronizowany przez internet (NTP)", "Tijd gesynchroniseerd via internet (NTP)", "Aika synkronoitu internetin kautta (NTP)"],
 'wifi_off': ["Off", "Av", "Av", "Slökkva", "Aus", "Av", "Fra", "Wyłącz", "Uit", "Pois"],
 'wifi_on': ["On", "På", "På", "Kveikja", "Ein", "På", "Til", "Włącz", "Aan", "Päälle"],
 'wifi_periodic': ["Periodic", "Periodisk", "Periodisk", "Reglulega", "Periodisch", "Periodiskt", "Periodisk", "Okresowo", "Periodiek", "Ajoittain"],
 'status_wifi_periodic': ["Wi-Fi will connect every few hours for time and weather.", "Wi-Fi kobler til med noen timers mellomrom for tid og vær.", "Wi-Fi koplar til med nokre timars mellomrom for tid og vêr.", "Wi-Fi tengist á nokkurra klukkustunda fresti fyrir tíma og veður.", "WLAN verbindet sich alle paar Stunden für Uhrzeit und Wetter.", "Wi-Fi ansluter med några timmars mellanrum för tid och väder.", "Wi-Fi forbinder med få timers mellemrum for tid og vejr.", "Wi-Fi łączy się co kilka godzin po czas i pogodę.", "Wifi maakt om de paar uur verbinding voor tijd en weer.", "Wi-Fi yhdistää muutaman tunnin välein ajan ja sään takia."],
 'wifi_mode_now': ["Mode: %1$s", "Modus: %1$s", "Modus: %1$s", "Hamur: %1$s", "Modus: %1$s", "Läge: %1$s", "Tilstand: %1$s", "Tryb: %1$s", "Modus: %1$s", "Tila: %1$s"],
 'wifi_state_connected': ["connected", "tilkoblet", "tilkopla", "tengt", "verbunden", "ansluten", "forbundet", "połączono", "verbonden", "yhdistetty"],
 'wifi_state_connecting': ["connecting…", "kobler til …", "koplar til …", "tengist …", "verbinde …", "ansluter …", "forbinder …", "łączenie…", "verbinden…", "yhdistetään…"],
 'wifi_state_failed': ["failed (wrong password or out of range?)", "feilet (feil passord eller utenfor rekkevidde?)", "feila (feil passord eller utanfor rekkjevidd?)", "mistókst (rangt lykilorð eða utan seilingar?)", "fehlgeschlagen (falsches Passwort oder außer Reichweite?)", "misslyckades (fel lösenord eller utom räckvidd?)", "mislykkedes (forkert adgangskode eller uden for rækkevidde?)", "błąd (złe hasło lub poza zasięgiem?)", "mislukt (verkeerd wachtwoord of buiten bereik?)", "epäonnistui (väärä salasana tai kantaman ulkopuolella?)"],
 'wifi_state_not_configured': ["not set up", "ikke satt opp", "ikkje sett opp", "ekki uppsett", "nicht eingerichtet", "inte konfigurerat", "ikke sat op", "nieskonfigurowane", "niet ingesteld", "ei määritetty"],
 'wifi_state_off': ["off", "av", "av", "slökkt", "aus", "av", "fra", "wyłączone", "uit", "pois"],
 'wifi_state_unknown': ["unknown (%1$d)", "ukjent (%1$d)", "ukjend (%1$d)", "óþekkt (%1$d)", "unbekannt (%1$d)", "okänt (%1$d)", "ukendt (%1$d)", "nieznany (%1$d)", "onbekend (%1$d)", "tuntematon (%1$d)"],
 'wifi_status': ["Status: %1$s", "Status: %1$s", "Status: %1$s", "Staða: %1$s", "Status: %1$s", "Status: %1$s", "Status: %1$s", "Stan: %1$s", "Status: %1$s", "Tila: %1$s"],
 'section_weather': ['Weather', 'Vær', 'Vêr', 'Veður', 'Wetter', 'Väder', 'Vejr', 'Pogoda', 'Weer', 'Sää'],
 'weather_update': ['Update weather', 'Oppdater været', 'Oppdater vêret', 'Uppfæra veður', 'Wetter aktualisieren', 'Uppdatera vädret', 'Opdater vejret', 'Aktualizuj pogodę', 'Weer bijwerken', 'Päivitä sää'],
 'weather_need_location': ["The forecast uses the phone's approximate location.", 'Værmeldingen bruker telefonens omtrentlige posisjon.', 'Vêrmeldinga bruker den omtrentlege posisjonen til telefonen.', 'Veðurspáin notar áætlaða staðsetningu símans.', 'Die Vorhersage nutzt den ungefähren Standort des Telefons.', 'Prognosen använder telefonens ungefärliga plats.', 'Vejrudsigten bruger telefonens omtrentlige placering.', 'Prognoza korzysta z przybliżonej lokalizacji telefonu.', 'Het weerbericht gebruikt de geschatte locatie van de telefoon.', 'Ennuste käyttää puhelimen likimääräistä sijaintia.'],
 'weather_grant_location': ['Allow location', 'Tillat posisjon', 'Tillat posisjon', 'Leyfa staðsetningu', 'Standort erlauben', 'Tillåt plats', 'Tillad placering', 'Zezwól na lokalizację', 'Locatie toestaan', 'Salli sijainti'],
 'status_weather_fetching': ['Fetching forecast…', 'Henter værmelding …', 'Hentar vêrmelding …', 'Sæki veðurspá …', 'Lade Vorhersage …', 'Hämtar prognos …', 'Henter vejrudsigt …', 'Pobieranie prognozy…', 'Weerbericht ophalen…', 'Haetaan ennustetta…'],
 'status_weather_sent': ['Forecast for %1$s sent to the watch.', 'Værmelding for %1$s sendt til klokka.', 'Vêrmelding for %1$s sendt til klokka.', 'Veðurspá fyrir %1$s send á úrið.', 'Vorhersage für %1$s an die Uhr gesendet.', 'Prognos för %1$s skickad till klockan.', 'Vejrudsigt for %1$s sendt til uret.', 'Prognozę dla: %1$s wysłano do zegarka.', 'Weerbericht voor %1$s naar het horloge gestuurd.', 'Ennuste paikalle %1$s lähetetty kelloon.'],
 'weather_none': ['No forecast sent yet.', 'Ingen værmelding sendt ennå.', 'Inga vêrmelding sendt enno.', 'Engin veðurspá send enn.', 'Noch keine Vorhersage gesendet.', 'Ingen prognos skickad än.', 'Ingen vejrudsigt sendt endnu.', 'Nie wysłano jeszcze prognozy.', 'Nog geen weerbericht verstuurd.', 'Ennustetta ei ole vielä lähetetty.'],
 'weather_last': ['%1$s, fetched %2$s', '%1$s, hentet %2$s', '%1$s, henta %2$s', '%1$s, sótt %2$s', '%1$s, abgerufen %2$s', '%1$s, hämtad %2$s', '%1$s, hentet %2$s', '%1$s, pobrano %2$s', '%1$s, opgehaald %2$s', '%1$s, haettu %2$s'],
 'error_no_location': ['No position available', 'Ingen posisjon tilgjengelig', 'Ingen posisjon tilgjengeleg', 'Engin staðsetning tiltæk', 'Kein Standort verfügbar', 'Ingen plats tillgänglig', 'Ingen placering tilgængelig', 'Brak dostępnej lokalizacji', 'Geen locatie beschikbaar', 'Sijaintia ei saatavilla'],
 'weather_source': ['Data: MET Norway (yr.no)', 'Data: Meteorologisk institutt (yr.no)', 'Data: Meteorologisk institutt (yr.no)', 'Gögn: MET Norway (yr.no)', 'Daten: MET Norway (yr.no)', 'Data: MET Norway (yr.no)', 'Data: MET Norway (yr.no)', 'Dane: MET Norway (yr.no)', 'Gegevens: MET Norway (yr.no)', 'Tiedot: MET Norway (yr.no)'],
 'section_diag': ['Diagnostics', 'Diagnostikk', 'Diagnostikk', 'Greining', 'Diagnose', 'Diagnostik', 'Diagnostik', 'Diagnostyka', 'Diagnose', 'Diagnostiikka'],
 'diag_live': ['Live', 'Direkte', 'Direkte', 'Í beinni', 'Live', 'Live', 'Live', 'Na żywo', 'Live', 'Reaaliaikainen'],
 'diag_hint': ['While on, the app reads sensors and status from the watch every second.', 'Når dette er på, leser appen sensorer og status fra klokka hvert sekund.', 'Når dette er på, les appen sensorar og status frå klokka kvart sekund.', 'Á meðan kveikt er les appið skynjara og stöðu úrsins á hverri sekúndu.', 'Solange aktiv, liest die App jede Sekunde Sensoren und Status der Uhr.', 'När det är på läser appen sensorer och status från klockan varje sekund.', 'Når det er slået til, læser appen sensorer og status fra uret hvert sekund.', 'Gdy włączone, aplikacja co sekundę odczytuje czujniki i stan zegarka.', 'Zolang dit aan staat, leest de app elke seconde sensoren en status van het horloge.', 'Kun tämä on päällä, sovellus lukee kellon anturit ja tilan sekunnin välein.'],
 'diag_time': ['Time', 'Tid', 'Tid', 'Tími', 'Zeit', 'Tid', 'Tid', 'Czas', 'Tijd', 'Aika'],
 'diag_rtc': ['RTC (UTC)', 'RTC (UTC)', 'RTC (UTC)', 'RTC (UTC)', 'RTC (UTC)', 'RTC (UTC)', 'RTC (UTC)', 'RTC (UTC)', 'RTC (UTC)', 'RTC (UTC)'],
 'diag_uptime': ['Uptime', 'Oppetid', 'Oppetid', 'Uppitími', 'Laufzeit', 'Drifttid', 'Oppetid', 'Czas pracy', 'Bedrijfstijd', 'Käyntiaika'],
 'diag_battery': ['Battery', 'Batteri', 'Batteri', 'Rafhlaða', 'Akku', 'Batteri', 'Batteri', 'Bateria', 'Batterij', 'Akku'],
 'diag_usb': ['USB', 'USB', 'USB', 'USB', 'USB', 'USB', 'USB', 'USB', 'USB', 'USB'],
 'diag_temp': ['Temperature', 'Temperatur', 'Temperatur', 'Hitastig', 'Temperatur', 'Temperatur', 'Temperatur', 'Temperatura', 'Temperatuur', 'Lämpötila'],
 'diag_accel': ['Accelerometer', 'Akselerometer', 'Akselerometer', 'Hröðunarmælir', 'Beschleunigung', 'Accelerometer', 'Accelerometer', 'Akcelerometr', 'Versnellingsmeter', 'Kiihtyvyysanturi'],
 'diag_raises': ['Wrist raises', 'Håndleddsløft', 'Handleddsløft', 'Úlnliðslyftingar', 'Handgelenk-Gesten', 'Handledslyft', 'Håndledsløft', 'Uniesienia nadgarstka', 'Polsbewegingen', 'Ranteen nostot'],
 'diag_memory': ['Memory', 'Minne', 'Minne', 'Minni', 'Speicher', 'Minne', 'Hukommelse', 'Pamięć', 'Geheugen', 'Muisti'],
 'diag_memory_value': ['%1$d of %2$d kB free (min %3$d kB)', '%1$d av %2$d kB ledig (min %3$d kB)', '%1$d av %2$d kB ledig (min %3$d kB)', '%1$d af %2$d kB laust (lágm. %3$d kB)', '%1$d von %2$d kB frei (min. %3$d kB)', '%1$d av %2$d kB ledigt (min %3$d kB)', '%1$d af %2$d kB ledig (min. %3$d kB)', '%1$d z %2$d kB wolne (min. %3$d kB)', '%1$d van %2$d kB vrij (min. %3$d kB)', '%1$d / %2$d kB vapaana (väh. %3$d kB)'],
 'diag_wifi': ['Wi-Fi', 'Wi-Fi', 'Wi-Fi', 'Wi-Fi', 'WLAN', 'Wi-Fi', 'Wi-Fi', 'Wi-Fi', 'Wifi', 'Wi-Fi'],
 'diag_ble': ['Bluetooth', 'Bluetooth', 'Bluetooth', 'Bluetooth', 'Bluetooth', 'Bluetooth', 'Bluetooth', 'Bluetooth', 'Bluetooth', 'Bluetooth'],
 'diag_ble_value': ['%1$d connections since start, %2$d paired', '%1$d tilkoblinger siden start, %2$d paret', '%1$d tilkoplingar sidan start, %2$d para', '%1$d tengingar frá ræsingu, %2$d paraðar', '%1$d Verbindungen seit Start, %2$d gekoppelt', '%1$d anslutningar sedan start, %2$d parkopplade', '%1$d forbindelser siden start, %2$d parret', 'Połączeń od startu: %1$d, sparowane: %2$d', '%1$d verbindingen sinds start, %2$d gekoppeld', '%1$d yhteyttä käynnistyksestä, %2$d pariliitetty'],
 'diag_firmware': ['Firmware', 'Fastvare', 'Fastvare', 'Fastbúnaður', 'Firmware', 'Firmware', 'Firmware', 'Oprogramowanie', 'Firmware', 'Laiteohjelmisto'],
 'diag_no_battery': ['no battery', 'ingen batteri', 'ingen batteri', 'engin rafhlaða', 'kein Akku', 'inget batteri', 'intet batteri', 'brak baterii', 'geen batterij', 'ei akkua'],
 'diag_charging': ['charging', 'lader', 'ladar', 'í hleðslu', 'lädt', 'laddar', 'oplader', 'ładowanie', 'laden', 'latautuu'],
 'diag_discharging': ['discharging', 'utlades', 'vert utlada', 'afhleðsla', 'entlädt', 'laddas ur', 'aflades', 'rozładowywanie', 'ontladen', 'purkautuu'],
 'diag_idle': ['idle', 'hviler', 'kviler', 'í bið', 'Leerlauf', 'vilar', 'hviler', 'bezczynny', 'inactief', 'lepotila'],
 'versions': ['App %1$s · watch %2$s', 'App %1$s · klokke %2$s', 'App %1$s · klokke %2$s', 'App %1$s · úr %2$s', 'App %1$s · Uhr %2$s', 'App %1$s · klocka %2$s', 'App %1$s · ur %2$s', 'Aplikacja %1$s · zegarek %2$s', 'App %1$s · horloge %2$s', 'Sovellus %1$s · kello %2$s'],
 'weather_place_auto': ["Location: the phone's position", 'Sted: telefonens posisjon', 'Stad: posisjonen til telefonen', 'Staður: staðsetning símans', 'Ort: Standort des Telefons', 'Plats: telefonens position', 'Sted: telefonens placering', 'Miejsce: lokalizacja telefonu', 'Plaats: locatie van de telefoon', 'Paikka: puhelimen sijainti'],
 'weather_place_fixed': ['Location: %1$s', 'Sted: %1$s', 'Stad: %1$s', 'Staður: %1$s', 'Ort: %1$s', 'Plats: %1$s', 'Sted: %1$s', 'Miejsce: %1$s', 'Plaats: %1$s', 'Paikka: %1$s'],
 'weather_place_search': ['Search for a place (yr.no)', 'Søk etter sted (yr.no)', 'Søk etter stad (yr.no)', 'Leita að stað (yr.no)', 'Ort suchen (yr.no)', 'Sök efter plats (yr.no)', 'Søg efter sted (yr.no)', 'Szukaj miejsca (yr.no)', 'Plaats zoeken (yr.no)', 'Hae paikkaa (yr.no)'],
 'weather_search_button': ['Search', 'Søk', 'Søk', 'Leita', 'Suchen', 'Sök', 'Søg', 'Szukaj', 'Zoeken', 'Hae'],
 'weather_use_phone': ["Use the phone's position", 'Bruk telefonens posisjon', 'Bruk posisjonen til telefonen', 'Nota staðsetningu símans', 'Standort des Telefons verwenden', 'Använd telefonens position', 'Brug telefonens placering', 'Użyj lokalizacji telefonu', 'Locatie van de telefoon gebruiken', 'Käytä puhelimen sijaintia'],
 'weather_no_results': ['No places found', 'Fant ingen steder', 'Fann ingen stader', 'Engir staðir fundust', 'Keine Orte gefunden', 'Inga platser hittades', 'Ingen steder fundet', 'Nie znaleziono miejsc', 'Geen plaatsen gevonden', 'Paikkoja ei löytynyt'],
 'watch_units': ['Units', 'Enheter', 'Einingar', 'Einingar', 'Einheiten', 'Enheter', 'Enheder', 'Jednostki', 'Eenheden', 'Yksiköt'],
 'units_auto': ['Automatic (follows language)', 'Automatisk (følger språket)', 'Automatisk (følgjer språket)', 'Sjálfvirkt (fylgir tungumáli)', 'Automatisch (nach Sprache)', 'Automatiskt (följer språket)', 'Automatisk (følger sproget)', 'Automatycznie (wg języka)', 'Automatisch (volgt taal)', 'Automaattinen (kielen mukaan)'],
 'units_metric': ['Metric (°C, m/s, mm)', 'Metrisk (°C, m/s, mm)', 'Metrisk (°C, m/s, mm)', 'Metrakerfi (°C, m/s, mm)', 'Metrisch (°C, m/s, mm)', 'Metriskt (°C, m/s, mm)', 'Metrisk (°C, m/s, mm)', 'Metryczne (°C, m/s, mm)', 'Metrisch (°C, m/s, mm)', 'Metrinen (°C, m/s, mm)'],
 'units_uk': ['British (°C, mph, mm)', 'Britisk (°C, mph, mm)', 'Britisk (°C, mph, mm)', 'Breskt (°C, mph, mm)', 'Britisch (°C, mph, mm)', 'Brittiskt (°C, mph, mm)', 'Britisk (°C, mph, mm)', 'Brytyjskie (°C, mph, mm)', 'Brits (°C, mph, mm)', 'Brittiläinen (°C, mph, mm)'],
 'units_us': ['US (°F, mph, in)', 'Amerikansk (°F, mph, in)', 'Amerikansk (°F, mph, in)', 'Bandarískt (°F, mph, in)', 'US-amerikanisch (°F, mph, in)', 'Amerikanskt (°F, mph, in)', 'Amerikansk (°F, mph, in)', 'Amerykańskie (°F, mph, in)', 'Amerikaans (°F, mph, in)', 'Amerikkalainen (°F, mph, in)'],
}

# Same in every language.
FIXED = {
    'app_name': 'rorawatch',
    'wifi_ip': 'IP: %1$s',
    'lang_en': 'English (UK)', 'lang_en_US': 'English (US)', 'lang_nb': 'Norsk bokmål', 'lang_nn': 'Norsk nynorsk', 'lang_is': 'Íslenska', 'lang_de': 'Deutsch',
    'lang_sv': 'Svenska', 'lang_da': 'Dansk', 'lang_pl': 'Polski', 'lang_nl': 'Nederlands', 'lang_fi': 'Suomi',
}

PLURALS = {
    'status_found_networks': [
        {'one': 'Found %d network.', 'other': 'Found %d networks.'},
        {'one': 'Fant %d nettverk.', 'other': 'Fant %d nettverk.'},
        {'one': 'Fann %d nettverk.', 'other': 'Fann %d nettverk.'},
        {'one': '%d net fannst.', 'other': '%d net fundust.'},
        {'one': '%d Netzwerk gefunden.', 'other': '%d Netzwerke gefunden.'},
        {'one': 'Hittade %d nätverk.', 'other': 'Hittade %d nätverk.'},
        {'one': 'Fandt %d netværk.', 'other': 'Fandt %d netværk.'},
        {'one': 'Znaleziono %d sieć.', 'few': 'Znaleziono %d sieci.', 'many': 'Znaleziono %d sieci.', 'other': 'Znaleziono %d sieci.'},
        {'one': '%d netwerk gevonden.', 'other': '%d netwerken gevonden.'},
        {'one': 'Löytyi %d verkko.', 'other': 'Löytyi %d verkkoa.'},
    ],
}


US = {'find_watch': 'Find that watch, partner!', 'sync_now': 'Sync time now – boom!', 'status_time_ok': "Time's lookin' good! Off by %1$d s before sync.", 'no_networks': 'The watch found zip. Nada.', 'status_wifi_forgotten': 'That network is history.', 'weather_update': "Update the weather, y'all", 'section_weather': "Weather, y'all", 'status_weather_sent': 'Forecast for %1$s sent to the watch. Awesome!', 'diag_live': 'Live!', 'grant_permission': 'Gimme access', 'disconnect_watch': 'Dump this watch from the app', 'wifi_state_failed': 'epic fail (wrong password or out of range?)', 'status_saved': 'Saved. Nailed it!', 'save_and_connect': "Save and connect – let's roll"}
US['status_wifi_periodic'] = 'Wi-Fi checks in every few hours, like clockwork, baby.'
US['units_us'] = 'Freedom units (°F, mph, in)'


def with_us(row, key):
    return [row[0], US.get(key, row[0])] + row[1:]


def esc(s):
    s = escape(s).replace("'", "\\'").replace('"', '\\"')
    return '\\' + s if s[:1] in '@?' else s


def main():
    for i, lang in enumerate(LANGS):
        d = os.path.join(RES, 'values' if lang == 'en' else 'values-' + lang.replace('-', '-r'))
        os.makedirs(d, exist_ok=True)
        out = ['<?xml version="1.0" encoding="utf-8"?>',
               '<!-- SPDX-License-Identifier: AGPL-3.0-or-later -->',
               '<!-- Generated from one table so every language has the same keys. -->',
               '<resources>']
        if lang == 'en':
            for k, v in FIXED.items():
                out.append(f'    <string name="{k}" translatable="false">{esc(v)}</string>')
        for k in sorted(S):
            out.append(f'    <string name="{k}">{esc(with_us(S[k], k)[i])}</string>')
        for k, forms in PLURALS.items():
            out.append(f'    <plurals name="{k}">')
            for q, v in with_us(forms, k)[i].items():
                out.append(f'        <item quantity="{q}">{esc(v)}</item>')
            out.append('    </plurals>')
        out.append('</resources>')
        open(os.path.join(d, 'strings.xml'), 'w', encoding='utf-8').write('\n'.join(out) + '\n')

    os.makedirs(os.path.join(RES, 'xml'), exist_ok=True)
    loc = ['<?xml version="1.0" encoding="utf-8"?>',
           '<locale-config xmlns:android="http://schemas.android.com/apk/res/android">']
    # The default resources are British English.
    loc += [f'    <locale android:name="{"en-GB" if l == "en" else l}" />' for l in LANGS]
    loc.append('</locale-config>')
    open(os.path.join(RES, 'xml', 'locales_config.xml'), 'w').write('\n'.join(loc) + '\n')
    for k, v in S.items():
        assert len(v) == len(LANGS) - 1, k
    print('ok', len(S), 'strings x', len(LANGS))


main()
