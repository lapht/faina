# Redirect da HTTP a HTTPS

**Cos'è.** Un sito raggiungibile in `http://` semplice dovrebbe rispondere con un **redirect permanente** (stato 301 o 308) verso il suo indirizzo `https://`, così utenti e link finiscono sulla versione cifrata.

**Perché conta.** In HTTP semplice chiunque sul percorso può leggere e modificare le pagine, rubare i cookie di sessione o iniettare contenuti. Senza redirect, ogni vecchio segnalibro o indirizzo digitato continua a finire sulla versione insicura.

**Prova.** `faina-cli http 192.168.1.10` controlla la porta 80 e dice dove reindirizza.

**Difenditi.**

- Servi il sito in HTTPS (Let's Encrypt per i nomi pubblici; una tua CA a casa).
- Reindirizza tutto l'HTTP semplice verso HTTPS.
- Aggiungi **HSTS** sul lato HTTPS, così il browser smette proprio di provare HTTP (vedi la lezione `http-security-headers`).

> *La faina dice:* "Un redirect è una riga di configurazione. Perdere una sessione è un Wi-Fi del bar."
