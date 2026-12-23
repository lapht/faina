# Guest network isolation

**What it is.** Many routers offer a **guest network**: a second Wi-Fi for visitors and for devices you trust less (TVs, plugs, cameras). It is useful only if it is **isolated**: devices on it reach the Internet, but not your computers, NAS and printer on the main network. Routers do this with separate subnets and firewall rules, **VLANs**, or **client isolation**, which also stops guests from seeing each other.

**The experiment.** Faina cannot be on two networks at once, so it works in steps:

1. On the main network you pick a few **reference points** that answer now: the router's admin page, a NAS, a printer.
2. You move the console to the guest network in the system settings.
3. Faina checks that the network really changed, then tries the same references.
4. Back on the main network, it checks that the references are still up.

**Reading the result.**

| Result | Meaning |
|---|---|
| Reachable, so not isolated | A reference answered from the guest network, even with a refusal: packets got through |
| Not reachable in this test | Nothing answered. Isolation is likely for these references, not proven |
| Inconclusive | Something prevents a conclusion: a reference that went offline, or a network Faina could not tell apart from the main one |

**What the test cannot show.**

- A device that does not answer may simply be asleep: that is why Faina asks you to confirm from the main network.
- It tries only the references you chose, over TCP. Other devices, other ports, UDP, multicast (casting, printer discovery) and IPv6 are not tested.
- It cannot see rules that depend on the direction: the main network reaching guests is a different question.
- A pass today says nothing about tomorrow: router updates and resets change settings.

**Defend.**

1. Turn on "client isolation" or "allow guests to see each other and access my network: off" for the guest network.
2. Put IoT devices on the guest network, not on the main one.
3. Use a different password for the guest network and change it now and then.

> *Faina's note:* "Good fences make good neighbours. I checked the gate."
