// SPDX-License-Identifier: GPL-3.0-or-later
// Translation catalog behaviour, plus consistency checks between the code
// and resources/i18n/en-US (the reference locale).
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <regex>
#include <tuple>
#include <set>
#include <sstream>

#include "faina/findings.hpp"
#include "faina/i18n.hpp"

using namespace faina;
namespace fs = std::filesystem;

TEST(I18n, FormatNamedPlaceholders) {
  EXPECT_EQ(i18n::format("Telnet on {port}", {{"port", "23"}}), "Telnet on 23");
  EXPECT_EQ(i18n::format("{a}{b}{a}", {{"a", "1"}, {"b", "2"}}), "121");
  EXPECT_EQ(i18n::format("keep {unknown}", {}), "keep {unknown}");
  EXPECT_EQ(i18n::format("{{literal}} {x}", {{"x", "y"}}), "{literal} y");
  EXPECT_EQ(i18n::format("broken {", {}), "broken {");
  std::vector<std::string> names;
  EXPECT_TRUE(i18n::placeholders("{b} {a} {b} {{c}}", names));
  EXPECT_EQ(names, (std::vector<std::string>{"a", "b"}));
  EXPECT_FALSE(i18n::placeholders("{a", names));
  EXPECT_FALSE(i18n::placeholders("a}", names));
}

TEST(I18n, FallsBackToEnglishThenKey) {
  i18n::Catalog c;
  ASSERT_TRUE(c.loadFromStrings({{"cli", R"({"hello": "Hello {name}", "only_en": "English"})"}},
                                {{"cli", R"({"hello": "Ciao {name}"})"}}));
  EXPECT_EQ(c.tr("cli.hello", {{"name", "Luca"}}), "Ciao Luca");
  EXPECT_EQ(c.tr("cli.only_en"), "English");
  EXPECT_EQ(c.tr("cli.nope"), "cli.nope");
  EXPECT_TRUE(c.has("cli.only_en"));
  EXPECT_FALSE(c.has("cli.nope"));
}

TEST(I18n, ResolvesLocales) {
  std::vector<std::string> avail = {"en-US", "it"};
  EXPECT_EQ(i18n::resolveLocale("it_IT.UTF-8", avail), "it");
  EXPECT_EQ(i18n::resolveLocale("it-CH", avail), "it");
  EXPECT_EQ(i18n::resolveLocale("en", avail), "en-US");
  EXPECT_EQ(i18n::resolveLocale("en_GB.UTF-8", avail), "en-US");
  EXPECT_EQ(i18n::resolveLocale("de_DE", avail), "en-US");
  EXPECT_EQ(i18n::resolveLocale("", avail), "en-US");
  EXPECT_EQ(i18n::resolveLocale("IT", avail), "it");
}

namespace {
const std::string kRoot = FAINA_SOURCE_DIR;

i18n::Catalog english() {
  i18n::Catalog c;
  c.load(kRoot + "/resources/i18n", "en-US");
  return c;
}
}  // namespace

TEST(I18nRepository, EveryFindingHasEnglishTextAndALesson) {
  auto c = english();
  for (const auto& f : findingCatalog()) {
    std::string base = std::string("finding.") + f.id;
    std::set<std::string> declared(f.params.begin(), f.params.end());
    for (const char* part : {"title", "explain", "fix"}) {
      std::string key = base + "." + part;
      ASSERT_TRUE(c.has(key)) << key;
      std::vector<std::string> used;
      ASSERT_TRUE(i18n::placeholders(c.raw(key), used)) << key;
      for (const auto& u : used) EXPECT_TRUE(declared.count(u)) << key << " uses undeclared {" << u << "}";
    }
    EXPECT_TRUE(fs::exists(kRoot + "/content/lessons/en-US/" + f.lesson + ".md")) << f.lesson;
  }
}

TEST(I18nRepository, EveryIdUsedInCodeExistsInEnglish) {
  auto c = english();
  // String literals that look like message ids in the engine and the CLI.
  std::regex idRe("\"((?:error|note|cli|common|app|diag|mascot|challenge|hints|case|net|trust|upnp|privacy|dns|guest|script|studio)\\.[a-z0-9_]+(?:\\.[a-z0-9_]+)*)\"");
  std::vector<fs::path> files;
  for (const char* dir : {"/core/src", "/cli", "/app/source", "/app/logic/src"}) {
    std::error_code ec;
    for (const auto& e : fs::recursive_directory_iterator(kRoot + dir, ec))
      if (e.path().extension() == ".cpp") files.push_back(e.path());
  }
  ASSERT_FALSE(files.empty());
  int checked = 0;
  for (const auto& p : files) {
    std::ifstream in(p);
    std::stringstream ss;
    ss << in.rdbuf();
    std::string text = ss.str();
    for (std::sregex_iterator it(text.begin(), text.end(), idRe), end; it != end; ++it) {
      std::string id = (*it)[1];
      EXPECT_TRUE(c.has(id)) << id << " used in " << p.filename() << " has no English string";
      ++checked;
    }
  }
  EXPECT_GT(checked, 40);
}

