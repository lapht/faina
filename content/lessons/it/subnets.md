# Sottoreti e CIDR

**Cos'è.** Un indirizzo IPv4 ha 32 bit. Un **prefisso** come `/24` dice quanti identificano la rete: `192.168.1.0/24` va da `192.168.1.0` a `192.168.1.255`, con 254 host utilizzabili (il primo indirizzo indica la rete, l'ultimo è il broadcast).

| Prefisso | Netmask | Indirizzi |
|---|---|---|
| /24 | 255.255.255.0 | 256 |
| /22 | 255.255.252.0 | 1024 |
| /16 | 255.255.0.0 | 65536 |

Gli **intervalli privati** (RFC 1918) sono per le reti locali e non vengono instradati su Internet: `10.0.0.0/8`, `172.16.0.0/12`, `192.168.0.0/16`. `100.64.0.0/10` appartiene ai provider (CGNAT): *non* è tuo anche se lo vedi sul router.

**Perché conta.** Sapere qual è il tuo intervallo ti dice cosa puoi analizzare. Di default Faina analizza la tua rete locale, rifiuta gli indirizzi pubblici se non confermi di essere autorizzato e limita la dimensione della rete.

**Prova.** `faina-cli tool subnet 192.168.1.77/26` oppure `faina-cli tool subnet 10.0.0.5 255.255.0.0`

> *La faina dice:* "Analizzare la tua sottorete è fare i compiti. Quella di altri è tutta un'altra storia."
