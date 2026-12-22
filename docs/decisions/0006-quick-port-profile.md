# 0006 Quick port profile

The quick profile (`quickPorts()` in `core/src/scan.cpp`, 55 ports) is chosen by us
for home and lab networks: classic services from the IANA registry (FTP, SSH, Telnet,
SMTP, DNS, HTTP/S, mail, SMB, LDAP, databases, RDP, VNC), plus ports common on home
devices (printers 515/631/9100, RTSP 554, MQTT 1883/8883, UPnP 1900, Docker 2375/2376,
dev servers 3000/5000/8000/8080/8888, media servers). It is not derived from any
frequency list of other tools.
