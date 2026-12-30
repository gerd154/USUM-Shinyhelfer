# Herkunft der Pokémon-Daten

Die meisten Ideen für den Shinyhelfer und den SH SD-Karten Manager stammen von bERNI. OpenAI Codex übernahm die technische Umsetzung beider Programme. bERNI leitete das Projekt und testete die Funktionen auf echter Hardware.

Prüfstand für **Shinyhelfer 0.7.2 und 0.7.3** und **SH SD-Karten Manager 0.8.0**. Die Analyse bezieht sich auf die mitgelieferten Tabellen und den Katalog. Sie unterscheidet die Herkunft der Angaben von der Arbeit, die sie für das Projekt aufbereitet und miteinander verknüpft.

## Fanprojekt und Rechte an Pokémon-Daten

USUM Shinyhelfer und SH SD-Karten Manager sind ein unabhängiges, kostenloses Fanprojekt von bERNI. Die Rechte an den zugrunde liegenden Pokémon-Spieldaten, Namen, Figuren und Marken verbleiben bei den jeweiligen Rechteinhabern, darunter The Pokémon Company, GAME FREAK inc., Nintendo und Creatures Inc. Die Projektlizenz gilt ausschließlich für die eigenen Projektteile. Das Fanprojekt ist kein offizielles Produkt dieser Unternehmen.

## Wie die Herkunft geprüft wurde

- Die sieben eingebundenen Pokémon-Tabellen des Plugins und der Manager-Katalog wurden mit den lokalen Projektständen verglichen.
- Die projektinternen Auswertungsskripte wurden mit den lokalen deutschen Fassungen von Ultrasonne und Ultramond 1.0 erneut ausgeführt. Die Prüfausgaben entstanden in einem separaten temporären Ordner. Das Repository enthält weder die Spielkopien noch die lokalen Analysewerkzeuge.
- Die vier Standort- und Wildlisten und die beiden Such- und Erwerbstabellen stimmten mit den Prüfausgaben überein. Für Ultrasonne wurden die Bezeichner der C-Tabellen an die Edition angepasst. Bei der Suchliste wurden die beiden Erzeugungsschritte nacheinander ausgeführt.
- Die 808 Namenseinträge wurden mit den deutschen Texten beider Editionen verglichen. Die acht Gruppen im Manager-Katalog wurden aus zwei Plugin-Ständen neu erzeugt und mit dem ausgelieferten JSON verglichen.
- Bei externen Quellen unterscheiden wir zwischen einem direkten Herkunftshinweis im Code, einem dokumentierten Abgleich und einer später festgestellten Übereinstimmung. Eine Übereinstimmung allein belegt keinen bestimmten Übernahmeweg.

## Shinyhelfer

| Datei | Herkunft der Angaben | Aufbereitung im Projekt |
| --- | --- | --- |
| [species.inc](../shinyhelfer/species.inc) | Die deutschen Namen entsprechen nach Normalisierung den Texten beider Spiele. Vergleich mit dem Textarchiv a/0/3/5, Eintrag 60. | 807 Arten und ein Eintrag für das Ei. Großschreibung, Umschrift von Umlauten und Akzenten sowie W und M für die beiden Nidoran-Symbole. Der ursprüngliche Erzeugungsschritt ist nicht dokumentiert. |
| [location_data.inc](../shinyhelfer/location_data.inc) und [location_data_sun.inc](../shinyhelfer/location_data_sun.inc) | Lokale Gebietsdaten, Kartenverknüpfungen, Ortsnamen, Begegnungen und SOS-Rufraten aus der jeweiligen Edition. | Das Skript inspect_location.py verknüpft Gebiete und Begegnungen, filtert ungenutzte Tabellen, vereinigt Tag und Nacht und trennt Erstbegegnungen von Helfer-Rufer-Paaren. Ultramond enthält 863, Ultrasonne 865 Begegnungszeilen. Beide Listen enthalten 380 Gebietszuordnungen. |
| [wild_targets.inc](../shinyhelfer/wild_targets.inc) und [wild_targets_sun.inc](../shinyhelfer/wild_targets_sun.inc) | Gefilterte Begegnungsdaten der jeweiligen Edition. Eine im Skript hinterlegte Liste mit 20 regulären Ultrapforten-Pokémon ergänzt den Pool. | Je 221 Art- und Formschlüssel vor den zusätzlichen Ausschlüssen im Plugin. Die Erstquelle der 20 manuell hinterlegten Schlüssel ist nicht einzeln belegt. |
| [search_data.inc](../shinyhelfer/search_data.inc) | Entwicklungstabellen, Formzuordnungen, Item- und Attackennamen aus Ultramond. Die Suchauswahl nutzt zusätzlich die Begegnungslisten und die ergänzten Erwerbswege. | inspect_search_hints.py und inspect_acquisition.py erzeugen 852 Suchschlüssel und 410 Entwicklungsbeziehungen. Das Projekt formuliert die Hinweise anhand der Spielwerte und ergänzt Sonderfälle wie Ninjatom. |
| [acquisition_data.inc](../shinyhelfer/acquisition_data.inc) | Begegnungsdaten beider Editionen, ergänzende Listen aus externen Quellen und manuell eingetragene Sonderfälle. | inspect_acquisition.py ordnet die Wege nach Art, Form, Methode, Ort und Edition. Es fasst gleiche Wege zusammen und leitet die Verfügbarkeit über Entwicklungsreihen ab. Die Tabelle enthält 1.136 Wege, 849 Indexeinträge und 410 Editionsangaben für Entwicklungsbeziehungen. |

