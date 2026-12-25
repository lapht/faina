// SPDX-License-Identifier: GPL-3.0-or-later
// USB Script Studio (0.3): library (#22), editor (#21), simulator (#19) and the USB run
// (#20) with its safety rules (#23):
// - simulation is the default action everywhere, and a run needs a simulation of that
//   exact script and layout to the end, in this session;
// - custom scripts get an explanation the first time; every run needs a confirmation
//   that shows lines, duration and layout, with Cancel focused;
// - nothing starts on cable connection, app start or opening a file;
// - during a run every button and the on-screen row stop it, and the stop is shown for
//   the whole run; HOME, sleep and leaving the screen stop it too.
#include <algorithm>
#include <chrono>

#include "faina/app/script_runner.hpp"
#include "faina/app/script_studio.hpp"
#include "faina/keyboard_layout.hpp"
#include "faina/script.hpp"
#include "faina/script_engine.hpp"
#include "faina/text.hpp"
#include "ui/app_state.hpp"
#include "ui/panes.hpp"
#include "ui/screens.hpp"

namespace faina::ui {

namespace {

namespace sc = faina::script;

std::uint64_t nowMs() {
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

const std::vector<sc::Layout>& layouts() {
  static const std::vector<sc::Layout> all = sc::loadLayouts(ctx().res + "layouts");
  return all;
}

const sc::Layout* findLayout(const std::string& id) {
  for (const auto& l : layouts())
    if (l.id() == id) return &l;
  return nullptr;
}

// The layout of the computer: the last one chosen, else the one of the UI language.
const sc::Layout* currentLayout() {
  if (const auto* l = findLayout(ctx().settings.scriptLayout)) return l;
  if (const auto* l = findLayout(ctx().locale == "it" ? "it-IT" : "en-US")) return l;
  return layouts().empty() ? nullptr : &layouts().front();
}

void chooseLayout(std::function<void()> then) {
  std::vector<std::pair<std::string, std::function<void()>>> opts;
  for (const auto& l : layouts()) {
    std::string id = l.id();
    opts.push_back({l.name(ctx().locale) + "  (" + id + ")", [id, then] {
                      ctx().settings.scriptLayout = id;
                      persistSettings();
                      if (then) then();
                    }});
  }
  choose(tr("studio.layout.choose"), std::move(opts));
}

std::string seconds(std::uint64_t ms) {
  char b[32];
  std::snprintf(b, sizeof(b), "%.1f", static_cast<double>(ms) / 1000.0);
  return b;
}

// One timer for the studio screens, created once and never destroyed: a RepeatingTimer
// destroyed while borealis runs timer callbacks (a screen closed from another timer)
// crashes with "pure virtual method called". A screen sets the callback in build()
// and clears it in its destructor.
std::function<void()>& tickFn() {
  static std::function<void()> fn;
  return fn;
}
void startTicker() {
  static brls::RepeatingTimer* timer = [] {
    auto* t = new brls::RepeatingTimer();
    t->setCallback([] {
      if (auto& fn = tickFn()) fn();
    });
    t->start(10);
    return t;
  }();
  (void)timer;
}

std::string simulatedKey(std::uint64_t hash, const std::string& layout) { return std::to_string(hash) + "/" + layout; }

// Parsed and compiled form of a script text, for the screens below.
struct Checked {
  std::string text;
  sc::Script parsed;
  sc::Program program;
  std::vector<sc::Diagnostic> diags;  // parser and layout
  std::size_t errors = 0;
  std::uint64_t hash = 0;
};

Checked check(const std::string& text, const sc::Layout* layout) {
  Checked c;
  c.text = text;
  c.parsed = sc::parse(text);
  c.diags = c.parsed.diagnostics;
  if (layout && c.parsed.ok()) {
    c.program = sc::compile(c.parsed, *layout);
    c.diags.insert(c.diags.end(), c.program.diagnostics.begin(), c.program.diagnostics.end());
  }
  for (const auto& d : c.diags) c.errors += d.level == sc::Diagnostic::Level::Error ? 1 : 0;
  c.hash = sc::hashScript(text);
  return c;
}

void pushScript(const app::ScriptEntry& entry);
void pushSimulate(const app::ScriptEntry& entry, const std::string& text);
void pushUsbRun(const app::ScriptEntry& entry, const std::string& text);

// ---- library ----------------------------------------------------------------------------

class StudioScreen : public PaneScreen {
 public:
  StudioScreen() : PaneScreen("usb", tr("studio.title")) {}

 protected:
  void build() override {
    buildPanes();
    action(brls::BUTTON_A, "A", tr("app.nav.open"), nullptr);
    action(brls::BUTTON_B, "B", tr("app.nav.back"), [this] { back(); });
    rebuild(0);
  }
  void resumed() override { rebuild(focused_); }

 private:
  void rebuild(std::size_t focus) {
    clearList();
    const auto* l = currentLayout();
    setHeaderNote(tr("studio.layout.current", {{"layout", l ? l->name(ctx().locale) : "-"}}));
    addListNote(tr("studio.intro"), col::muted());
    addSection(tr("studio.section.lab"));
    for (const auto& e : app::builtInScripts(ctx().res)) {
      addRow("learn", e.titleIn(ctx().locale), tr("studio.lab_sub"), [e] { pushScript(e); }, [this, e] { showEntry(e); }, 70);
    }
    addSection(tr("studio.section.mine"));
    auto mine = app::personalScripts(ctx().dataDir);
    for (const auto& e : mine) addRow("report", e.id, tr("studio.mine_sub"), [e] { pushScript(e); }, [this, e] { showEntry(e); }, 70);
    if (mine.empty()) addRow("info", tr("studio.mine_none"), "", nullptr, [this] { showImport(); }, 64);
    addRow("toolbox", tr("studio.new"), tr("studio.new_sub"), [this] { newScript(); }, [this] { showText(tr("studio.new_about")); }, 70);
    addRow("compare", tr("studio.import"), tr("studio.import_sub"), [this] { showImport(); }, [this] { showImport(); }, 70);
    addRow("language", tr("studio.layout.row"), l ? l->name(ctx().locale) : "-", [this] { chooseLayout([this] { rebuild(focused_); }); },
           [this] { showLayout(); }, 70);
    addRow("learn", tr("studio.lesson"), tr("studio.lesson_sub"), [] { pushLesson("usb-keyboards"); },
           [this] { showText(tr("studio.lesson_about")); }, 70);
    focusRow(std::min(focus, rowCount() ? rowCount() - 1 : 0));
  }

  void showText(const std::string& t) {
    clearDetail();
    para(t);
  }

  void showEntry(const app::ScriptEntry& e) {
    clearDetail();
    detailTitle(e.titleIn(ctx().locale));
    if (e.builtIn) {
      chip("ok", tr("studio.lab_chip"));
      para(e.descriptionIn(ctx().locale));
      const auto* l = findLayout(e.layout);
      para(tr("studio.written_for", {{"layout", l ? l->name(ctx().locale) : e.layout}}), Face::Regular, col::muted());
    } else {
      chip("warning", tr("studio.custom_chip"));
      para(tr("studio.custom_about"), Face::Regular, col::muted());
    }
    auto text = app::readScript(e.path);
    if (!text) {
      para(tr(text.error()), Face::Regular, col::coral());
      return;
    }
    auto c = check(text.value(), currentLayout());
    para(tr("studio.summary", {{"lines", std::to_string(c.parsed.stats.lines)},
                               {"seconds", seconds(c.program.ok() && !c.program.steps.empty() ? c.program.durationMs
                                                                                              : c.parsed.stats.estimatedMs)}}));
    if (c.errors) para(tr("studio.has_errors", {{"count", std::to_string(c.errors)}}), Face::Regular, col::coral());
  }

  void showImport() {
    clearDetail();
    detailTitle(tr("studio.import"));
    para(tr("studio.import_about", {{"folder", app::scriptsDir(ctx().dataDir)}}));
    para(tr("studio.import_untrusted"), Face::Regular, col::muted());
  }

  void showLayout() {
    clearDetail();
    detailTitle(tr("studio.layout.row"));
    para(tr("studio.layout.about"));
    if (const auto* l = currentLayout()) para(l->hosts(ctx().locale), Face::Regular, col::muted());
  }

  void newScript() {
    brls::Application::getImeManager()->openForText(
        [this](std::string text) {
          std::string name = app::uniqueScriptName(ctx().dataDir, text);
          if (app::cleanScriptName(text).empty() || name.empty()) {
            message(tr("studio.bad_name"));
            return;
          }
          if (!app::saveScript(ctx().dataDir, name, "# " + tr("studio.new_comment") + "\nTYPE Hello\n")) {
            message(tr("studio.save_failed"));
            return;
          }
          app::ScriptEntry e;
          e.id = name;
          e.path = app::joinPath(app::scriptsDir(ctx().dataDir), name);
          pushScript(e);
        },
        tr("studio.new"), tr("studio.name_hint"), 40, "");
  }
};

// ---- editor -----------------------------------------------------------------------------

class ScriptScreen : public PaneScreen {
 public:
  explicit ScriptScreen(app::ScriptEntry e)
      : PaneScreen(e.builtIn ? "learn" : "report", e.titleIn(ctx().locale)), entry_(std::move(e)) {}

 protected:
  void build() override {
    buildPanes(620);
    auto text = app::readScript(entry_.path);
    if (!text) {
      loadError_ = tr(text.error());
    } else {
      doc_ = app::ScriptDoc(text.value());
    }
    action(brls::BUTTON_A, "A", tr("app.nav.open"), nullptr);
    action(brls::BUTTON_X, "X", tr("studio.edit.add"), [this] { palette(lineIndex()); }, !entry_.builtIn);
    action(brls::BUTTON_Y, "Y", tr("studio.edit.menu"), [this] { menu(); });
    action(brls::BUTTON_B, "B", tr("app.nav.back"), [this] { back(); });
    rebuild(0);
  }
  void resumed() override { rebuild(focused_); }

 private:
  // Rows before the first line: simulate, run, layout (+ duplicate for built-ins).
  std::size_t headRows() const { return entry_.builtIn ? 4 : 3; }
  std::size_t lineIndex() const {
    return focused_ >= headRows() ? std::min(focused_ - headRows(), doc_.size()) : doc_.size();
  }
  bool onLine() const { return focused_ >= headRows() && focused_ - headRows() < doc_.size(); }

  void rebuild(std::size_t focus) {
    clearList();
    const auto* layout = currentLayout();
    checked_ = check(doc_.text(), layout);
    setHeaderNote(entry_.builtIn ? tr("studio.read_only") : (doc_.canUndo() ? tr("studio.saved") : ""));
    if (!loadError_.empty()) addListNote(loadError_, col::coral());
    addRow("scan-start", tr("studio.simulate"), tr("studio.simulate_sub"), [this] { simulate(); },
           [this] { showSummary(); }, 70);
    addRow("usb", tr("studio.run"), tr("studio.run_sub"), [this] { run(); }, [this] { showRunAbout(); }, 70);
    addRow("language", tr("studio.layout.row"), layout ? layout->name(ctx().locale) : "-",
           [this] { chooseLayout([this] { rebuild(focused_); }); }, [this] { showSummary(); }, 64);
    if (entry_.builtIn)
      addRow("compare", tr("studio.duplicate"), tr("studio.duplicate_sub"), [this] { duplicateBuiltIn(); },
             [this] { showText(tr("studio.duplicate_about")); }, 64);
    for (std::size_t i = 0; i < doc_.size(); ++i) {
      const std::string& l = doc_.lines()[i];
      int line = static_cast<int>(i) + 1;
      const sc::Diagnostic* d = nullptr;
      for (const auto& x : checked_.diags)
        if (x.line == line && (!d || x.level == sc::Diagnostic::Level::Error)) d = &x;
      std::string kind = app::lineKind(l);
      std::string icon = d ? (d->level == sc::Diagnostic::Level::Error ? "risk" : "warning")
                           : (kind == "comment" ? "info" : kind == "wait" || kind == "setting" ? "level" : "toolbox");
      // One line per row: long lines are cut here and shown whole in the detail pane.
      std::string shown = sanitizeForDisplay(l.empty() ? " " : l, 28);
      std::string title = std::to_string(line) + "   " + shown;
      std::string sub = d ? tr(d->message) : tr("studio.kind." + kind);
      addRow(icon, title, sub, [this, i] { editLine(i); }, [this, i] { showLine(i); }, 64);
    }
    if (!entry_.builtIn)
      addRow("toolbox", tr("studio.edit.add_end"), "", [this] { palette(doc_.size()); },
             [this] { showText(tr("studio.edit.about")); }, 60);
    focusRow(std::min(focus, rowCount() ? rowCount() - 1 : 0));
  }

  void showText(const std::string& t) {
    clearDetail();
    para(t);
  }

  void showSummary() {
    clearDetail();
    detailTitle(entry_.titleIn(ctx().locale));
    if (entry_.builtIn) para(entry_.descriptionIn(ctx().locale));
    const auto* layout = currentLayout();
    para(tr("studio.summary_full", {{"lines", std::to_string(checked_.parsed.stats.lines)},
                                    {"chars", std::to_string(checked_.parsed.stats.typedChars)},
                                    {"seconds", seconds(checked_.program.steps.empty() ? checked_.parsed.stats.estimatedMs
                                                                                       : checked_.program.durationMs)},
                                    {"layout", layout ? layout->name(ctx().locale) : "-"}}));
    if (checked_.parsed.compat) para(tr("script.cli.compat"), Face::Regular, col::muted());
    if (checked_.diags.empty()) para(tr("script.cli.ok"), Face::Regular, col::mint());
    for (const auto& d : checked_.diags)
      para(tr(d.message), Face::Regular, d.level == sc::Diagnostic::Level::Error ? col::coral() : col::amber());
  }

  void showRunAbout() {
    clearDetail();
    detailTitle(tr("studio.run"));
    para(tr("studio.run_about"));
    para(tr("studio.run_rules"), Face::Regular, col::muted());
  }

  void showLine(std::size_t i) {
    clearDetail();
    detailTitle(tr("studio.line", {{"line", std::to_string(i + 1)}}));
    para(sanitizeForDisplay(doc_.lines()[i], 2048), Face::Mono);
    std::string kind = app::lineKind(doc_.lines()[i]);
    para(tr("studio.kind_about." + kind), Face::Regular, col::muted());
    for (const auto& d : checked_.diags)
      if (d.line == static_cast<int>(i) + 1)
        para(tr(d.message), Face::Regular, d.level == sc::Diagnostic::Level::Error ? col::coral() : col::amber());
  }

  // ---- edits (personal scripts only), each one saved at once ----
  bool editable() {
    if (entry_.builtIn) {
      message(tr("studio.read_only_about"));
      return false;
    }
    if (!loadError_.empty()) {
      message(loadError_);
      return false;
    }
    return true;
  }

  void changed(std::size_t focusLine) {
    if (!app::saveScript(ctx().dataDir, entry_.id, doc_.text())) message(tr("studio.save_failed"));
    else doc_.markSaved();
    rebuild(headRows() + focusLine);
  }

  void editLine(std::size_t i) {
    if (!editable() || i >= doc_.size()) return;
    brls::Application::getImeManager()->openForText(
        [this, i](std::string text) {
          if (doc_.replace(i, text)) changed(i);
        },
        tr("studio.line", {{"line", std::to_string(i + 1)}}), tr("studio.edit.hint"), 256, doc_.lines()[i]);
  }

  void insertLine(std::size_t at, const std::string& line) {
    if (!doc_.insert(at, line)) {
      message(tr("studio.edit.too_long"));
      return;
    }
    changed(at);
  }

  void askText(const std::string& title, std::function<void(std::string)> then) {
    brls::Application::getImeManager()->openForText([then](std::string t) { then(t); }, title, "", 256, "");
  }

  // Command palette: add a line without typing its keyword.
  void palette(std::size_t at) {
    if (!editable()) return;
    choose(tr("studio.palette.title"),
           {{tr("studio.palette.type"), [this, at] { askText(tr("studio.palette.type"), [this, at](std::string t) { insertLine(at, "TYPE " + t); }); }},
            {tr("studio.palette.typeln"), [this, at] { askText(tr("studio.palette.typeln"), [this, at](std::string t) { insertLine(at, "TYPELN " + t); }); }},
            {tr("studio.palette.press"), [this, at] { pressMenu(at); }},
            {tr("studio.palette.wait"), [this, at] { numberMenu(at, "WAIT", {250, 500, 1000, 2000, 5000}); }},
            {tr("studio.palette.key_wait"), [this, at] { numberMenu(at, "KEY_WAIT", {10, 20, 40, 80, 150}); }},
            {tr("studio.palette.repeat"), [this, at] { numberMenu(at, "REPEAT", {1, 2, 3, 5, 10}); }},
            {tr("studio.palette.comment"), [this, at] { askText(tr("studio.palette.comment"), [this, at](std::string t) { insertLine(at, "# " + t); }); }}});
  }

  void pressMenu(std::size_t at) {
    std::vector<std::pair<std::string, std::function<void()>>> opts;
    for (const char* k : {"ENTER", "TAB", "BACKSPACE", "ESC", "SHIFT+TAB", "CTRL+S"})
      opts.push_back({k, [this, at, k] { insertLine(at, std::string("PRESS ") + k); }});
    opts.push_back({tr("studio.palette.other_key"), [this, at] {
                      askText(tr("studio.palette.other_key"), [this, at](std::string t) { insertLine(at, "PRESS " + t); });
                    }});
    choose(tr("studio.palette.press"), std::move(opts));
  }

  void numberMenu(std::size_t at, const std::string& cmd, std::vector<unsigned> values) {
    std::vector<std::pair<std::string, std::function<void()>>> opts;
    for (unsigned v : values) {
      std::string line = cmd + " " + std::to_string(v);
      opts.push_back({line, [this, at, line] { insertLine(at, line); }});
    }
    opts.push_back({tr("studio.palette.other_value"), [this, at, cmd] {
                      askText(cmd, [this, at, cmd](std::string t) { insertLine(at, cmd + " " + trim(t)); });
                    }});
    choose(cmd, std::move(opts));
  }

  void menu() {
    std::vector<std::pair<std::string, std::function<void()>>> opts;
    bool line = onLine();
    std::size_t i = lineIndex();
    if (!entry_.builtIn && line) {
      opts.push_back({tr("studio.edit.duplicate"), [this, i] { if (doc_.duplicate(i)) changed(i + 1); }});
      opts.push_back({tr("studio.edit.up"), [this, i] { if (doc_.moveUp(i)) changed(i - 1); }});
      opts.push_back({tr("studio.edit.down"), [this, i] { if (doc_.moveDown(i)) changed(i + 1); }});
      opts.push_back({tr("studio.edit.delete"), [this, i] { if (doc_.remove(i)) changed(i ? i - 1 : 0); }});
    }
    if (!entry_.builtIn) {
      if (doc_.canUndo()) opts.push_back({tr("studio.edit.undo"), [this, i] { if (doc_.undo()) changed(i); }});
      if (doc_.canRedo()) opts.push_back({tr("studio.edit.redo"), [this, i] { if (doc_.redo()) changed(i); }});
    }
    opts.push_back({tr("studio.edit.search"), [this, i] {
                      askText(tr("studio.edit.search"), [this, i](std::string t) {
                        auto at = doc_.find(t, i + 1);
                        if (!at) message(tr("studio.edit.not_found"));
                        else rebuild(headRows() + *at);
                      });
                    }});
    opts.push_back({tr("studio.edit.goto"), [this] {
                      askText(tr("studio.edit.goto"), [this](std::string t) {
                        unsigned long n = 0;
                        if (!parseUint(trim(t), 100000, n) || n == 0 || n > doc_.size()) message(tr("studio.edit.no_line"));
                        else rebuild(headRows() + n - 1);
                      });
                    }});
    if (!entry_.builtIn)
      opts.push_back({tr("studio.delete_script"), [this] {
                        confirmCancelFirst(tr("studio.delete_script"), tr("studio.delete_script_body", {{"name", entry_.id}}),
                                           tr("studio.delete_script"), tr("hints.cancel"), [this] {
                                             app::deleteScript(ctx().dataDir, entry_.id);
                                             back();
                                           });
                      }});
    if (opts.size() > 7) opts.resize(7);
    choose(tr("studio.edit.menu"), std::move(opts));
  }

  void duplicateBuiltIn() {
    std::string name = app::uniqueScriptName(ctx().dataDir, entry_.id + ".txt");
    if (name.empty() || !app::saveScript(ctx().dataDir, name, doc_.text())) {
      message(tr("studio.save_failed"));
      return;
    }
    app::ScriptEntry e;
    e.id = name;
    e.path = app::joinPath(app::scriptsDir(ctx().dataDir), name);
    message(tr("studio.duplicated", {{"name", name}}));
    pushScript(e);
  }

  void simulate() {
    if (checked_.errors) {
      message(tr("studio.fix_first", {{"count", std::to_string(checked_.errors)}}));
      return;
    }
    pushSimulate(entry_, doc_.text());
  }

  void run() {
    if (checked_.errors) {
      message(tr("studio.fix_first", {{"count", std::to_string(checked_.errors)}}));
      return;
    }
    pushUsbRun(entry_, doc_.text());
  }

  app::ScriptEntry entry_;
  app::ScriptDoc doc_;
  Checked checked_;
  std::string loadError_;
};

// ---- simulator ----------------------------------------------------------------------------

class SimulateScreen : public Screen {
 public:
  SimulateScreen(app::ScriptEntry e, std::string text) : Screen("scan-start", tr("studio.sim.title")), entry_(std::move(e)) {
    layout_ = currentLayout();
    checked_ = check(text, layout_);
  }
  ~SimulateScreen() override { tickFn() = nullptr; }

 protected:
  void build() override {
    auto* col = new brls::Box(brls::Axis::COLUMN);
    col->setPadding(24, size::gutter, 0, size::gutter);
    col->setGrow(1);
    info_ = new Text("", size::body, col::cream());
    status_ = new Text("", size::subheading, col::amber(), Face::SemiBold);
    status_->setMarginTop(12);
    key_ = new Text("", size::body, col::cream(), Face::Mono);
    key_->setMarginTop(8);
    bar_ = new ProgressBar();
    bar_->setHeight(14);
    bar_->setMarginTop(12);
    auto* rh = new Text(tr("studio.sim.received", {{"layout", layout_ ? layout_->name(ctx().locale) : "-"}}), size::small, col::muted());
    rh->setMarginTop(18);
    received_ = new Text("", size::body, col::cream(), Face::Mono);
    received_->setMarginTop(6);
    col->addView(info_);
    col->addView(status_);
    col->addView(key_);
    col->addView(bar_);
    col->addView(rh);
    col->addView(received_);
    auto* note = new Text(tr("studio.sim.nothing_sent"), size::small, col::muted());
    note->setMarginTop(18);
    col->addView(note);
    // A focusable row: borealis needs a focus on this screen, and touch users a target.
    playRow_ = new Row("scan-start", tr("studio.sim.play"), tr("studio.sim.play_sub"), nullptr, 70);
    playRow_->setMarginTop(18);
    playRow_->setOnActivate([this] { playPause(); });
    col->addView(playRow_);
    body_->addView(col);
    info_->setText(tr("studio.summary_full", {{"lines", std::to_string(checked_.parsed.stats.lines)},
                                              {"chars", std::to_string(checked_.parsed.stats.typedChars)},
                                              {"seconds", seconds(checked_.program.durationMs)},
                                              {"layout", layout_ ? layout_->name(ctx().locale) : "-"}}));
    action(brls::BUTTON_A, "A", tr("studio.sim.play"), [this] { playPause(); });
    action(brls::BUTTON_X, "X", tr("studio.sim.step"), [this] { step(); });
    action(brls::BUTTON_RB, "R", tr("studio.sim.to_end"), [this] { toEnd(); });
    action(brls::BUTTON_Y, "Y", tr("studio.sim.stop"), [this] { stop(); });
    action(brls::BUTTON_B, "B", tr("app.nav.back"), [this] {
      stop();
      back();
    });
    reset();
    startTicker();
    tickFn() = [this] { tick(); };
  }

 private:
  void reset() {
    sim_ = std::make_unique<sc::SimulatorOutput>(*layout_);
    player_ = std::make_unique<sc::Player>(checked_.program, *sim_);
    refresh();
  }

  void playPause() {
    if (!player_ || player_->ended()) reset();
    switch (player_->state()) {
      case sc::PlayerState::Ready: player_->start(nowMs()); break;
      case sc::PlayerState::Running: player_->pause(); break;
      case sc::PlayerState::Paused: player_->resume(nowMs()); break;
      default: break;
    }
    refresh();
  }

  void step() {
    if (!player_ || player_->ended()) reset();
    if (player_->state() == sc::PlayerState::Running) player_->pause();
    player_->step(nowMs());
    finished();
    refresh();
  }

  void toEnd() {
    if (!player_ || player_->ended()) reset();
    std::uint64_t t = 0;
    if (player_->state() == sc::PlayerState::Ready) player_->start(t);
    if (player_->state() == sc::PlayerState::Paused) player_->resume(t);
    while (!player_->ended()) player_->tick(t += 10);
    finished();
    refresh();
  }

  void stop() {
    if (player_ && !player_->ended()) player_->stop();
    refresh();
  }

  void tick() {
    if (!player_ || player_->state() != sc::PlayerState::Running) return;
    player_->tick(nowMs());
    finished();
    refresh();
  }

  void finished() {
    if (player_ && player_->state() == sc::PlayerState::Finished && layout_)
      ctx().simulated.insert(simulatedKey(checked_.hash, layout_->id()));
  }

  void refresh() {
    if (!status_) return;
    std::string st;
    switch (player_->state()) {
      case sc::PlayerState::Ready: st = tr("studio.sim.ready"); break;
      case sc::PlayerState::Running: st = tr("studio.sim.running", {{"line", std::to_string(player_->line())}}); break;
      case sc::PlayerState::Paused: st = tr("studio.sim.paused", {{"line", std::to_string(player_->line())}}); break;
      case sc::PlayerState::Finished: st = tr("studio.sim.finished"); break;
      default: st = tr("script.stop." + std::string(sc::stopReasonId(player_->reason()))); break;
    }
    status_->setText(st);
    const auto& steps = checked_.program.steps;
    std::size_t p = player_->position();
    std::string key;
    for (std::size_t i = p; i-- > 0;)
      if (steps[i].kind != sc::Step::Kind::Release) {
        key = tr("studio.sim.key", {{"line", std::to_string(steps[i].line)}, {"key", sanitizeForDisplay(steps[i].label, 60)}});
        break;
      }
    key_->setText(key.empty() ? " " : key);
    bar_->setProgress(steps.empty() ? 1.f : static_cast<float>(p) / static_cast<float>(steps.size()));
    std::string got = sim_->received();
    if (got.size() > 900) got = "..." + got.substr(got.size() - 900);
    std::string shown;
    for (auto l : splitLines(got, 64)) shown += sanitizeForDisplay(l, 400) + "\n";
    received_->setText(shown.empty() ? " " : shown);
  }

  app::ScriptEntry entry_;
  const sc::Layout* layout_ = nullptr;
  Checked checked_;
  std::unique_ptr<sc::SimulatorOutput> sim_;
  std::unique_ptr<sc::Player> player_;
  Text *info_ = nullptr, *status_ = nullptr, *key_ = nullptr, *received_ = nullptr;
  ProgressBar* bar_ = nullptr;
  Row* playRow_ = nullptr;
};

// ---- USB run ------------------------------------------------------------------------------

class UsbRunScreen : public Screen {
 public:
  UsbRunScreen(app::ScriptEntry e, std::string text) : Screen("usb", tr("studio.usb.title")), entry_(std::move(e)) {
    layout_ = currentLayout();
    checked_ = check(text, layout_);
  }
  ~UsbRunScreen() override {
    tickFn() = nullptr;
    // Leaving the screen ends a run and closes the USB service (#20).
    if (ctx().runner) {
      ctx().runner->stop();
      ctx().runner->disconnect();
    }
  }

 protected:
  void build() override {
    auto* col = new brls::Box(brls::Axis::COLUMN);
    col->setPadding(24, size::gutter, 0, size::gutter);
    col->setGrow(1);
    state_ = new Text("", size::heading, col::cream(), Face::ExtraBold);
    detail_ = new Text("", size::body, col::cream());
    detail_->setMarginTop(10);
    run_ = new Text("", size::body, col::amber(), Face::SemiBold);
    run_->setMarginTop(16);
    bar_ = new ProgressBar();
    bar_->setHeight(14);
    bar_->setMarginTop(10);
    stopRow_ = new Row("scan-stop", tr("studio.usb.stop_row"), tr("studio.usb.stop_row_sub"), nullptr, 88);
    stopRow_->setMarginTop(18);
    stopRow_->setOnActivate([this] { stopRun(); });
    actionRow_ = new Row("usb", "", "", nullptr, 76);
    actionRow_->setMarginTop(18);
    actionRow_->setOnActivate([this] { primary(); });
    auto* rules = new Text(tr("studio.usb.rules"), size::small, col::muted());
    rules->setMarginTop(18);
    col->addView(state_);
    col->addView(detail_);
    col->addView(run_);
    col->addView(bar_);
    col->addView(actionRow_);
    col->addView(stopRow_);
    col->addView(rules);
    body_->addView(col);
    // Every button stops a run; outside a run A and Y do what the hints say.
    action(brls::BUTTON_A, "A", tr("studio.usb.hint_a"), [this] {
      if (running()) stopRun();
      else primary();
    });
    action(brls::BUTTON_Y, "Y", tr("studio.usb.disconnect"), [this] {
      if (running()) stopRun();
      else studioRunner().disconnect();
    });
    for (auto b : {brls::BUTTON_X, brls::BUTTON_LB, brls::BUTTON_RB, brls::BUTTON_LT, brls::BUTTON_RT, brls::BUTTON_START,
                   brls::BUTTON_BACK})
      root_->registerAction("", b, [this](brls::View*) {
        if (running()) stopRun();
        return true;
      }, true);
    action(brls::BUTTON_B, "B", tr("app.nav.back"), [this] {
      if (running()) {
        stopRun();
        return;
      }
      back();
    });
    startTicker();
    tickFn() = [this] {
      if (++ticks_ % 5 == 0) poll();
    };
    poll();
  }

 private:
  bool running() const { return snap_.running; }
  // Never empty: an empty note lets the header cut the title short.
  std::string layoutNote() const {
    return tr("studio.layout.current", {{"layout", layout_ ? layout_->name(ctx().locale) : "-"}});
  }

  sc::RunSummary summary() const {
    return {entry_.id, checked_.hash, checked_.parsed.stats.lines, checked_.program.durationMs,
            layout_ ? layout_->id() : "", entry_.builtIn};
  }

  void stopRun() {
    studioRunner().stop();
    poll();
  }

  void primary() {
    if (running()) return;
    auto& r = studioRunner();
    switch (snap_.usb.state) {
      case app::UsbState::Closed:
      case app::UsbState::Busy:
      case app::UsbState::Error: r.connect(); break;
      case app::UsbState::Ready: askToRun(); break;
      default: break;
    }
  }

  void askToRun() {
    if (!layout_ || checked_.errors || checked_.program.steps.empty()) {
      message(tr("studio.fix_first", {{"count", std::to_string(checked_.errors)}}));
      return;
    }
    if (!ctx().simulated.count(simulatedKey(checked_.hash, layout_->id()))) {
      message(tr("studio.usb.simulate_first"));
      return;
    }
    bool lab = app::isSafeLab(entry_, checked_.parsed);
    auto confirmRun = [this, lab] {
      std::string body = tr("studio.usb.confirm_body", {{"name", entry_.titleIn(ctx().locale)},
                                                        {"lines", std::to_string(checked_.parsed.stats.lines)},
                                                        {"seconds", seconds(checked_.program.durationMs)},
                                                        {"layout", layout_->name(ctx().locale)}});
      body += "\n\n" + tr(lab ? "studio.usb.confirm_lab" : "studio.usb.confirm_custom");
      confirmCancelFirst(tr("studio.usb.confirm_title"), body, tr("studio.usb.confirm_yes"), tr("hints.cancel"), [this] {
        auto s = summary();
        auto& r = studioRunner();
        // The permit is made here, when the user accepts, and is good for this run only.
        if (!r.start(checked_.program, r.confirm(s), s)) message(tr("studio.usb.not_started"));
        poll();
      });
    };
    if (!lab && ctx().settings.scriptIntro < app::kScriptIntroVersion) {
      confirmCancelFirst(tr("studio.usb.intro_title"), tr("studio.usb.intro_body"), tr("studio.usb.intro_yes"), tr("hints.cancel"),
                         [confirmRun] {
                           ctx().settings.scriptIntro = app::kScriptIntroVersion;
                           persistSettings();
                           confirmRun();
                         });
      return;
    }
    confirmRun();
  }

  void poll() {
    snap_ = studioRunner().snapshot();
    // HOME or a system screen: the stop button cannot be pressed, so the run stops. The
    // runner thread checks this too (decision 0030); this is the second path.
    if (snap_.running && !ctx().svc->inFocus()) studioRunner().stop(sc::StopReason::FocusLost);
    std::string st = app::usbStateId(snap_.usb.state);
    state_->setText(tr("studio.usb.state." + st));
    std::string d = tr("studio.usb.state_about." + st);
    if (!snap_.usb.detail.empty()) d += "\n" + tr(snap_.usb.detail);
    if (!snap_.usb.code.empty()) d += "\n" + tr("studio.usb.code", {{"code", snap_.usb.code}});
    if (snap_.usb.enumerationMs >= 0) d += "\n" + tr("studio.usb.enumerated", {{"ms", std::to_string(snap_.usb.enumerationMs)}});
    detail_->setText(d);
    if (snap_.running) {
      run_->setText(tr("studio.usb.running", {{"line", std::to_string(snap_.line)},
                                               {"seconds", seconds(snap_.elapsedMs)},
                                               {"total", seconds(checked_.program.durationMs)}}));
      setHeaderNote(tr("studio.usb.any_button"));
    } else if (snap_.size) {
      std::string end = snap_.player == sc::PlayerState::Finished ? tr("studio.usb.finished")
                                                                   : tr("script.stop." + std::string(sc::stopReasonId(snap_.reason)));
      run_->setText(end + "  " + tr(snap_.keyDown ? "studio.usb.key_down" : "studio.usb.released"));
      setHeaderNote(layoutNote());
    } else {
      run_->setText(tr("studio.usb.script", {{"name", entry_.titleIn(ctx().locale)},
                                              {"layout", layout_ ? layout_->name(ctx().locale) : "-"}}));
      setHeaderNote(layoutNote());
    }
    bar_->setProgress(snap_.size ? static_cast<float>(snap_.position) / static_cast<float>(snap_.size) : 0.f);
    stopRow_->setVisibility(snap_.running ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
    actionRow_->setVisibility(snap_.running ? brls::Visibility::GONE : brls::Visibility::VISIBLE);
    bool ready = snap_.usb.state == app::UsbState::Ready;
    actionRow_->setTitle(tr(ready ? "studio.usb.action_run" : "studio.usb.action_connect"));
    actionRow_->setSubtitle(tr(ready ? "studio.usb.action_run_sub" : "studio.usb.action_connect_sub"));
    // Move the focus only while nothing is shown above this screen (#92).
    if (snap_.running != wasRunning_ && !covered()) {
      brls::Application::giveFocus(snap_.running ? static_cast<brls::View*>(stopRow_) : actionRow_);
      wasRunning_ = snap_.running;
    }
  }

  app::ScriptEntry entry_;
  const sc::Layout* layout_ = nullptr;
  Checked checked_;
  app::ScriptRunner::Snapshot snap_;
  bool wasRunning_ = false;
  unsigned ticks_ = 0;
  Text *state_ = nullptr, *detail_ = nullptr, *run_ = nullptr;
  ProgressBar* bar_ = nullptr;
  Row *stopRow_ = nullptr, *actionRow_ = nullptr;
};

void pushScript(const app::ScriptEntry& entry) { brls::Application::pushActivity(new ScriptScreen(entry)); }
void pushSimulate(const app::ScriptEntry& entry, const std::string& text) {
  if (!currentLayout()) return;
  brls::Application::pushActivity(new SimulateScreen(entry, text));
}
void pushUsbRun(const app::ScriptEntry& entry, const std::string& text) {
  brls::Application::pushActivity(new UsbRunScreen(entry, text));
}

}  // namespace

void pushStudio() { brls::Application::pushActivity(new StudioScreen()); }

}  // namespace faina::ui
