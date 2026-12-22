# 0004 IPv4 only in 0.1

The engine handles IPv4 only. The Switch network stack and resolver are used through
`AF_INET`, home networks are scanned over IPv4, and IPv6 host discovery needs different
techniques (neighbour discovery, multicast) that deserve their own design. Revisit after 0.1.