### Technische Herkunft der Orts- und Entwicklungsdaten

Die lokale Auswertung verwendet die Gebiets- und Weltzuordnung aus a/0/7/7 und a/0/9/1, die Begegnungstabellen aus a/0/8/3 beziehungsweise a/0/8/2 sowie Artendaten aus a/0/1/7. Die Ortsnamen stammen aus a/0/3/5, Eintrag 72. Die Entwicklungsauswertung verwendet a/0/1/4 und die Einträge 40 und 118 aus a/0/3/5 für Items und Attacken.

Die frühere Dokumentation zu 0.4.18a nennt [pk3DS](https://github.com/kwsch/pk3DS/tree/master/pk3DS.Core/Structures/Gen7) als technische Referenz für Tabellenaufbau, Tag und Nacht sowie SOS-Plätze. Die Auswertung berücksichtigt dort dokumentierte ungenutzte Tabellen. [usum-onescreen](https://github.com/tylergraydev/usum-onescreen/blob/main/docs/RE4-map.md) diente als Referenz für die Gebietserkennung zur Laufzeit. Diese Hinweise beschreiben die technische Zuordnung. Die eigentlichen Begegnungsdaten wurden lokal gelesen.

### Ergänzende Erwerbswege und externe Quellen

Die ursprünglichen Skriptkommentare nennen Serebii als Quelle für die Liste nicht erhältlicher Arten sowie für Geschenke, Tausch und Insel-Scan. Die Angaben wurden in eigene Schlüssel und deutsche Hinweistexte übertragen. Die Liste der nicht erhältlichen Arten wurde mit der lokalen Verfügbarkeit abgeglichen und um Formausnahmen ergänzt. Der Projektstand 0.4.21 nennt zudem Bulbapedia und Thonky als Vergleichsquellen. Die Zuordnung zu jeder einzelnen Zeile ist dort nicht festgehalten.

| Datenbereich | Referenz und Art der Verwendung |
| --- | --- |
| Nicht direkt erhältliche Arten und Formen | [Serebii – Unobtainable Pokémon](https://www.serebii.net/ultrasunultramoon/unobtainable.shtml). Externe Ausgangsliste mit lokalen Abgleichen und projektspezifischen Formausnahmen. |
| Geschenke, sieben NPC-Tauschwege und 28 Insel-Scan-Einträge | [Geschenke](https://www.serebii.net/ultrasunultramoon/gift.shtml), [Tausch](https://www.serebii.net/ultrasunultramoon/ingametrade.shtml) und [Insel-Scan](https://www.serebii.net/ultrasunultramoon/islandscan.shtml) bei Serebii. Die Skripte nennen die Themen, die Links führen zu den jeweiligen Übersichten. |
| Historische Verteilungen und Wuffels mit Tempomacher | Im Skript ausdrücklich verlinkt sind [Serebii – Seriencode-Verteilungen](https://www.serebii.net/ultrasunultramoon/serialcode.shtml) und [Eventdex – Wuffels](https://www.serebii.net/events/dex/744.shtml). Die Projektliste enthält zehn historische Verteilungshinweise. |
| Ergänzende Bezugswege | [Bulbapedia – Geschenk-Pokémon](https://bulbapedia.bulbagarden.net/wiki/Gift_Pok%C3%A9mon) und [Thonky – Fundorte in USUM](https://www.thonky.com/pokemon-ultra-sun-ultra-moon/list-of-pokemon-locations) sind thematisch passende Referenzen. Die frühere Dokumentation nennt die beiden Websites, aber keine genauen Seiten für die damaligen Abgleiche. |

Von den 1.136 Erwerbswegen sind 478 als Wild- und 454 als SOS-Begegnungen gekennzeichnet. Die lokale Auswertung beider Editionen liefert zusammen 926 unterschiedliche Kombinationen aus Art oder Form, Rufer und Ort. Darin ist die manuell ergänzte Ultrapforten-Liste bereits enthalten. Sechs weitere SOS-Kombinationen stehen als ausdrückliche Ergänzungen im Skript. Sie betreffen Zobiris am Tenkarat-Hügel und im Canyon von Poni, Puppance, Knarksel und Golbit in der Haina-Wüste sowie Garstella im Mele-Mele-Meer. Für diese sechs Ergänzungen ist keine Einzelquelle festgehalten.

Weitere manuelle Angaben betreffen unter anderem Starter, Fossilien, Pokémon-Resort, Zucht, QR-Codes, Sonderfälle der Formen und editionsabhängige Ziele. Der Code enthält die jeweiligen Regeln. Die ursprünglichen Einzelnachweise dazu sind nur teilweise erhalten.

### Tabellen und Texte im C-Code

[counter.c](../shinyhelfer/counter.c) enthält die Auswahl und Reihenfolge der 44 Ultrapfortenziele, 18 Alola-Arten, 31 statischen Plätze mit Editionsvarianten, zehn Geschenk- und Starterziele sowie 98 Arten mit auswählbarem Geschlecht. Der Code weist diesen Zielen eigene Schlüssel zu und legt fest, welche Auswahl im jeweiligen Menü möglich ist. Die zugrunde liegenden Eigenschaften und Orte sind Spielinformationen. Für einzelne Listen, insbesondere die Auswahl der 98 Arten und die Kennzeichnung der Shiny-Sperren, ist keine vollständige ursprüngliche Quellenliste erhalten.

[menu.c](../shinyhelfer/menu.c) enthält separat formulierte Hinweise zu speziellen Entwicklungsorten, Geschenkbedingungen und Teamvoraussetzungen. Menütexte, Navigation, Filter, Zählregeln und Archivschlüssel sind projektspezifische Bestandteile. Diese Einordnung bezieht sich auf ihre Ausgestaltung, nicht auf die zugrunde liegenden Spielinhalte.

## SH SD-Karten Manager

Der [Katalog](../manager/catalog.json) wurde mit dem projektinternen Skript make_catalog.py für den früheren Archiv-Editor aus Shinyhelfer 0.5.9 erzeugt. Die erneute Erzeugung aus 0.5.9 und aus 0.7.2 ergibt für alle acht Gruppen denselben Inhalt wie im Manager 0.8.0. Der Katalog übernimmt damit die jeweilige Datenherkunft des Plugins.

| Gruppe | Ableitung |
| --- | --- |
| zones | Je 380 Ortsbezeichnungen aus den beiden Standorttabellen. Die Archivnummer entspricht dem Gebietsindex plus eins. |
| species | 808 Namen aus species.inc. |
| warp, alola, gender | Die 44 Ultrapfortenziele, 18 Alola-Arten und 98 Arten für die Geschlechtswahl aus counter.c. |
| static, gifts | 31 statische Plätze und zehn Geschenk- und Starterziele aus counter.c. Die beiden abweichenden statischen Ziele für Ultrasonne ergänzt archive.py. |
| wild | Sortierte Vereinigung der beiden Wildlisten. Das ergibt 230 verschiedene Art- und Formschlüssel. |

### Gesonderte Geschlechterlisten

[archive.py](../manager/archive.py) nennt [PokéAPI – pokemon_species.csv](https://github.com/PokeAPI/pokeapi/blob/master/data/v2/csv/pokemon_species.csv) als Quelle. Die Werte der Spalte gender_rate wurden für die Nationaldex-Nummern 1 bis 807 in drei Mengen überführt. Der Vergleich mit der abgerufenen CSV ergab für alle drei Gruppen vollständige Übereinstimmung.

| Gruppe | gender_rate | Anzahl |
| --- | ---: | ---: |
| GENDERLESS | −1 | 104 |
| MALE_ONLY | 0 | 19 |
| FEMALE_ONLY | 8 | 27 |

Die 98 Einträge in catalog.json unter gender betreffen dagegen die Zielauswahl nach sichtbaren Geschlechtsunterschieden. Beim Vergleich mit has_gender_differences in der PokéAPI-Datei ergeben sich dort 99 Arten. Der einzige zusätzliche Eintrag ist Evoli, Nr. 133. Dieser Abgleich belegt keine direkte Übernahme der Plugin-Liste. Die Entscheidung über die Auswahl bleibt im Plugin verankert.

PokéAPI nennt für sein Repository die [BSD-3-Clause-Lizenz](https://github.com/PokeAPI/pokeapi/blob/master/LICENSE.md). Die erforderlichen Hinweise und die Reichweite für die konkret verwendeten Daten sind gesondert zu prüfen.

## Grenzen des Nachweises

Die Herkunftsangaben beschreiben die Auswertung und die feststellbaren Quellen. Sie stellen keine Erlaubnis zur Weitergabe fremder Materialien dar. Die Quelldateien des Projekts enthalten keine vollständigen Spielkopien, persönlichen Spielstände, Original-Spielgrafiken oder Tonarchive. Bei älteren manuellen Einträgen und nicht dokumentierten Einzelquellen bleibt die Herkunft teilweise offen.
