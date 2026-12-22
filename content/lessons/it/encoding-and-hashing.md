# Codifica, hash, cifratura

Tre cose diverse che vengono confuse di continuo.

- La **codifica** (Base64, hex, URL encoding) cambia la *rappresentazione* dei dati perché viaggino bene nei canali di testo. È del tutto reversibile e **non serve una chiave**. Non protegge niente.
- L'**hash** (SHA-256, SHA-512) trasforma qualsiasi input in un'impronta di dimensione fissa. È **a senso unico**: non si torna all'input, e una minima modifica dà un hash completamente diverso. Serve a verificare l'integrità. MD5 e SHA-1 sono rotti per usi di sicurezza (si possono produrre collisioni).
- La **cifratura** (AES, ChaCha20) nasconde i dati in modo che li legga solo chi ha la **chiave**.

Le password sono un caso a parte: non un hash semplice, ma un hash *lento* per password (Argon2, scrypt, bcrypt) con un salt, così indovinarle costa caro.

**Prova.**

```
faina-cli tool base64 encode "ciao"
faina-cli tool hash sha256 "ciao"
faina-cli tool url decode "a%20b%26c"
```

> *La faina dice:* "Se si annulla senza chiave, non è mai stato un segreto."
