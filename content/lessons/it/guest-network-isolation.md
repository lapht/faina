# Isolamento della rete ospiti

**Cos'è.** Molti router offrono una **rete ospiti**: un secondo Wi-Fi per chi viene a trovarti e per i dispositivi di cui ti fidi meno (TV, prese, telecamere). Serve solo se è **isolata**: chi è collegato raggiunge Internet, ma non i tuoi computer, il NAS e la stampante della rete principale. I router lo fanno con sottoreti e regole di firewall separate, **VLAN**, o con l'**isolamento dei client**, che impedisce anche agli ospiti di vedersi tra loro.

**L'esperimento.** Faina non può stare su due reti insieme, quindi procede a passi:

1. Sulla rete principale scegli alcuni **punti di riferimento** che rispondono adesso: la pagina di amministrazione del router, un NAS, una stampante.
2. Sposti la console sulla rete ospiti dalle impostazioni di sistema.
3. Faina controlla che la rete sia cambiata davvero, poi prova gli stessi riferimenti.
4. Tornato sulla rete principale, controlla che i riferimenti siano ancora accesi.

**Leggere il risultato.**

| Risultato | Significato |
|---|---|
| Raggiungibile, quindi non isolata | Un riferimento ha risposto dalla rete ospiti, anche con un rifiuto: i pacchetti sono passati |
| Non raggiungibile in questa prova | Non ha risposto niente. L'isolamento è probabile per questi riferimenti, non dimostrato |
| Inconcludente | Qualcosa impedisce una conclusione: un riferimento che si è spento, o una rete che Faina non riesce a distinguere da quella principale |

**Cosa la prova non può mostrare.**

- Un dispositivo che non risponde potrebbe solo essere in standby: per questo Faina ti chiede di confermare dalla rete principale.
- Prova solo i riferimenti che hai scelto, via TCP. Altri dispositivi, altre porte, UDP, multicast (trasmissione, ricerca stampanti) e IPv6 non vengono provati.
- Non vede le regole che dipendono dalla direzione: che la rete principale raggiunga gli ospiti è un'altra domanda.
- Un esito positivo oggi non dice nulla su domani: aggiornamenti e reset del router cambiano le impostazioni.

**Difenditi.**

1. Attiva l'"isolamento dei client" o disattiva "consenti agli ospiti di vedersi e di accedere alla mia rete" per la rete ospiti.
2. Metti i dispositivi IoT sulla rete ospiti, non su quella principale.
3. Usa una password diversa per la rete ospiti e cambiala ogni tanto.

> *La faina dice:* "Buoni recinti fanno buoni vicini. Ho controllato il cancello."
