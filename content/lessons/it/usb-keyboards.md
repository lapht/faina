# Come funziona BadUSB e come fermarlo

**Che cos'è.** Un computer si fida completamente di una tastiera. Qualunque cosa una
tastiera scriva, il computer la tratta come se l'avessi scritta tu: può aprire un
terminale, lanciare un comando, cambiare un'impostazione. "BadUSB" è il nome di un
dispositivo che dice di essere una tastiera (o un altro tipo di dispositivo fidato) e
scrive cose che nessuno ha chiesto.

**Come un dispositivo dice cos'è.** Quando colleghi un dispositivo USB, il computer gli
chiede di descriversi (enumerazione). Il dispositivo risponde con dei descrittori: "sono
una tastiera (classe HID), questi sono i miei tasti". Il computer ci crede. In USB niente
prova che una piccola chiavetta sia davvero una chiavetta: il suo chip può rispondere
"tastiera" con la stessa facilità. Lo Studio USB di Faina fa proprio questo, alla luce del
sole: dice al computer di essere una tastiera e scrive uno script che puoi leggere prima.

**Cosa noteresti.**

- La velocità: il testo appare molto più in fretta e in modo più regolare di come
  scrive chiunque.
- Finestre che si aprono da sole, un terminale o la finestra Esegui per un attimo.
- Una nuova tastiera nel sistema: Windows installa una "Tastiera HID"; macOS può aprire
  Impostazione Tastiera per una tastiera che non conosce; su Linux la elenca `lsusb`.
- Bloc Maiusc o altre luci della tastiera che cambiano da sole.

**Prova.** Apri lo Studio USB, scegli l'esempio "La velocità tradisce uno script" e
simulalo: non serve il cavo. Il simulatore mostra ogni tasto, la sua riga e il suo tempo,
e cosa riceverebbe un computer con il layout scelto.

**Difenditi.**

1. **Blocca lo schermo quando ti allontani** (Windows: Win+L; macOS: Ctrl-Cmd-Q; Linux:
   Super+L nella maggior parte dei desktop). I tasti scritti sulla schermata di blocco
   arrivano solo al campo della password. *Non copre:* un computer lasciato sbloccato per
   un minuto.
2. **Non collegare dispositivi che non conosci**, comprese le chiavette "trovate" e i
   caricatori con le linee dati. *Non copre:* un dispositivo fidato che qualcuno ha
   manomesso.
3. **Usa un account standard, non amministratore**, per il lavoro di tutti i giorni. I
   comandi scritti hanno solo i tuoi diritti e le modifiche al sistema chiedono una
   password. *Non copre:* i tuoi file e tutto ciò che il tuo account può fare.
4. **Portatili Mac con Apple silicon: chiedi prima di collegare nuovi accessori.**
   Impostazioni di Sistema, Privacy e sicurezza, "Consenti la connessione degli
   accessori": "Chiedi per nuovi accessori". Un Mac bloccato va sbloccato prima di
   consentire un accessorio. *Non copre:* i Mac desktop, dove l'impostazione non c'è, e
   un dispositivo che consenti tu.
5. **Windows in un'organizzazione: criteri di installazione dei dispositivi.** I Criteri
   di gruppo (Sistema, Installazione dispositivi, Restrizioni installazione dispositivi)
   possono consentire solo i dispositivi elencati. *Non copre:* un dispositivo che copia
   gli identificativi di una tastiera consentita.
6. **Linux: USBGuard.** Blocca i dispositivi che non corrispondono a nessuna regola;
   `usbguard generate-policy` consente quelli collegati in quel momento. *Non copre:* un
   dispositivo che ne copia uno consentito; le regole vanno tenute aggiornate.

Nessuna di queste difese protegge un computer da una tastiera collegata da te con lo
schermo sbloccato. Per questo Faina simula prima, chiede prima di ogni esecuzione e si
ferma subito quando premi il tasto di stop.

**Fonti.** Apple, "Consentire la connessione di unità USB e altri accessori al Mac"
(support.apple.com/102282); Microsoft, "Manage device installation with Group Policy"
(learn.microsoft.com); Red Hat, "Using USBGuard" (RHEL Security Guide) e il manuale
usbguard-rules.conf(5); USB Implementers Forum, "Device Class Definition for HID 1.11".

> *La faina dice:* "Una tastiera non dice mai 'fidati'. Non ne ha bisogno."
