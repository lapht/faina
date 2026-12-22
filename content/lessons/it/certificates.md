# Certificati

**Cos'è.** Un certificato TLS lega una chiave pubblica a dei nomi (come `stampante.home.arpa`). Lo firma un'autorità di certificazione (CA); il tuo dispositivo si fida di un elenco di CA.

Faina controlla:

- **Scadenza:** dopo `not after`, i client rifiutano la connessione.
- **Nome:** i *Subject Alternative Names* devono includere il nome o l'indirizzo che hai usato.
- **Catena:** i certificati devono portare a una CA fidata. Faina usa l'elenco di Mozilla (quello di Firefox, pubblicato dal progetto curl); l'app ne mostra la data in *Informazioni*.
- **Autofirmato, a casa o in pubblico.** Un certificato autofirmato garantisce per se stesso. Su un router, una stampante o un NAS con indirizzo privato è normale: nessuna CA pubblica può emettere un certificato per `192.168.x.x`. La connessione è comunque cifrata; manca la prova dell'identità la prima volta. Su un sito pubblico la stessa cosa è un problema vero, perché ogni visitatore vede un avviso e non può distinguere il sito da un impostore. Faina segnala i due casi in modo diverso.
- **Robustezza:** niente firme MD5/SHA-1, chiavi RSA da almeno 2048 bit.

**Il problema dell'orologio.** La scadenza dipende dalla data di oggi. Una console con l'orologio sbagliato direbbe che ogni certificato è scaduto (o valido). Se la data non è plausibile, Faina lo dice e **non** giudica la scadenza.

**Prova.** `faina-cli tls 192.168.1.10:443 --sni nome` (con `--ca-file bundle.pem` scegli di quali CA fidarti).

**Difenditi.** Automatizza il rinnovo (ACME/Let's Encrypt per i nomi pubblici). A casa, crea una piccola CA privata e installa il suo certificato radice sui dispositivi, invece di cliccare oltre gli avvisi.

> *La faina dice:* "Cliccare 'continua comunque' è un'abitudine. Chi attacca adora le abitudini."
