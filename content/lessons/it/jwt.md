# JSON Web Token

**Cos'è.** Un JWT (RFC 7519) è fatto di tre parti Base64url unite da punti: `header.payload.firma`. Header e payload sono JSON semplice, **leggibile da chiunque**: sono codificati, non cifrati.

**Decodificare non è verificare.** `faina-cli tool jwt <token>` mostra il contenuto. **Non** dimostra che il token sia autentico: chiunque può scrivere un token con `"admin": true`. Lo dimostra solo la verifica della firma con la chiave giusta.

Cosa guardare:

- `"alg": "none"` o firma assente: non accettarlo mai.
- `HS256` e simili usano un **segreto condiviso**: ogni servizio che può verificare può anche falsificare.
- `exp` (scadenza) assente o lontanissima: un token rubato resta utile a lungo.
- Dati personali nel payload: viaggiano in chiaro dentro il token.

**Difenditi.** Verifica le firme con una libreria, fissa l'algoritmo atteso, tieni corta la scadenza e non mettere mai segreti nel payload.

> *La faina dice:* "Base64 non è un lucchetto. È un font un po' scomodo."
