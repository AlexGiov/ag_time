# Gestione del tempo in C
## ISO C (`<time.h>`), POSIX/XSI, estensioni BSD/GNU — recap strutturato

**Scopo:** chiarire *quali* API sono standard (ISO C), *quali* sono POSIX/XSI, e *quali* sono estensioni (BSD/GNU o vendor).  
**Contesto tipico:** embedded con Newlib, ma con confronti con Linux (glibc) e Windows (MSVC CRT).

---

## TL;DR (cheat sheet)

- **ISO C**: definisce i tipi (`time_t`, `struct tm`) e le funzioni base (`time`, `mktime`, `gmtime`, `localtime`, `strftime`, …). È la base **portabile**.
- **POSIX**: aggiunge soprattutto versioni re-entrant (`*_r`), gestione timezone (`tzset`) e altre API Unix-oriented.
- **XSI / Single UNIX**: aggiunge ulteriori API “Unix complete” come **`strptime()`** (parsing data/ora).
- **BSD/GNU extensions**: es. **`timegm()`** e **`timelocal()`** (non POSIX).
- **Windows**: non è POSIX; per `timegm()` l’equivalente pratico è **`_mkgmtime()`**.

---

# 1) Standard: cosa sono e cosa coprono

## 1.1 ISO C (spesso detto “ANSI C” per C89/C90)
**Nome ufficiale:** ISO/IEC 9899 (C).  
**Cosa definisce:** linguaggio C + libreria standard (header come `stdio.h`, `stdlib.h`, `time.h`, …).  
**Obiettivo:** portabilità cross‑platform (embedded, Linux, Windows, ecc.).

Versioni rilevanti:
- **C89/C90** (storicamente “ANSI C”)
- **C99**, **C11**, **C17**, **C23**

### Riferimento normativo per il tempo
Nelle edizioni C99/C11/C17, la libreria tempo è in:
- **§7 “Library”**
- **§7.27 “Date and time utilities”**
- Header: **`<time.h>`**

> Nota: la numerazione dei paragrafi può cambiare tra edizioni (e.g., C90 vs C11), ma i nomi delle funzioni e i contratti principali rimangono coerenti.

---

## 1.2 POSIX (IEEE 1003.1)
**Cosa definisce:** API di sistema e di libreria per sistemi Unix-like (processi, file, segnali, thread, tempo, ecc.).  
**Relazione con ISO C:** POSIX parte da ISO C e aggiunge specifiche e API orientate ai sistemi operativi.

---

## 1.3 XSI / Single UNIX Specification (SUS)
**Cosa definisce:** un superset (opzionale/esteso) di POSIX usato per compatibilità “UNIX completa”.  
**Esempio tipico:** `strptime()` è specificata come interfaccia XSI.

---

## 1.4 Estensioni BSD / GNU / vendor
**Cosa sono:** API “di fatto” disponibili in alcune libc, ma **non** standard ISO C e spesso **non** POSIX.
- **BSD/GNU**: es. `timegm()`, `timelocal()`
- **Microsoft**: es. `_mkgmtime()`

---

# 2) Tipi e strutture principali

## 2.1 `time_t`
- Tipo aritmetico usato per rappresentare un istante di “calendar time”.
- **ISO C non impone**:
  - che sia basato su epoch UNIX (1970‑01‑01)
  - che sia in secondi
  - la dimensione o il segno
- Nella pratica, su molte piattaforme è “secondi dall’epoch UNIX”, ma **non è un requisito ISO**.

## 2.2 `struct tm`
Struttura “broken‑down time” (calendario) usata da `gmtime`, `localtime`, `mktime`, ecc.

Campi tipici (nomenclatura ISO/POSIX):
- `tm_sec` (0–60, per leap second)
- `tm_min` (0–59)
- `tm_hour` (0–23)
- `tm_mday` (1–31)
- `tm_mon` (0–11, mesi da gennaio)
- `tm_year` (anni dal 1900)
- `tm_wday` (0–6, giorni da domenica)
- `tm_yday` (0–365, giorni da 1 gennaio)
- `tm_isdst` (flag DST: >0 in DST, 0 non DST, <0 “info non disponibile”)

---

# 3) ISO C `<time.h>`: cosa è garantito

## 3.1 Funzioni ISO C (presenti “ovunque” se la libc è conforme)
Queste funzioni sono in ISO C fin da C89/C90 e restano in C99/C11/C17/C23.

### Manipolazione del tempo
| Funzione | Descrizione sintetica |
|---|---|
| `time()` | ottiene il “calendar time” corrente (`time_t`) |
| `difftime()` | differenza tra due `time_t` (double) |
| `mktime()` | converte `struct tm` (interpretato come **locale**) in `time_t` |
| `clock()` | tempo CPU (non calendario) in `clock_t` |

### Conversione e formattazione
| Funzione | Descrizione sintetica |
|---|---|
| `gmtime()` | `time_t` → `struct tm` in **UTC** (storage statico) |
| `localtime()` | `time_t` → `struct tm` in **locale** (storage statico) |
| `asctime()` | `struct tm` → stringa (storage statico) |
| `ctime()` | `time_t` → stringa (storage statico) |
| `strftime()` | formattazione `struct tm` in stringa bufferizzata |

### Note importanti ISO C
- `gmtime()`/`localtime()`/`asctime()`/`ctime()` usano **storage statico** → non thread‑safe in generale.
- ISO C **non standardizza** timezone database, regole DST, né variabili come `tzname`.

