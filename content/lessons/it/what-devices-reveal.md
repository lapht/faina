# Cosa rivelano i tuoi dispositivi

**Cos'è.** Per farsi trovare senza configurazioni, i dispositivi si annunciano nella rete locale. Con **mDNS e DNS-SD** (Bonjour, RFC 6762 e RFC 6763) un dispositivo elenca i suoi servizi, poi per ognuno un *nome di istanza*, un host e una porta (record SRV) e qualche dettaglio `chiave=valore` (record TXT). Con **SSDP** (UPnP) indica una *descrizione* XML con nome, modello e numero di serie.

**Chi può vederlo.** Chiunque sia nella **stessa rete locale**: gli altri tuoi dispositivi, gli ospiti sul tuo Wi-Fi, una rete condivisa in albergo o in uno studentato. Questi annunci sono multicast sul collegamento locale: non vanno su Internet e il router non li inoltra. Su un Wi-Fi pubblico sono visibili quanto il nome del tuo dispositivo.

**Cosa ordina Faina.**

| Categoria | Esempi | Perché conta |
|---|---|---|
| Nomi personali | "iPhone di Anna", una nota della stampante "Studio di Anna" | Dice agli altri di chi è il dispositivo e chi abita lì |
| Identificativi unici | numeri di serie, UUID, indirizzi hardware | Permette di riconoscere un dispositivo, anche su un'altra rete |
| Modello e firmware | nomi di modello, versioni del software | Aiuta qualcuno a cercare problemi noti |
| Percorsi interni | indirizzi di pagine di amministrazione, percorsi | Mostra dove bussare |
| Servizi | `_ipp._tcp`, `_airplay._tcp` | Dice cosa sa fare il dispositivo |

**Quanto è sicuro Faina.** Ogni regola viene da un documento (le RFC, la Bonjour Printing Specification, la UPnP Device Architecture, note pubbliche dei produttori) e dice quanto spesso può sbagliare. Un nome come "TV camera dei bimbi" non è il nome di una persona; "di Anna" probabilmente sì. Quando Faina non è sicuro, lo dice.

**Difenditi.**

1. Rinomina i dispositivi con nomi neutri ("TV salotto", non "TV di Anna"): quasi tutti i telefoni, computer e TV lo permettono nelle impostazioni.
2. Spegni le funzioni di condivisione che non usi (ricevitore AirPlay, condivisione stampante, media server): meno servizi, meno annunci.
3. Sulle reti condivise usa una rete ospiti o l'isolamento dei client, così gli sconosciuti non vedono i tuoi dispositivi.
4. Faina salva questi valori nascosti nei casi e nelle esportazioni, a meno che tu scelga diversamente.

> *La faina dice:* "Il tuo frigo si presenta con nome e cognome. Io ascolto e basta."
