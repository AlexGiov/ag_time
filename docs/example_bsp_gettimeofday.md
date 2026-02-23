# Implementazione BSP di `_gettimeofday()` per Newlib

## Contesto

Quando si usa **Newlib** su un target embedded (bare-metal o RTOS), la catena di
chiamate per ottenere l'ora corrente è:

```
gettimeofday()          ← API POSIX (chiamata da ag_time_clock_gettime)
  └─ _gettimeofday_r()  ← wrapper re-entrant di Newlib
       └─ _gettimeofday()  ← syscall BSP — DA SCRIVERE
```

Newlib **dichiara** `_gettimeofday()` come simbolo esterno (weak o undefined)
ma **non fornisce un'implementazione** per target bare-metal.  È compito del
BSP (Board Support Package) fornirla, esattamente come `_write()`, `_read()`,
`_sbrk()` e le altre syscall.

---

## Dove mettere il file

Newlib **non prescrive** un nome o un percorso specifico per il file.  Il
linker ha bisogno solo del simbolo `_gettimeofday`.

Nella pratica, il file finisce in uno di questi posti:

| Toolchain / IDE               | File tipico                                               |
| ----------------------------- | --------------------------------------------------------- |
| STM32 CubeMX / CubeIDE        | `Core/Src/syscalls.c`                                     |
| NXP MCUXpresso                | `<project>/source/semihost_hardfault.c` o file di porting |
| Microchip / Atmel ASF         | `syscalls.c` nel BSP                                      |
| Progetto custom (CMake, Make) | `bsp/syscalls.c` o `port/syscalls.c`                      |

> **Best practice:** raggruppare tutte le syscall Newlib (`_write`, `_read`,
> `_sbrk`, `_gettimeofday`, ecc.) in un unico `syscalls.c` all'interno del
> BSP, oppure in un file dedicato `bsp_time.c` se si preferisce separare.

---

## Perché NON va nel wrapper `ag_time`

1. **Accoppiamento hardware** — `_gettimeofday()` deve leggere un RTC/RTCC
   hardware o un timer di sistema.  Il wrapper `ag_time` è portabile e non
   conosce i registri del microcontrollore.

2. **Conflitto di simboli** — Un progetto ha sempre un solo BSP ma potrebbe
   usare più librerie che chiamano `gettimeofday()`.  Se `ag_time` definisse
   il simbolo, entrerebbe in conflitto con il BSP esistente.

3. **Responsabilità miste** — Il BSP ha il compito di esporre le syscall;
   il wrapper di consumarle tramite le API POSIX (`gettimeofday` senza
   underscore).

---

## Esempio 1 — RTC hardware (secondi only)

Il caso più semplice: il BSP legge l'RTC e ritorna i secondi; `tv_usec` è
sempre 0 (nessuna risoluzione sub-secondo).

```c
/* bsp/syscalls.c  (o dove il BSP raccoglie le syscall Newlib) */

#include <sys/time.h>
#include <errno.h>

/* Funzione specifica dell'MCU — da implementare per il proprio hardware */
extern uint32_t rtc_read_unix_epoch(void);

int _gettimeofday(struct timeval *tv, void *tz)
{
    (void)tz;  /* timezone non usato su bare-metal */

    if (tv == NULL) {
        errno = EFAULT;
        return -1;
    }

    tv->tv_sec  = (time_t)rtc_read_unix_epoch();
    tv->tv_usec = 0;     /* nessun sub-secondo disponibile */

    return 0;
}
```

### Flusso risultante in `ag_time`:
```
ag_time_clock_gettime(&tp)
  → gettimeofday(&tv, NULL)          [AG_TIME_HAS_GETTIMEOFDAY = 1]
    → _gettimeofday_r(reent, &tv, NULL)  [Newlib]
      → _gettimeofday(&tv, NULL)     [BSP — codice sopra]
        → rtc_read_unix_epoch()      [driver HW]

tp.tv_sec  = 1740182400   (es. 2025-02-22T00:00:00Z)
tp.tv_nsec = 0            (tv_usec era 0 → 0 * 1000 = 0)
```

---

## Esempio 2 — RTC + timer hardware (risoluzione sub-secondo)

Se il microcontrollore ha un timer periodico (es. SysTick, TIM, o un RTC con
registro sub-secondi), si può fornire `tv_usec` diverso da zero.

```c
/* bsp/syscalls.c */

#include <sys/time.h>
#include <errno.h>

extern uint32_t rtc_read_unix_epoch(void);
extern uint32_t timer_get_subsecond_us(void);  /* 0 .. 999999 μs */

int _gettimeofday(struct timeval *tv, void *tz)
{
    (void)tz;

    if (tv == NULL) {
        errno = EFAULT;
        return -1;
    }

    /* Leggere prima i sub-secondi, poi i secondi, per minimizzare
     * la finestra di race tra i due registri.  Se il sub-secondo
     * wrappa durante la lettura, rileggere i secondi. */
    uint32_t usec = timer_get_subsecond_us();
    uint32_t sec  = rtc_read_unix_epoch();

    /* (Opzionale) rilevamento wrap-around: se usec è molto piccolo
     * ma sec non è ancora incrementato, rileggere.
     * In molti casi il SysTick interrupt gestisce già questa
     * sincronizzazione, rendendo il check superfluo. */

    tv->tv_sec  = (time_t)sec;
    tv->tv_usec = (suseconds_t)usec;

    return 0;
}
```

