# Grobhandtaster

Ein großer Taster für eine Lichtinstallation. Menschen dürfen ihn drücken. Die meisten Drücke bleiben stumm. Ab und zu würfelt der ESP32 einen Treffer und startet dann eine Funktion in [QLC+](https://www.qlcplus.org/).

```
Taster ── GPIO ── ESP32 ── WLAN ── QLC+ am Showrechner ── DMX ── Licht
                         │
                         Würfel sitzt im ESP32.
                         Verpasst: gar nichts.
                         Treffer: eine hinterlegte Aktion.
```

Bluetooth bleibt unbenutzt. QLC+ hängt an einem Rechner im Netz und spricht WebSocket oder OSC. Der ESP32 ist nur ein weiteres Gerät in demselben WLAN.

## Teile

- ESP32-DevKit mit WLAN (klassisches ESP32-WROOM, kein reines Bluetooth-Modul)
- Grobhandtaster als **Taster**, also tastend, nicht rastend
- zwei Adern vom Schließer-Kontakt zum ESP32
- USB-Netzteil, 5 V, stabil genug fürs WLAN (ein müdes Handy-Ladegerät sackt oft ein)
- zwei LEDs und zwei Widerstände um 330 Ω, dazu ein kleiner aktiver Summer oder ein Piezo
- optional: Trefferlampe, 2N7000, 220-Ω- und 10-kΩ-Widerstand, eigenes Lampennetzteil

Der Kontakt im Taster ist potentialfrei. Er sieht keine Netzspannung. Die originale Signallampe vieler Industrietaster ist für 12 V oder 24 V gebaut und darf nicht an einen GPIO.

## Verdrahtung

| ESP32 | wohin |
| --- | --- |
| GPIO 27 | ein Pol des Schließers (NO) |
| GND | anderer Pol des Schließers |
| 3V3 | Power-LED über 330 Ω nach GND |
| GPIO 33 | Netz-LED über 330 Ω nach GND |
| GPIO 32 | Summer oder Piezo nach GND |
| GPIO 2 | Bord-LED, schon auf dem DevKit |
| GPIO 26 | nur wenn eine eigene Trefferlampe soll |
| GPIO 18, 19, 23, 5, 4, 25 | optional: W5500-LAN-Modul, siehe unten |
| USB oder 5 V | Versorgung |

GPIO 27 hat einen internen Pull-up. Liegt der Kontakt offen, liest der Pin HIGH. Drücken zieht ihn auf GND, der Pin liest LOW. Genau ein Druck zählt, auch wenn jemand den Taster festhält.

```
ESP32 DevKit                         Grobhandtaster
GPIO27  ---------------------------- Schließer, Pol A
GND     ---------------------------- Schließer, Pol B
```

Öffner statt Schließer ist in der Einrichtungsseite umschaltbar.

GPIO 0, 2, 12 und 15 entscheiden beim Boot mit. Den Taster nicht dorthin legen. GPIO 2 bleibt die Bord-LED; die ist auf dem DevKit schon Richtung GND verdrahtet und stört den Start nicht.

Lange Leitung, mehr als ein, zwei Meter: verdrilltes Paar nehmen und 100 nF zwischen GPIO 27 und GND löten. Die Firmware entprellt zusätzlich 40 ms.

### LAN mit W5500 (optional)

Ein W5500-Modul bringt den Taster per Kabel ins Show-Netz. Es hängt am SPI-Bus des ESP32:

| W5500 | ESP32 |
| --- | --- |
| 3V3 | 3V3, **nicht** 5 V, außer das Modul hat einen eigenen 5-V-Eingang mit Regler |
| GND | GND |
| SCLK | GPIO 18 |
| MISO | GPIO 19 |
| MOSI | GPIO 23 |
| SCS | GPIO 5 |
| RST | GPIO 4 |
| INT | GPIO 25 |

SPI-Leitungen kurz halten, unter 15 cm. GPIO 5 entscheidet beim Boot mit, CS liegt im Ruhezustand aber HIGH und stört nicht.

Die Adresse kommt per DHCP. Hat das Kabel eine Adresse, schaltet die Firmware das WLAN ab und spricht QLC+ über LAN an. Fehlt das Kabel oder der DHCP-Server, läuft alles wie ohne Modul: Show-WLAN, sonst Einrichtungs-WLAN „Grobhand“. Wird der Taster beim Start gehalten, bleibt das Einrichtungs-WLAN trotz LAN an, bis ein WLAN gespeichert wird. Ohne Modul meldet der serielle Monitor „W5500 nicht gefunden“, der Rest läuft weiter.

### Power, Netz, Klick

Die Power-LED zeigt die Versorgung, nicht die Software. Sie hängt am Pin **3V3**, in Reihe mit 330 Ω, Kathode an GND. Sobald das Netzteil da ist, leuchtet sie, auch während der ESP32 noch startet.

```
3V3    ── 330 Ω ── LED ── GND     an = Spannung da
GPIO33 ── 330 Ω ── LED ── GND     an = Show-Netz, zuckt = Verkehr, blinkt = verbindet, aus = Einrichtung
GPIO32 ── Summer ──────── GND     kurzer Klick bei jedem Druck
```

Die LED-Kathode ist der kürzere Pin, der flache Rand am Gehäuse. Ohne Widerstand zieht eine LED mehr Strom, als der Pin mag.

Die Netz-LED bleibt dunkel im Einrichtungs-WLAN „Grobhand“, blinkt beim Verbinden und leuchtet dauerhaft, wenn das Show-Netz über LAN oder WLAN steht. Schickt oder empfängt der Taster etwas (Seite, OSC, QLC+), geht sie kurz aus; bei Dauerverkehr flackert sie. Zusammen mit der Power-LED liest sich das so: nur Power heißt Strom da, aber noch kein Show-WLAN. Beide an heißt bereit.

Der Klick kommt bei jedem Druck, auch bei Stille und in der Sperre. Er klingt immer gleich, damit man merkt, dass der Taster angekommen ist, ohne zu verraten, ob das Licht gleich etwas tut. Voreingestellt ist ein aktiver Summer: der piept, sobald Spannung anliegt. Module mit den Pins VCC, GND und I/O bekommen I/O an GPIO 32, GND an GND und VCC an 3V3, sofern das Modul 3,3 V verträgt. Ein nackter Piezo ohne Elektronik braucht auf der Einrichtungsseite das Häkchen „Piezo ohne Elektronik“.

Wird ein 5-V-Summer an 3,3 V zu leise, schaltet ein kleiner NPN (zum Beispiel BC547) die 5 V vom USB-Pin: GPIO 32 über 1 kΩ an die Basis, Emitter an GND, Kollektor an den Summer, das andere Bein des Summers an 5 V. Gemeinsame Masse mit dem ESP32.

### Trefferlampe

Die Lampe bleibt dunkel, bis ein Treffer kommt, und leuchtet dann kurz. So verrät sie die Fehlversuche nicht.

```
GPIO26 ── 220 Ω ── Gate des 2N7000
GND    ─────────── Source
10 kΩ zwischen Gate und Source

Drain ── Lampen-Minus
Lampen-Plus ── eigenes Netzteil
Netzteil-Minus ── GND des ESP32
```

Der 2N7000 trägt kleine LEDs. Für eine richtig helle Lampe oder ein Relais ein Modul nehmen, das mit 3,3 V am Eingang sicher schaltet. Viele 5-V-Relaisplatinen tun das nicht. Gemeinsame Masse nicht vergessen, das Lampennetzteil aber nicht in den ESP32 einspeisen.

In der Einrichtungsseite „Lampe an GPIO 26 nur beim Treffer“ einschalten. Sonst bleibt der Pin ein Eingang.

## Firmware bauen

[PlatformIO](https://platformio.org/) und ein USB-Kabel. Im Projektordner:

```bash
python3 -m pip install platformio
pio run -e esp32dev -t upload
pio device monitor
```

Der serielle Monitor läuft mit 115200 Baud. `s` zeigt Zähler und IP, `t` löst einen Test aus, am Zufall vorbei.

Logik ohne Hardware prüfen:

```bash
make test
```

Bei einem ESP32-S3 in `platformio.ini` die Zeile `board` auf `esp32-s3-devkitc-1` setzen. Die Pins bleiben dieselben, sofern das Board sie herausführt.

## Erste Einrichtung

1. ESP32 mit Strom versorgen.
2. Mit dem Handy in das offene WLAN **Grobhand** gehen.
3. `http://192.168.4.1` öffnen. Oft erscheint die Seite von selbst.
4. Show-WLAN, QLC+-Adresse und Trefferchance speichern.
5. Neu starten. Der Taster meldet sich danach als `http://grobhand.local`, die IP steht im Monitor und auf der Seite.

Kommt das Show-WLAN beim Start 18 Sekunden lang nicht, fällt er wieder ins Einrichtungs-WLAN zurück. Hängt er später im laufenden Betrieb nur kurz weg, versucht er das Show-WLAN weiter, statt die Installation zu verlassen.

Einrichtungsmodus erzwingen: Strom anlegen und den Taster zweieinhalb Sekunden gedrückt halten. Danach blinkt die Bord-LED langsam.

Die Seite hat kein Passwort. Sie gehört ins Show-Netz, nicht ins offene Internet. Gast-WLANs mit Client-Isolation trennen den ESP32 vom QLC+-Rechner, auch wenn beide „Internet haben“. Ein eigener Router oder ein Hotspot ohne Isolation ist die langweilige, funktionierende Lösung.

## QLC+ per Web-API

Das ist der direkte Weg: ein Treffer startet eine Funktion, ohne Eingangsprofil.

QLC+ 4 und 5 sprechen dieselbe WebSocket-Nachricht. Die Weboberfläche ist standardmäßig aus. Start zum Beispiel:

```bash
qlcplus --web --operate
```

Unter Windows an die Verknüpfung von `qlcplus.exe` hinten `--web` anhängen. Der Port ist **9999**, TCP. Die Firewall muss den ESP32 durchlassen.

In QLC+ den Operate-Modus einschalten, sonst sieht die Bühne oft nicht das, was die Funktionen tun. `--operate` macht das beim Start.

Auf der Taster-Seite **Funktionen laden**. QLC+ schickt ID und Name, ein Tippen übernimmt die ID. Mehrere IDs, zum Beispiel `12, 15, 18`, werden bei Treffern abgewechselt, nie zweimal dieselbe direkt hintereinander.

| Modus | was rausgeht |
| --- | --- |
| Funktion starten | `QLC+API\|setFunctionStatus\|ID\|1` |
| Funktion starten und wieder stoppen | dasselbe, nach der Impulszeit mit `\|0` |
| Virtual-Console-Button | `ID\|255` und nach der Impulszeit `ID\|0` |

Eine Funktion, die schon läuft, startet QLC+ nicht noch einmal. Eine Szene mit eigener Dauer oder ein Chaser, der einmal durchläuft, ist deshalb der passende Treffer. Ein Endlos-Chaser will den Impuls-Modus, sonst bleibt er an.

Läuft QLC+ mit `--web-auth`, Benutzer und Passwort auf der Taster-Seite eintragen. Den Benutzer vorher in der Weboberfläche von QLC+ anlegen.

Vom Laptop, ohne ESP32, dieselbe Schnittstelle:

```bash
python3 tools/qlc_ws.py list 192.168.1.50
python3 tools/qlc_ws.py start 192.168.1.50 12
python3 tools/qlc_ws.py widget 192.168.1.50 4
```

`list` zeigt die Funktions-IDs. `start` lässt den Zufall aus und schaltet die Funktion wirklich an.

## QLC+ per OSC

OSC ist der Weg, wenn die Weboberfläche aus bleiben soll. Ein Treffer schickt den Float `1.0` auf einen Pfad, kurz danach `0.0`. QLC+ wertet genau so eine Folge als Tastendruck.

1. Unter Eingänge/Ausgänge ein Universum anlegen und als Eingang das OSC-Plugin wählen. Universum 1 hört auf UDP **7700**.
2. Eingangsprofil vom Typ OSC anlegen, den Assistenten starten.
3. Auf der Taster-Seite Modus OSC, Pfad `/grobhand/hit`, dann **Test, immer auslösen**.
4. Den gefundenen Kanal im Profil als Button speichern.
5. In der Virtual Console einen Button anlegen, die Lichtfunktion darauf legen und den externen Eingang auf diesen Kanal lernen.

```bash
python3 tools/qlc_ws.py osc 192.168.1.50 /grobhand/hit
```

Das schickt Druck und Loslassen direkt hintereinander und reicht zum Lernen im Assistenten.

Mehrere Aktionen per OSC: Aktions-IDs eintragen, dann hängt ein Treffer die ID an den Pfad. Pfad `/retro/aktion` mit Aktionen `1, 2, 3, 4` schickt `/retro/aktion/1` bis `/retro/aktion/4`, ausgewählt wie bei Funktionen und Widgets: zufällig, nie zweimal dieselbe direkt hintereinander. Ohne IDs geht alles an den Pfad selbst.

Bis zu 16 verschiedene Aktions-IDs sind möglich. Eine mehrfach eingetragene ID wird öfter gewählt: bei `12, 12, 15, 18` hat die 12 doppeltes Gewicht. Insgesamt gehen 32 Einträge, Wiederholungen mitgezählt. Die Seite speichert gleiche IDs hintereinander, also `12,12,15,18`. Weil dieselbe Aktion nie zweimal direkt hintereinander kommt, wirkt die Gewichtung schwächer als die reinen Zahlen: keine ID kommt öfter als jedes zweite Mal dran, und bei nur zwei verschiedenen IDs wechseln sie sich immer ab, egal wie gewichtet.

Nieten-Aktion: Eine einzelne ID, die bei jedem Druck ohne Treffer ausgelöst wird, in jedem Modus genauso wie eine Treffer-Aktion. Mit `/retro/aktion` und Nieten-Aktion `15` geht eine Niete also an `/retro/aktion/15`. Sie läuft nicht in die Zufallsauswahl ein. In der Sperrzeit nach einem Treffer und solange noch eine Aktion läuft, bleibt es still. Leer heißt: Stille wie bisher.

## Zufall

Voreinstellung: **5 %**, also im Schnitt etwa jeder zwanzigste Druck. Danach **30 Sekunden Sperre**. In der Sperre passiert wieder nichts, auch kein neuer Würfel, damit eine Gruppe den Treffer nicht sofort wiederholt.

Jeder Druck ist ein eigener Wurf. Es kann eine Reihe Stille geben. Wer das für die Installation zu lang findet, setzt „Spätestens nach N Fehlversuchen“. Bei 25 wird der 25. Fehlversuch in Folge zum Treffer, danach zählt die Serie von vorn. 0 lässt den Würfel in Ruhe.

Fehlversuche lassen das Licht aus. Der Klick am Taster kommt trotzdem, und er klingt wie bei einem Treffer. Die Bord-LED blinkt im Einrichtungsmodus und blitzt kurz bei einem Treffer. Beides lässt sich abschalten, wenn das Gehäuse Licht nach draußen lässt.

Die Zähler auf der Seite gelten seit dem letzten Start und stehen nicht im Flash.

## Wenn nichts passiert

| Beobachtung | naheliegende Ursache |
| --- | --- |
| Power-LED aus | keine Versorgung, oder die LED sitzt verpolt |
| Netz-LED blinkt | Show-WLAN wird gesucht |
| Netz-LED aus, Power an | Einrichtungsmodus, oder die Netz-LED ist in der Seite abgewählt |
| LAN-Kabel steckt, Seite zeigt WLAN | kein DHCP im LAN, oder SPI-Leitung vertauscht; serieller Monitor zeigt „W5500 nicht gefunden“ |
| Bord-LED blinkt langsam | noch im WLAN „Grobhand“, Show-Netz fehlt oder war beim Start nicht da |
| Druck ohne Klick | Häkchen „Klick bei jedem Druck“ aus, oder beim Piezo das Ton-Häkchen falsch |
| Seite zeigt „QLC+ nicht verbunden“ | QLC+ ohne `--web`, falsche IP, Firewall, oder Client-Isolation |
| Test geht, normale Drücke nie | Wahrscheinlichkeit 0, oder die Sperre ist noch an |
| Test geht, Licht bleibt aus | QLC+ nicht im Operate-Modus, Funktion ohne Fixture, oder die Funktion läuft schon |
| Taster reagiert gar nicht | Schließer/Öffner vertauscht, oder GPIO nicht 27 |
| Lampe an GPIO 26 glimmt im Leerlauf | „nur beim Treffer“ ist aus, oder der Gate-Widerstand nach GND fehlt |

Passwörter liegen im Klartext im internen Speicher des ESP32. Für eine Installation im eigenen Netz ist das in Ordnung. Das Gerät nicht mit ins Gäste-WLAN nehmen, dessen Schlüssel man geheim halten will.
