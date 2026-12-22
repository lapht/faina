# Versioni di TLS

**Cos'è.** TLS cifra HTTPS, la posta e molti altri protocolli. Ha diverse versioni:

| Versione | Stato |
|---|---|
| SSL 3.0 | Rotto (POODLE, 2014). Deprecato dalla RFC 7568. |
| TLS 1.0, 1.1 | Deprecati nel 2021 dalla RFC 8996. |
| TLS 1.2 | Va bene con cipher suite moderne. |
| TLS 1.3 | Attuale (RFC 8446): più veloce, meno opzioni deboli. |

**Come controlla Faina.** Le librerie TLS moderne si rifiutano proprio di parlare le versioni vecchie, quindi Faina costruisce a mano un **ClientHello** minimo, offrendo una versione alla volta, e legge la risposta del server: un ServerHello con quella versione vuol dire *accettata*; un alert o una connessione chiusa vuol dire *rifiutata*. Oltre alla prima risposta non si scambia nessun dato.

**Prova.** `faina-cli tls 192.168.1.10:443`

**Difenditi.** Consenti solo TLS 1.2 e 1.3. In nginx: `ssl_protocols TLSv1.2 TLSv1.3;`. I client vecchi che non sanno fare TLS 1.2 vanno aggiornati o isolati, non serve indebolire il server.

> *La faina dice:* "Se il tuo server parla ancora SSL 3.0, probabilmente manda anche fax."