---

# 4) POSIX/XSI: aggiunte tipiche su sistemi Unix-like

## 4.1 POSIX “base”: versioni re-entrant
| Funzione | Cosa fa |
|---|---|
| `gmtime_r()` | come `gmtime()` ma scrive su `struct tm` fornita dal chiamante |
| `localtime_r()` | come `localtime()` ma re-entrant |
| `asctime_r()` | come `asctime()` ma su buffer del chiamante |
| `ctime_r()` | come `ctime()` ma su buffer del chiamante |

**Vantaggio:** evitano storage statico, quindi sono più adatte a ambienti multi‑thread/RTOS.

## 4.2 POSIX: timezone
| Funzione | Cosa fa |
|---|---|
| `tzset()` | inizializza/aggiorna le info di timezone secondo le convenzioni POSIX (es. variabile `TZ`) |

> In embedded, spesso `tzset()` è assente o implementata in modo minimo (stub).

## 4.3 XSI (Single UNIX): parsing
| Funzione | Cosa fa |
|---|---|
| `strptime()` | parsing di stringa data/ora → `struct tm` (pattern stile `strftime`) |

---

# 5) BSD/GNU extensions (NON POSIX): `timegm`, `timelocal`

| Funzione | Status | Significato |
|---|---|---|
| `timegm()` | BSD/GNU extension | come `mktime()` ma interpreta `struct tm` come **UTC** |
| `timelocal()` | BSD extension | alias/sinonimo di `mktime()` (locale) in alcune libc |

**Punto chiave:** anche se molto diffuse su Linux/BSD, **non sono POSIX** e non sono ISO C.

---

# 6) Windows (MSVC CRT): differenze tipiche
Windows non è POSIX; alcune API “equivalenti” hanno nomi diversi.

| Esigenza | ISO/POSIX tipico | MSVC CRT tipico |
|---|---|---|
| `struct tm` UTC → epoch | `timegm()` (BSD/GNU) | `_mkgmtime()` / varianti `*_32`/`*_64` |
| parsing stile `strptime` | `strptime()` (XSI) | non standard; spesso si implementa a mano o si usa libreria terza |

---

# 7) Newlib in embedded: come leggere correttamente “ANSI C”
Newlib è comunemente descritta come “C library per embedded” con base ISO C.
In pratica:

- **ISO C (`<time.h>`)**: normalmente disponibile (almeno le API base).
- **POSIX/XSI/estensioni**: possono esserci *parzialmente* oppure essere disabilitate da configurazione/build/porting.
- Alcune toolchain possono includere patch o configurazioni che “espongono” più funzioni, ma non è sempre garantito.

### Nota pratica (molto importante)
La disponibilità reale dipende da:
- configurazione della toolchain
- macro / standard mode (es. modalità “strict”)
- supporto OS/hardware (RTC, filesystem, env var, ecc.)
- implementazione di glue/OS layer (es. `libgloss`, syscall stubs)

---

# 8) Tabelle riassuntive richieste

## 8.1 Standard: tabella riassuntiva
| Famiglia | Standard | Porta cosa in più rispetto a ISO C? | Target |
|---|---|---|---|
| Base | ISO C (ISO/IEC 9899) | API portabili della libc | Tutte le piattaforme |
| Estensione OS | POSIX (IEEE 1003.1) | API Unix-like, re-entrant, timezone | Unix-like / RTOS con porting |
| Estensione UNIX | XSI / SUS | API “UNIX completa”, es. `strptime` | UNIX certificati / glibc |
| Estensioni | BSD/GNU | API non standard (es. `timegm`) | Linux/BSD |
| Vendor | MSVC CRT | API Microsoft (es. `_mkgmtime`) | Windows |

## 8.2 Funzioni e “standard di appartenenza”
### ISO C (C89+)
| Funzione | Standard |
|---|---|
| `time`, `difftime`, `mktime`, `gmtime`, `localtime`, `asctime`, `ctime`, `strftime`, `clock` | ISO C (C89/C90 e successive) |

### POSIX
| Funzione | Standard |
|---|---|
| `gmtime_r`, `localtime_r`, `asctime_r`, `ctime_r`, `tzset` | POSIX |

### XSI (Single UNIX)
| Funzione | Standard |
|---|---|
| `strptime` | POSIX XSI / SUS |

### BSD/GNU / vendor
| Funzione | Standard |
|---|---|
| `timegm`, `timelocal` | BSD/GNU (non POSIX) |
| `_mkgmtime` (+ varianti) | Microsoft (Windows CRT) |

---

# 9) Suggerimenti pratici (portabilità)
Se vuoi massima portabilità (Newlib + Linux + Windows):
1. Usa ISO C per le funzioni base.
2. Tratta `*_r`, `tzset`, `strptime`, `timegm` come **optional** (feature‑detect).
3. Per UTC ↔ epoch, se serve comportamento identico ovunque, valuta una conversione deterministica tua (indipendente da timezone/DST).

---

# 10) Riferimenti (link utili)
> Nota: questi link sono “punti di partenza” ufficiali o molto comuni per verificare i dettagli su una piattaforma specifica.

- ISO C (norma): ISO/IEC 9899 (consultabile tramite canali ufficiali ISO o draft pubblici dove consentito)
- POSIX / Single UNIX: Open Group Base Specifications (Issue 7 / 2018)
- Newlib: https://sourceware.org/newlib/
- Linux man-pages: https://man7.org/linux/man-pages/

---

**Fine documento**
