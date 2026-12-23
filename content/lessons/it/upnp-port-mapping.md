# Inoltro delle porte con UPnP

**Cos'è.** Il router usa il **NAT**: i dispositivi di casa condividono un solo indirizzo pubblico, e il router lascia entrare solo ciò che risponde a una connessione aperta da loro. Un **inoltro di porta** (port mapping) è un'eccezione: "tutto quello che arriva sulla porta esterna 8080 mandalo a 192.168.1.20 porta 80". Con **UPnP IGD** qualsiasi programma su qualsiasi dispositivo della tua rete può chiedere al router un'eccezione del genere, di solito senza password e senza chiederti nulla.

**Cosa legge Faina.** Trova il router con SSDP, ne legge la descrizione e chiede l'elenco con `GetGenericPortMappingEntry`, un indice alla volta, finché il router dice che l'elenco è finito. Non aggiunge, non cambia e non cancella mai un inoltro.

| Cosa vedi | Cosa vuol dire |
|---|---|
| Un elenco, anche vuoto | Il router lascia leggere (e di solito cambiare) gli inoltri a qualsiasi dispositivo |
| Rifiutato | Il router non lascia a questo dispositivo leggere gli inoltri |
| Non supportato | Nessun servizio UPnP di inoltro, o nessun modo di elencarlo |

**Inoltrato non vuol dire raggiungibile.** Un inoltro dice cosa *farebbe* il router con il traffico su quella porta. Se qualcuno su Internet ci arriva davvero dipende anche da altro:

- il tuo operatore potrebbe metterti dietro un suo NAT (CGNAT), e allora al router non arriva niente;
- il dispositivo dietro l'inoltro potrebbe essere spento, o non avere più quell'indirizzo;
- un firewall sul router o sul dispositivo potrebbe bloccarlo comunque.

Faina vede il router dall'interno e non può fare prove da Internet. Per saperlo con certezza, prova dall'esterno (per esempio da un telefono con i dati mobili) una porta che è tua.

**Perché conta.** Giochi, console e videochiamate aprono inoltri per buoni motivi. Ma malware e dispositivi fatti male (telecamere, NAS) usano la stessa porta per farsi raggiungere da Internet, e gli inoltri restano finché scadono o il router si riavvia.

**Difenditi.**

1. Guarda l'elenco: per ogni voce, conosci il dispositivo e il programma?
2. Togli quello che non riconosci dalla pagina di amministrazione del router (Faina non modifica il router).
3. Se a casa nulla ne ha bisogno, disattiva l'inoltro UPnP sul router; inoltra a mano le poche porte che ti servono.
4. Non inoltrare mai desktop remoto, condivisione file o database: per raggiungere casa usa una VPN.

> *La faina dice:* "Una porta che i tuoi dispositivi si aprono da soli. Controlla chi ha le chiavi."