### Flusso risultante in `ag_time`:
```
ag_time_clock_gettime(&tp)
  → gettimeofday(&tv, NULL)
    → _gettimeofday(&tv, NULL)
      → rtc_read_unix_epoch()         → 1740182400
      → timer_get_subsecond_us()      → 123456  (123.456 ms)

tp.tv_sec  = 1740182400
tp.tv_nsec = 123456000   (tv_usec * 1000)
```

---

## Esempio 3 — FreeRTOS tick count (senza RTC)

Se non c'è un RTC hardware, si può usare il tick count di FreeRTOS a partire
da un epoch inizializzato via GPS o NTP.

```c
/* bsp/syscalls.c */

#include <sys/time.h>
#include <errno.h>
#include "FreeRTOS.h"
#include "task.h"

/* Epoca base impostata via GPS/NTP al boot o alla prima sincronizzazione.
 * Protetta da critical section se aggiornata runtime. */
static volatile time_t s_epoch_base   = 0;
static volatile TickType_t s_tick_base = 0;

void bsp_time_set_epoch(time_t unix_epoch)
{
    taskENTER_CRITICAL();
    s_epoch_base = unix_epoch;
    s_tick_base  = xTaskGetTickCount();
    taskEXIT_CRITICAL();
}

int _gettimeofday(struct timeval *tv, void *tz)
{
    (void)tz;

    if (tv == NULL) {
        errno = EFAULT;
        return -1;
    }

    taskENTER_CRITICAL();
    time_t     base  = s_epoch_base;
    TickType_t tbase = s_tick_base;
    taskEXIT_CRITICAL();

    TickType_t now   = xTaskGetTickCount();
    TickType_t delta = now - tbase;  /* overflow-safe se TickType_t è uint32_t */

    uint32_t delta_sec = delta / configTICK_RATE_HZ;
    uint32_t delta_ms  = (delta % configTICK_RATE_HZ) * 1000u / configTICK_RATE_HZ;

    tv->tv_sec  = base + (time_t)delta_sec;
    tv->tv_usec = (suseconds_t)(delta_ms * 1000u);  /* ms → μs */

    return 0;
}
```

> **Nota:** la risoluzione è limitata a `1 / configTICK_RATE_HZ`.  Con il
> tipico `configTICK_RATE_HZ = 1000` si ha risoluzione di 1 ms.

---

## Alternativa: usare `ag_time_set_hires_source()` al posto del BSP

Se per qualche motivo non si vuole (o non si può) modificare la syscall BSP,
è possibile iniettare la sorgente ad alta risoluzione direttamente nel wrapper
`ag_time`, bypassando `gettimeofday()`:

```c
#include "ag_time/ag_time.h"
#include "FreeRTOS.h"
#include "task.h"

static volatile time_t     s_epoch_base = 0;
static volatile TickType_t s_tick_base  = 0;

static int my_hires_source(ag_time_timespec_t *tp)
{
    TickType_t now   = xTaskGetTickCount();
    TickType_t delta = now - s_tick_base;

    uint32_t sec = delta / configTICK_RATE_HZ;
    uint32_t rem = delta % configTICK_RATE_HZ;

    tp->tv_sec  = s_epoch_base + (time_t)sec;
    tp->tv_nsec = rem * (1000000000u / configTICK_RATE_HZ);

    return 0;
}

void app_init(void)
{
    /* ... GPS/NTP sync ... */
    s_epoch_base = gps_get_unix_epoch();
    s_tick_base  = xTaskGetTickCount();

    ag_time_set_hires_source(my_hires_source);
}
```

In questo caso `ag_time_clock_gettime()` chiamerà `my_hires_source()` come
**Priorità 1**, senza mai passare per `gettimeofday()` o `clock_gettime()`.

---

## Riepilogo: livelli di responsabilità

```
┌─────────────────────────────────────────────────────┐
│  Applicazione                                       │
│    ag_time_clock_gettime(&tp)                        │
│    ag_time_to_ms(&tp)                               │
├─────────────────────────────────────────────────────┤
│  ag_time wrapper                                    │
│    chiama gettimeofday() o clock_gettime()          │
│    oppure la hires_source iniettata                 │
├─────────────────────────────────────────────────────┤
│  Newlib (libc)                                      │
│    gettimeofday() → _gettimeofday_r() → syscall    │
├─────────────────────────────────────────────────────┤
│  BSP / syscalls.c                                   │
│    _gettimeofday()  ← QUI il codice hardware       │
│    legge RTC, timer, tick RTOS, ecc.                │
├─────────────────────────────────────────────────────┤
│  Hardware                                           │
│    Registri RTC, SysTick, TIM, GPS PPS, ...         │
└─────────────────────────────────────────────────────┘
```

---

**Fine documento**
