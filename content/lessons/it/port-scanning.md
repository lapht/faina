# Port scanning

**Cos'è.** Una porta TCP è una porta numerata di un dispositivo. Uno *scan con connessione* prova ad aprire una normale connessione TCP verso ogni porta, esattamente come farebbe un'applicazione:

- il dispositivo accetta: la porta è **aperta**, un programma è in ascolto;
- il dispositivo risponde con un reset (RST): la porta è **chiusa**, ma l'host esiste;
- non torna niente in tempo: la porta è **filtrata** (un firewall scarta i pacchetti) oppure l'host è spento.

Faina usa solo scan con connessione. Altre tecniche (gli scan SYN "half-open", per esempio) richiedono socket raw, che la Switch non concede alle applicazioni normali.

**Perché conta.** Ogni porta aperta è un programma con cui degli sconosciuti possono parlare. Meno porte aperte vuol dire meno cose da aggiornare e configurare.

**Prova.**

```
faina-cli scan 192.168.1.10                  # profilo rapido (porte comuni)
faina-cli scan 192.168.1.10 --ports 1-1024   # elenco tuo
```

Di default Faina va piano (poche connessioni alla volta). Uno scan fa rumore: i sistemi di rilevamento delle intrusioni se ne accorgono, e su reti non tue può essere illegale. Analizza solo ciò che è tuo o che sei autorizzato a testare.

**Difenditi.** Spegni i servizi che non usi. Con un firewall sull'host consenti le porte solo alle reti che ne hanno bisogno. Ripeti lo scan dopo ogni modifica.

> *La faina dice:* "Ogni porta aperta è una promessa di tenerla aggiornata. Fai meno promesse."