TEST(I18nRepository, ScriptDiagnosticsExist) {
  auto c = english();
  // diag("id", ...) in the parser and fail("id", ...) in the layout loader build their
  // ids at run time: check each one here.
  for (const auto& [file, re, prefix] :
       {std::tuple<const char*, const char*, const char*>{"/core/src/script.cpp", "diag\\(\"([a-z_]+)\"", "script.diag."},
        {"/core/src/keyboard_layout.cpp", "fail\\(\"([a-z_]+)\"", "script.layout."}}) {
    std::ifstream in(kRoot + file);
    std::stringstream ss;
    ss << in.rdbuf();
    std::string text = ss.str();
    std::regex r(re);
    int n = 0;
    for (std::sregex_iterator it(text.begin(), text.end(), r), end; it != end; ++it, ++n)
      EXPECT_TRUE(c.has(prefix + (*it)[1].str())) << prefix << (*it)[1];
    EXPECT_GT(n, 5) << file;
  }
  for (const char* s : {"none", "user", "output_error", "disconnected", "exit", "not_allowed", "focus_lost", "sleep"})
    EXPECT_TRUE(c.has(std::string("script.stop.") + s));
  for (const char* s : {"empty", "comment", "text", "key", "wait", "setting", "repeat", "unknown"}) {
    EXPECT_TRUE(c.has(std::string("studio.kind.") + s)) << s;
    EXPECT_TRUE(c.has(std::string("studio.kind_about.") + s)) << s;
  }
  for (const char* s : {"closed", "waiting", "ready", "suspended", "busy", "unsupported", "error"}) {
    EXPECT_TRUE(c.has(std::string("studio.usb.state.") + s)) << s;
    EXPECT_TRUE(c.has(std::string("studio.usb.state_about.") + s)) << s;
  }
}

TEST(I18nRepository, DynamicKeysExist) {
  auto c = english();
  for (const char* s : {"info", "low", "medium", "high"}) EXPECT_TRUE(c.has(std::string("common.severity.") + s));
  for (const char* s : {"icmp", "tcp", "mdns", "ssdp"}) EXPECT_TRUE(c.has(std::string("common.method.") + s));
  for (const char* s : {"banner", "http", "tls", "port"}) EXPECT_TRUE(c.has(std::string("common.probe.") + s));
  for (const char* s : {"accepted", "rejected", "no_response"}) EXPECT_TRUE(c.has(std::string("common.support.") + s));
  for (const char* s : {"trusted", "untrusted", "unchecked"}) EXPECT_TRUE(c.has(std::string("common.trust.") + s));
  for (const char* s : {"loopback", "private", "link_local", "shared_cgnat", "public", "reserved"})
    EXPECT_TRUE(c.has(std::string("common.scope.") + s));
  for (const char* s : {"icmp", "mdns", "ssdp", "tcp_ping", "tcp", "portscan", "identify", "tls_versions"})
    EXPECT_TRUE(c.has(std::string("cli.phase.") + s));
  // App: keys built at run time.
  for (const char* s : {"risk", "warning", "info", "ok"}) EXPECT_TRUE(c.has(std::string("app.tone.") + s));
  for (const char* s : {"router", "pc", "phone", "printer", "tv", "iot", "camera", "nas", "unknown"})
    EXPECT_TRUE(c.has(std::string("app.kind.") + s));
  for (const char* s : {"discovery", "ports", "identify", "web", "finished"}) EXPECT_TRUE(c.has(std::string("app.scan.step.") + s));
  for (const char* s : {"gentle", "normal", "fast"}) {
    EXPECT_TRUE(c.has(std::string("app.settings.pace_value.") + s));
    EXPECT_TRUE(c.has(std::string("app.settings.pace_sub.") + s));
  }
  for (const char* s : {"application", "applet", "pc"}) EXPECT_TRUE(c.has(std::string("app.mode.") + s));
  for (const char* s : {"response", "signature", "port"}) EXPECT_TRUE(c.has(std::string("app.reliability.") + s));
  for (const char* s : {"not_run", "running", "passed", "failed", "inconclusive", "not_implemented", "cancelled"})
    EXPECT_TRUE(c.has(std::string("diag.status.") + s));
  for (const char* s : {"network", "tcp", "ping", "multicast", "tls", "raw", "nfc", "bluetooth", "usb", "system"}) {
    EXPECT_TRUE(c.has(std::string("diag.test.") + s + ".title"));
    EXPECT_TRUE(c.has(std::string("diag.test.") + s + ".about"));
  }
  for (const char* s : {"hash", "base64", "hex", "url", "jwt", "subnet"}) EXPECT_TRUE(c.has(std::string("app.toolbox.tool.") + s));
  for (const char* s : {"postcard", "layers", "token", "checksum", "broadcast"})
    for (const char* k : {".title", ".story", ".hint"}) EXPECT_TRUE(c.has(std::string("challenge.") + s + k));
  for (const char* s : {"idle", "happy", "scan", "alert", "critical", "study", "lost", "notice", "diag", "challenge", "toolbox",
                        "quiz_good", "quiz_bad"})
    EXPECT_TRUE(c.has(std::string("mascot.") + s));
}
