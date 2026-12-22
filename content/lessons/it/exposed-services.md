# Servizi esposti

**Cos'è.** Alcuni servizi vanno bene dentro una rete e sono pericolosi fuori, oppure sono pericolosi ovunque se manca l'autenticazione:

- **Desktop remoto** (RDP 3389, VNC 5900): il controllo completo di un computer.
- **Condivisione file** (SMB 445): i tuoi documenti.
- **Database** (MySQL 3306, PostgreSQL 5432, Redis 6379, MongoDB 27017, Memcached 11211): i tuoi dati, a volte senza password nelle vecchie configurazioni predefinite.
- **API Docker** (2375): il controllo di tutti i container, cioè in pratica root sull'host.

**Perché conta.** Sono i primi servizi che cercano gli attacchi automatici. Uno solo raggiungibile da Internet spesso basta per entrare.

**Prova.** `faina-cli scan 192.168.1.0/24 --ports 445,3306,3389,5900,6379,2375`

**Difenditi.**

- Lega i servizi a `localhost` o alla rete che ne ha davvero bisogno.
- Attiva l'autenticazione anche a casa.
- Sul router non inoltrare mai queste porte verso Internet; per raggiungere casa usa una VPN.

> *La faina dice:* "Un database aperto a tutti non è un database. È un omaggio."
