# Scoprire i dispositivi della rete locale

**Cos'è.** Faina trova i dispositivi in quattro modi, tutti disponibili a una normale applicazione:

- **ICMP echo (ping):** "ci sei?". Alcuni dispositivi per scelta non rispondono.
- **Sonde TCP:** un tentativo di connessione verso qualche porta comune. Anche un *rifiuto* dimostra che il dispositivo esiste.
- **mDNS (Bonjour, RFC 6762):** i dispositivi annunciano nomi e servizi, come stampanti (`_ipp._tcp`) o altoparlanti. Faina chiede una volta e ascolta.
- **SSDP (UPnP):** i dispositivi rispondono a un `M-SEARCH` con il loro tipo e il software.

**Perché conta.** Non puoi proteggere quello che non sai di avere. Una rete di casa contiene spesso più dispositivi di quanti il proprietario ricordi: TV, prese, telecamere, console.

**Prova.** `faina-cli discover` (la tua rete locale) oppure `faina-cli discover 192.168.1.0/24`.

**Difenditi.**

- Conosci i tuoi dispositivi e dagli nomi che non rivelino chi sei.
- Disattiva sul router l'**apertura automatica delle porte UPnP**, se non ti serve: permette ai dispositivi di aprire buchi nel firewall senza chiedere.
- Metti i dispositivi IoT su una rete ospiti o separata.

> *La faina dice:* "Il tuo frigo è in rete. E ha opinioni sul tuo firewall."
