# Protocolli in chiaro: Telnet e FTP

**Cos'è.** Telnet (1969) e FTP (1971) sono nati per reti in cui tutti si fidavano di tutti. Trasmettono comandi, dati **e password** esattamente come li hai scritti. Chiunque veda il traffico (sullo stesso Wi-Fi, su un router compromesso, su uno switch condiviso) può leggerli.

**Perché conta.** Molti dispositivi economici (router vecchi, telecamere, schede IoT) escono ancora con Telnet attivo e credenziali predefinite. Il malware automatico cerca proprio questo su Internet.

**Come lo vede Faina.** Un server Telnet apre la conversazione con la negoziazione delle opzioni: i byte `FF FD` (IAC DO) o `FF FB` (IAC WILL), definiti nella RFC 854. Un server FTP saluta con `220`.

**Difenditi.**

- Sostituisci Telnet con **SSH**, e FTP con **SFTP** o FTPS.
- Se un dispositivo sa fare solo Telnet, isolalo in un segmento di rete suo e cambia la password predefinita.
- Guarda nella pagina di amministrazione del dispositivo: spesso c'è un interruttore "Telnet" o "debug".

> *La faina dice:* "Il testo in chiaro è una cartolina. All'ufficio postale le cartoline le leggono tutti."
