# Port scanning

**What it is.** A TCP port is a numbered door on a device. A *connect scan* tries to open a normal TCP connection to each port, exactly like any application would:

- the device accepts: the port is **open**, a program is listening;
- the device answers with a reset (RST): the port is **closed**, but the host exists;
- nothing comes back in time: the port is **filtered** (a firewall drops the packets) or the host is down.

Faina uses connect scans only. Other techniques (SYN "half-open" scans, for example) need raw sockets, which the Switch does not allow to normal applications.

**Why it matters.** Every open port is a program that strangers can talk to. Fewer open ports means fewer things to keep updated and configured.

**Try it.**

```
faina-cli scan 192.168.1.10                  # quick profile (common ports)
faina-cli scan 192.168.1.10 --ports 1-1024   # your own list
```

Faina keeps a slow pace by default (a few connections at a time). Scanning is noisy: intrusion detection systems notice it, and on networks that are not yours it may be illegal. Scan only what you own or are allowed to test.

**Defend.** Turn off services you do not use. Use a host firewall to allow ports only from the networks that need them. Re-scan after every change.

> *Faina's note:* "Every open port is a promise to keep it patched. Make fewer promises."
