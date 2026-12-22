# Header di sicurezza HTTP

Header di risposta che chiedono al browser più prudenza. Costano poco e bloccano intere famiglie di attacchi.

| Header | Cosa fa |
|---|---|
| `Strict-Transport-Security` | Solo HTTPS per questo sito, per molto tempo (HSTS). |
| `Content-Security-Policy` | Da dove possono arrivare script, stili e frame. Limita il cross-site scripting. |
| `X-Content-Type-Options: nosniff` | Niente tentativi di indovinare il tipo dei file. |
| `frame-ancestors` (CSP) o `X-Frame-Options` | Chi può incorporare la pagina. Blocca il clickjacking. |
| `Referrer-Policy` | Quanto dell'indirizzo finisce agli altri siti. |

Contano anche i cookie: quelli di sessione vogliono `Secure` (solo HTTPS), `HttpOnly` (niente accesso dagli script) e `SameSite`.

**Prova.** `faina-cli http https://192.168.1.10` (aggiungi `--host nome` se il sito si aspetta un nome).

**Difenditi.** Un punto di partenza ragionevole per un sito semplice:

```
Strict-Transport-Security: max-age=31536000; includeSubDomains
Content-Security-Policy: default-src 'self'; frame-ancestors 'self'
X-Content-Type-Options: nosniff
Referrer-Policy: strict-origin-when-cross-origin
```

Prova il sito dopo ogni modifica: una CSP severa può rompere le pagine che caricano script da altrove.

> *La faina dice:* "Gli header sono gratis. La gestione di un incidente no."
