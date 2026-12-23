# 0026 A small XML parser of our own

**Context.** UPnP (#25) and device descriptions (#28) are XML sent by devices on the
network: hostile input. XML is where external entities (XXE) and entity expansion
("billion laughs") live. The project rule is no new dependency without a written reason.

**Options.** tinyxml2 (zlib) and pugixml (MIT) are small and well tested, but both
support more than UPnP needs (DTD handling that must be kept off), and still need the
same size and depth limits wrapped around them. borealis already builds tinyxml2 for
its layouts, but only into the app: the engine (`faina_core`) and `faina-cli` do not
link borealis, and tying the core to the UI library's private copy would make its
version a borealis decision. A separate pinned copy would be a new dependency on PC
and Switch. expat (MIT) has had entity and memory CVEs over the years and is larger.

**Decision.** `faina::parseXml` in `parsers.hpp`, about 250 lines: elements,
character data, CDATA, comments and processing instructions. A `<!DOCTYPE` (or any
`<!` other than comments and CDATA) is refused outright, so no entity can be declared
and nothing can be fetched; only the five predefined entities and numeric references
are decoded. Attributes are syntax-checked and dropped (UPnP does not use them for
anything Faina reads). Names keep their local part. Limits: 64 KiB per document,
depth 16, 2048 elements, 2048 bytes of text per element. The tree is walked
iteratively. It has a fuzz target (`fuzz_xml`) with the UPnP readers built on it.

**Consequences.** Documents that rely on a DTD are refused rather than half-read; real
UPnP descriptions and SOAP answers do not use one. If a later feature needs namespaces
or attributes, they are added here with tests rather than by pulling in a library.
