# DNS split-horizon

**Cos'è.** Un **resolver** trasforma i nomi in indirizzi per i tuoi dispositivi. La rete te ne dà uno (di solito il router, che chiede a quello dell'operatore). Il DNS **split-horizon** vuol dire che lo stesso nome riceve risposte diverse a seconda di chi chiede: dentro la tua rete `nas.home.arpa` è `192.168.1.20`; da fuori non esiste, o punta altrove.

**Cosa confronta Faina.** Chiede gli stessi nomi al resolver della tua rete e, se ne scegli uno, a un secondo resolver, e confronta:

| Campo | Cosa ti dice |
|---|---|
| Codice di risposta | Trovato, nome inesistente (NXDOMAIN), rifiutato, errore del server |
| Indirizzi | Dove porta il nome |
| TTL | Per quanto tempo la risposta può restare in cache |

**Di solito le differenze vanno bene.** I grandi servizi rispondono con server diversi a seconda di dove chiedi (bilanciamento, geografia); i resolver che bloccano la pubblicità non rispondono, o rispondono `0.0.0.0`, per ciò che bloccano; le cache contano il TTL da momenti diversi.

**Cosa merita uno sguardo.**

1. **Un nome interno che risolve anche un resolver pubblico.** Nomi come `router.lan` o `nas.home` possono esistere nel DNS pubblico. Un dispositivo che chiede a un resolver pubblico (un'altra rete, una VPN) finisce sul server di qualcun altro. Usa `home.arpa` (RFC 8375): è riservato alle reti domestiche e non esiste mai pubblicamente.
2. **Un nome pubblico che punta a un indirizzo privato.** Normale in certe configurazioni, ma è anche il modo in cui il DNS rebinding permette a una pagina web di raggiungere i dispositivi della tua rete.
3. **Un resolver che risponde per nomi che non esistono.** Alcuni operatori restituiscono l'indirizzo di una pagina di ricerca invece di NXDOMAIN.

**Prova.** `dig @192.168.1.1 nas.home.arpa` e `dig @9.9.9.9 nas.home.arpa` mostrano i due orizzonti uno accanto all'altro.

**Privacy.** Il DNS in chiaro viaggia senza cifratura, e un resolver pubblico riceve ogni nome che gli chiedi. Faina non ne interroga mai uno di base, e te lo chiede ogni volta.

> *La faina dice:* "Stessa domanda, due risposte. Solo una viene da casa tua."
