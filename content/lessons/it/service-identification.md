# Riconoscimento dei servizi

**Cos'è.** Una porta aperta dice che *qualcosa* è in ascolto, non *cosa*. La 22 di solito è SSH, ma niente vieta a un web server di usarla. Per scoprirlo, Faina parla con il servizio nei modi più innocui che conosce:

1. **Banner:** si collega e aspetta. Molti protocolli (SSH, FTP, SMTP, POP3, IMAP, VNC) si presentano per primi.
2. **HTTP:** se non arriva niente, invia un semplice `GET /` e legge gli header della risposta.
3. **TLS:** invia un ClientHello e controlla se risponde un server TLS.

La risposta viene confrontata con *firme* scritte per Faina partendo da RFC e documentazione (`data/signatures/`). Ogni risultato mostra la **prova** (la riga che ha fatto match) e una **confidenza**:

- *alta:* ha fatto match una firma precisa, come `SSH-2.0-OpenSSH_9.6`;
- *media:* il protocollo è chiaro, il prodotto no;
- *bassa:* il servizio è suggerito solo dal numero di porta.

**Perché conta.** Sapere cosa gira, e in che versione, ti dice cosa aggiornare. Dice la stessa cosa a chi attacca: per questo anche i banner meritano attenzione.

**Prova.** `faina-cli scan 192.168.1.10 --ports 22,80,443`

**Difenditi.** Tieni un inventario di cosa gira sui tuoi dispositivi. I servizi sconosciuti sono la prima cosa da indagare.

> *La faina dice:* "Il numero di porta è un indizio. Il banner è una confessione."
