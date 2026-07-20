# Central Dosing System - Peristaltic

[English](#english) | [Deutsch](#deutsch)

---

## English

Arduino Mega + RAMPS 1.6 + TMC2130 peristaltic pump controller.

### Features
- Controls 4 stepper-driven peristaltic pumps (P1–P4)
- Serial interface at 115200 baud (8N1)
- Commands: `PING`, `STATUS`, `DOSE`, `STOP`, `STOPALL`
- Real-time progress feedback (~1 update per second during dosing)
- Safety limits: max 50 ml per dose, 30 second timeout per pump
- All pumps can run in parallel
- Drivers disabled by default; enabled only during active dosing

### Hardware
- Arduino Mega 2560
- RAMPS 1.6 expansion board
- TMC2130 stepper drivers (4 active: X, Y, Z, E0)

### Build
Uses PlatformIO. Install PlatformIO, then:
```bash
pio run
pio run --target upload
```

### Usage

Send commands via Serial (115200 baud). All examples assume direct serial connection or a Python/host interface.

#### Connection test
```
> PING
< OK READY
```

#### Query pump status
```
> STATUS
< OK STATUS P1=IDLE P2=IDLE P3=IDLE P4=IDLE
```

#### Dose 5.0 ml from pump 1
```
> DOSE P1 5.0
< OK START P1 5.000
< P1 RUNNING 3.120 ml remaining
< P1 RUNNING 1.050 ml remaining
< DONE P1 5.000
```

#### Stop pump 2 immediately
```
> STOP P2
< OK STOP P2
```

#### Emergency stop all pumps
```
> STOPALL
< OK STOPALL
```

#### Error: pump already busy
```
> DOSE P1 5.0
< OK START P1 5.000
> DOSE P1 3.0
< ERR P1 BUSY
```

#### Error: dose exceeds limit
```
> DOSE P1 100.0
< ERR P1 LIMIT_EXCEEDED
```

### Protocol Details
See [docs/SERIAL_PROTOCOL.md](docs/SERIAL_PROTOCOL.md) for the complete command grammar, error codes, and safety behavior.

### Architecture Notes
- Pump indices are local per MCU (P1–P4). Global chemical-to-pump mapping is handled by the Python/host side.
- Pumps support parallel operation: multiple `DOSE` commands can run simultaneously on different pumps.
- A single pump rejects a second `DOSE` while busy.
- No deceleration ramps: stops are immediate hard stops.

---

## Deutsch

Arduino Mega + RAMPS 1.6 + TMC2130 Peristaltikpumpen-Steuerung.

### Funktionen
- Steuert 4 schrittmotorgesteuerte Peristaltikpumpen (P1–P4)
- Serielle Schnittstelle mit 115200 Baud (8N1)
- Befehle: `PING`, `STATUS`, `DOSE`, `STOP`, `STOPALL`
- Echtzeit-Fortschrittsanzeige (~1 Update pro Sekunde während der Dosierung)
- Sicherheitsgrenzen: max. 50 ml pro Dosierung, 30 Sekunden Timeout pro Pumpe
- Alle Pumpen können parallel laufen
- Treiber standardmäßig deaktiviert; nur während aktiver Dosierung aktiviert

### Hardware
- Arduino Mega 2560
- RAMPS 1.6 Erweiterungsplatine
- TMC2130 Schrittmotortreiber (4 aktiv: X, Y, Z, E0)

### Bauen
Verwendet PlatformIO. Installieren Sie PlatformIO, dann:
```bash
pio run
pio run --target upload
```

### Verwendung

Senden Sie Befehle über die serielle Schnittstelle (115200 Baud). Alle Beispiele nehmen eine direkte serielle Verbindung oder eine Python-/Host-Schnittstelle an.

#### Verbindungstest
```
> PING
< OK READY
```

#### Pumpenstatus abfragen
```
> STATUS
< OK STATUS P1=IDLE P2=IDLE P3=IDLE P4=IDLE
```

#### 5,0 ml von Pumpe 1 dosieren
```
> DOSE P1 5.0
< OK START P1 5.000
< P1 RUNNING 3.120 ml remaining
< P1 RUNNING 1.050 ml remaining
< DONE P1 5.000
```

#### Pumpe 2 sofort stoppen
```
> STOP P2
< OK STOP P2
```

#### Notfall-Stopp aller Pumpen
```
> STOPALL
< OK STOPALL
```

#### Fehler: Pumpe ist bereits aktiv
```
> DOSE P1 5.0
< OK START P1 5.000
> DOSE P1 3.0
< ERR P1 BUSY
```

#### Fehler: Dosiervolumen überschreitet Limit
```
> DOSE P1 100.0
< ERR P1 LIMIT_EXCEEDED
```

### Protokoll-Details
Siehe [docs/SERIAL_PROTOCOL.md](docs/SERIAL_PROTOCOL.md) für die vollständige Befehlsgrammatik, Fehlercodes und Sicherheitsverhalten.

### Architektur-Hinweise
- Pumpenindizes sind lokal pro MCU (P1–P4). Die globale Zuordnung Chemikalien→Pumpe wird auf Python-/Host-Seite festgelegt.
- Pumpen unterstützen parallele Betrieb: Mehrere `DOSE`-Befehle können gleichzeitig auf verschiedenen Pumpen laufen.
- Eine einzelne Pumpe lehnt einen zweiten `DOSE`-Befehl ab, während sie aktiv ist.
- Keine Beschleunigungsrampen: Stopps sind sofortige Hartenstopps.
