# Versioni in vista

**Cos'è.** Molti servizi annunciano software e versione esatti: `SSH-2.0-OpenSSH_8.2p1`, `Server: nginx/1.18.0`, `X-Powered-By: PHP/7.4.3`.

**Perché conta.** Le vulnerabilità si pubblicano per versione. Con la versione esatta chi attacca salta i tentativi e prova subito l'exploit giusto. Nascondere la versione **non** sistema niente: una versione vecchia resta vulnerabile. Però toglie un indizio gratuito.

**Prova.** `faina-cli http 192.168.1.10` e guarda `Server` e `X-Powered-By`.

**Difenditi.**

1. **Prima aggiorna.** È questa la vera correzione.
2. Riduci i dettagli dove il software lo consente: `server_tokens off;` (nginx), `ServerTokens Prod` (Apache), `expose_php = Off` (PHP).
3. Alcuni banner (come quello di SSH) sono richiesti dal protocollo: tienili, e tieni aggiornato il software.

> *La faina dice:* "Nascondere la versione di un software vecchio è come nascondere la data su uno yogurt scaduto."
