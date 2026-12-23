// SPDX-License-Identifier: GPL-3.0-or-later
// Router XML (#25) and device descriptions (#28): the bounded parser and the UPnP
// readers built on it.
#include "faina/parsers.hpp"
#include "faina/text.hpp"
#include "faina/upnp.hpp"

extern "C" int LLVMFuzzerTestOneInput(const unsigned char* data, size_t size) {
  std::string_view in(reinterpret_cast<const char*>(data), size);
  faina::XmlDocument d = faina::parseXml(in);
  if (d.ok()) {
    std::vector<const faina::XmlNode*> all;
    d.root.findAll("service", all);
    for (const auto* n : all) (void)faina::sanitizeForDisplay(n->childText("serviceType"), 64);
  }
  (void)faina::parseUpnpDescription(in);
  (void)faina::parsePortMappingResponse(in);
  return 0;
}
