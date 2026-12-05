<!--
SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
SPDX-License-Identifier: GPL-3.0-or-later
-->

# mallu auf OpenRTX (Baofeng DM-1701)

Ziel: die Funktionen der mallu Firmware (Quansheng UV-K5) auf den DM-1701 bringen, aufgebaut auf OpenRTX
(GPL-3.0, Branch `mallu`). Der DM-1701 hat einen STM32F405 (1 MB Flash, 192 KB RAM) – Platz ist kein Thema.

## Was OpenRTX schon kann (und wir nutzen)

| mallu (K5) | OpenRTX (DM-1701) |
|---|---|
| SMS in K5-FSK, 49 Zeichen, Bestätigung | **M17-SMS** (Packet-Modus, bis 821 Zeichen), Posteingang `core/messages.c`, Oberfläche `ui_messages.c` |
| Internet-Antwort in bis zu 20 Teilen | eine einzige M17-SMS |
| 200 Kanäle, Name 10 Zeichen | Codeplug-Kanäle, Name 32 Zeichen, Modus je Kanal (FM/DMR/M17) |
| Sprache FM | FM und M17 (Codec2) |

## Plan

1. **Baustein `core/mallu.c`** (gerätunabhängig, mit Unit-Test) – *fertig, Test läuft (Visual Studio)*
   - Kanaltyp aus dem Namensanfang: `GW DB0ABC`, `PKT`, `APRS`, `RPT`, `SX` (wie auf dem K5)
   - nächsten Kanal eines Typs finden (für die Gateway-Suche)
   - Internet-Dienste (gleiche Kürzel wie `k5gate.py`: `WX`, `NEWS`, `WIKI` …) und Anfrage-Text
   - Gateway-Suche: erster GW-Kanal, ohne Antwort nach 90 s der nächste, bis keiner übrig ist
2. **Internet-Menü** in der Oberfläche (`ui/default/ui_internet.c`) – *fertig, nicht auf dem Gerät getestet*: Dienst wählen, Text eingeben, Anfrage als M17-SMS an das
   Gateway, Warten mit Anzeige („AN DB0ABC“, Sekunden), Antwort im Posteingang öffnen; vorübergehend auf den
   GW-Kanal und danach zurück.
3. **Gateway-Gegenstelle:** Programm am PC/Raspberry Pi, das M17-SMS annimmt und mit den Diensten von `k5gate.py`
   beantwortet. Möglich über ein zweites OpenRTX-Gerät am PC (USB-Verbindung fehlt noch in OpenRTX) oder über
   ein Funkgerät mit Soundkarte und einem M17-Software-Modem.
4. **Packet auf dem PKT-Kanal**, APRS-Anzeige, Digipeater – später, je nach dem, was M17 dafür bietet.

## Bedienung (DM-1701)

Menü → **Internet** → Dienst wählen → Text eingeben (Zifferntasten wie bei Nachrichten, Pfeile löschen) → ENTER.
Das Funkgerät geht auf den ersten M17-Kanal mit dem Namen `GW <Rufzeichen>`, schickt die Anfrage als M17-SMS an
dieses Rufzeichen und wartet bis zu 90 s. Ohne Antwort kommt der nächste GW-Kanal dran. Gibt es keinen GW-Kanal,
geht die Anfrage an das M17-Ziel (Destination) des aktuellen Kanals. Die Antwort öffnet sich als Nachricht, das
Funkgerät ist dann wieder auf dem eigenen Kanal. ESC bricht ab.

## Bauen

OpenRTX baut für ARM mit der Miosix-Toolchain (`arm-miosix-eabi-gcc`), offiziell unter Linux (oder im
Devcontainer). Gebaut wird mit GitHub Actions im Fork `moritxius-matsuda/OpenRTX` (Branch `mallu`): jeder Push baut alle Geräte, die DM-1701-Firmware liegt im Artefakt `openrtx-dm1701`. Der Baustein `mallu.c` lässt sich mit jedem
C-Compiler testen (`tests/unit/mallu.cpp`, unter Windows auch mit Visual Studio).

## Stand

Nichts davon ist auf einem echten DM-1701 getestet.
