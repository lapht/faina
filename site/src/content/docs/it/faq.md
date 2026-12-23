---
title: Domande frequenti
description: Cosa può e non può fare Faina, differenza con nmap, privacy, uso legale e rischi.
---

## Cosa può fare Faina?

Trovare i dispositivi della tua rete (ICMP echo, TCP, mDNS, SSDP), controllare le porte
TCP più comuni con connessioni normali, riconoscere i servizi con firme proprie,
controllare intestazioni di sicurezza e redirect HTTP, versioni TLS e certificati. Ogni
risultato arriva con le prove, quanto è affidabile, perché conta e come si sistema. Ha
anche 13 lezioni con quiz, una cassetta degli attrezzi offline, 5 sfide offline e una
diagnostica dello stack di rete della console.

## Cosa non può fare?

- **Solo IPv4**: niente IPv6.
- **Niente scansione UDP, ARP o SYN.** Faina usa connessioni TCP normali (*connect
  scan*): le app normali sulla Switch non possono mandare pacchetti TCP grezzi. mDNS e
  SSDP sono singole richieste multicast, non una scansione UDP.
- **Al massimo 1024 indirizzi** per impostazione predefinita. Nell'app una rete più
  grande viene ristretta al /24 della console; `faina-cli` accetta `--max-hosts` fino a
  65536.
- **Nessun controllo di revoca dei certificati** (né OCSP né CRL): un certificato revocato
  non viene segnalato.
- **NFC e Bluetooth solo come diagnostica**: il contenuto dei tag NFC (NDEF) non viene
  letto e non c'è scansione Bluetooth, perché la console non offre all'homebrew un modo
  sicuro e documentato per farlo.
- Niente confronto con vulnerabilità note (CVE), niente exploit, niente prove di password.

Ciò che arriverà dopo è nella [roadmap](https://github.com/lapht/faina/issues/56).

## In cosa è diversa da nmap?

nmap è uno scanner professionale con molte tecniche (SYN, UDP, riconoscimento del sistema
operativo, script). Faina fa molto meno, di proposito: pochi controlli sicuri, a ritmo
lento, e una spiegazione per ogni risultato. Non usa i file dati di nmap né nulla di
derivato; le firme sono scritte partendo da RFC e documentazione dei protocolli. Per
andare oltre, nmap è il passo successivo.

## Faina raccoglie dati?

Niente telemetria, niente account. Faina contatta Internet solo quando glielo chiedi (per
esempio un controllo TLS su un sito pubblico). Tutto ciò che salva resta in
`sdmc:/switch/faina/` sulla tua scheda. Questo sito non ha tracker, cookie o font di
terze parti.

## È legale?

L'uso previsto è analizzare reti tue o che hai il permesso scritto di provare. Analizzare
reti altrui può essere illegale dove vivi, e fa rumore: i sistemi di rilevamento delle
intrusioni se ne accorgono. Faina non ha exploit, tentativi di password, flood o tecniche
per nascondersi. Non contiene software, chiavi o firmware di Nintendo e non vi rimanda.

## Quali sono i rischi?

- Usare homebrew può portare al ban della console dai servizi online di Nintendo. Nessun
  metodo è garantito sicuro.
- Una scansione genera traffico che altri dispositivi e i loro proprietari possono notare.
- I report delle scansioni salvati e i casi contengono gli indirizzi dei tuoi
  dispositivi: non pubblicarli. I casi sono file normali sulla scheda SD, non cifrati.
- Faina 0.1.0 è provata su una sola console (una Switch Lite con firmware 20.0.1 e
  Atmosphère 1.9.0); delle due correzioni della 0.1.1, quella per lo standby è
  verificata anche lì. I tipi di dispositivo sono ipotesi e possono essere sbagliati. La
  pre-release 0.2 ("La tua rete") è stata provata sulla stessa console, tranne il test
  del Wi-Fi ospiti, che non è verificato su hardware; le sue ultime correzioni sono
  provate su PC.

## È fatta da Nintendo?

No. Faina non è affiliata a Nintendo. "Nintendo Switch" indica solo su quale console gira.
