# 0010 Test servers and certificates

Integration tests only use servers on 127.0.0.1 started by the tests themselves
(C++ fakes in `tests/unit/fake_server.hpp`, Python fakes in `tests/integration/e2e.py`).
Certificates are generated at test time by `faina-testcert` (mbedTLS x509write), so no
private key is committed. The TLS 1.0 server is a hand-written fake, because current
OpenSSL builds refuse to serve TLS 1.0.
