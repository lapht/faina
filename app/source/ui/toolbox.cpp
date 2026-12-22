// SPDX-License-Identifier: GPL-3.0-or-later
// Toolbox (the engine's offline tools) and the CTF-style challenges solved with it.
#include <nlohmann/json.hpp>

#include "faina/app/challenges.hpp"
#include "faina/text.hpp"
#include "faina/toolbox.hpp"
#include "ui/app_state.hpp"
#include "ui/screens.hpp"
#include "ui/widgets.hpp"

namespace faina::ui {

namespace {

const std::vector<std::string>& toolIds() {
  static const std::vector<std::string> ids = {"hash", "base64", "hex", "url", "jwt", "subnet"};
  return ids;
}

std::string toolIcon(const std::string& t) {
  if (t == "hash") return "hash";
  if (t == "subnet") return "ports";
  if (t == "jwt") return "tls";
  return "toolbox";
}

// Input may be anything the user typed; output is shown line by line, sanitized.
std::string displayable(const std::string& s) {
  std::string out;
  for (auto line : splitLines(s, 400)) {
    if (!out.empty()) out += "\n";
    out += sanitizeForDisplay(line, 2048);
  }
  return out;
}

bool printable(const std::string& s) { return sanitizeForDisplay(s, s.size() + 1) == s || s.find('\n') != std::string::npos; }

// What a tool shows, and the values the Copy action offers (label, value). Copied
// values are sanitized like everything shown: they end up in the answer keyboard.
struct ToolOutput {
  std::string text;
  std::vector<std::pair<std::string, std::string>> copies;
};

std::string copyable(const std::string& s) { return sanitizeForDisplay(s, 1024); }

ToolOutput run(const std::string& tool, const std::string& input, std::size_t mode) {
  if (input.empty()) return {tr("app.toolbox.empty"), {}};
  auto result = [](const std::string& s) { return ToolOutput{s, {{"", copyable(s)}}}; };
  auto decoded = [&](const Result<std::string>& r) {
    if (!r) return ToolOutput{tr(r.error()), {}};
    if (printable(r.value())) return ToolOutput{displayable(r.value()), {{"", copyable(r.value())}}};
    std::string hex = toolbox::hexEncode(r.value());
    return ToolOutput{tr("app.toolbox.binary", {{"hex", hex}}), {{"", hex}}};
  };
  if (tool == "hash") {
    auto h = toolbox::hash(toolbox::hashAlgorithms()[mode % toolbox::hashAlgorithms().size()], input);
    return h ? result(h.value()) : ToolOutput{tr(h.error()), {}};
  }
  if (tool == "base64") return mode % 2 == 0 ? result(toolbox::base64Encode(input)) : decoded(toolbox::base64Decode(input));
  if (tool == "hex") return mode % 2 == 0 ? result(toolbox::hexEncode(input)) : decoded(toolbox::hexDecode(input));
  if (tool == "url") return mode % 2 == 0 ? result(toolbox::urlEncode(input)) : decoded(toolbox::urlDecode(input));
  if (tool == "jwt") {
    auto j = toolbox::decodeJwt(input);
    if (!j) return {tr(j.error()), {}};
    ToolOutput o;
    o.text = tr("app.toolbox.jwt_result", {{"alg", j.value().algorithm},
                                           {"header", displayable(j.value().headerJson)},
                                           {"payload", displayable(j.value().payloadJson)}});
    for (const auto& n : j.value().notes) o.text += "\n\n" + tr(n);
    // Each claim of the payload on its own, then the whole header and payload.
    // Whole parts as compact one-line JSON (the keyboard takes one line).
    auto compact = [](const std::string& s) {
      auto v = nlohmann::json::parse(s, nullptr, false);
      return v.is_discarded() ? s : v.dump();
    };
    auto payload = nlohmann::json::parse(j.value().payloadJson, nullptr, false);
    if (payload.is_object())
      for (auto it = payload.begin(); it != payload.end(); ++it)
        o.copies.push_back({copyable(it.key()), copyable(it.value().is_string() ? it.value().get<std::string>() : it.value().dump())});
    o.copies.push_back({tr("app.toolbox.field.payload"), copyable(compact(j.value().payloadJson))});
    o.copies.push_back({tr("app.toolbox.field.header"), copyable(compact(j.value().headerJson))});
    return o;
  }
  if (tool == "subnet") {
    auto s = subnetInfo(input);
    if (!s) return {tr(s.error()), {}};
    const SubnetInfo& i = s.value();
    ToolOutput o;
    o.text = tr("app.toolbox.subnet", {{"network", i.cidr.str()},
                                       {"mask", i.mask.str()},
                                       {"broadcast", i.broadcast.str()},
                                       {"first", i.firstHost ? i.firstHost->str() : "-"},
                                       {"last", i.lastHost ? i.lastHost->str() : "-"},
                                       {"usable", std::to_string(i.usableHosts)},
                                       {"scope", tr(std::string("common.scope.") + scopeId(i.scope))}});
    o.copies = {{tr("app.toolbox.field.network"), i.cidr.str()}, {tr("app.toolbox.field.mask"), i.mask.str()},
                {tr("app.toolbox.field.broadcast"), i.broadcast.str()}};
    if (i.firstHost) o.copies.push_back({tr("app.toolbox.field.first"), i.firstHost->str()});
    if (i.lastHost) o.copies.push_back({tr("app.toolbox.field.last"), i.lastHost->str()});
    return o;
  }
  return {};
}

// Copies into Faina's own clipboard (the console keyboard has none) and says how to use it.
void copyValue(const std::string& value) {
  ctx().clipboard = value;
  message(tr("app.toolbox.copied", {{"value", value}}));
}

bool hasModes(const std::string& t) { return t != "jwt" && t != "subnet"; }

std::string modeName(const std::string& tool, std::size_t mode) {
  if (tool == "hash") return toolbox::hashAlgorithms()[mode % toolbox::hashAlgorithms().size()];
  return tr(mode % 2 == 0 ? "app.toolbox.encode" : "app.toolbox.decode");
}

class ToolboxScreen : public Screen {
 public:
  ToolboxScreen() : Screen("toolbox", tr("app.toolbox.title")) {}

 protected:
  void build() override {
    auto* main = new brls::Box(brls::Axis::ROW);
    main->setGrow(1);
    auto* list = new brls::Box(brls::Axis::COLUMN);
    list->setGrow(1);
    list->setPadding(8, 24, 8, size::gutter);
    for (const auto& t : toolIds()) {
      auto* r = new Row(toolIcon(t), tr("app.toolbox.tool." + t), tr("app.toolbox.tool." + t + "_sub"), nullptr, 80);
      r->setOnActivate([t] { pushTool(t); });
      list->addView(r);
    }
    main->addView(scroller(list));
    auto* side = new brls::Box(brls::Axis::COLUMN);
    side->setWidth(360);
    side->setAlignItems(brls::AlignItems::CENTER);
    side->setPadding(8, size::gutter, 0, 0);
    side->addView(bubble(mascotLine("toolbox"), 320));
    auto* m = new Sprite(mascotAtlas(), "smirk", 4);
    m->setMarginTop(24);
    side->addView(m);
    main->addView(side);
    body_->addView(main);
    action(brls::BUTTON_A, "A", tr("app.nav.open"), nullptr);
    action(brls::BUTTON_B, "B", tr("app.nav.back"), [this] { back(); });
  }
};

class ToolScreen : public Screen {
 public:
  ToolScreen(std::string tool, std::string input)
      : Screen(toolIcon(tool), tr("app.toolbox.tool." + tool)), tool_(std::move(tool)), input_(std::move(input)) {
    if (tool_ == "hash") mode_ = 2;  // sha256
    if (!input_.empty() && hasModes(tool_) && tool_ != "hash") mode_ = 1;  // prefilled from a challenge: decode
  }

 protected:
  void build() override {
    auto* box = new brls::Box(brls::Axis::COLUMN);
    box->setPadding(8, size::gutter, 16, size::gutter);
    inputRow_ = new Row("report", tr("app.toolbox.input"), "", nullptr, 80);
    inputRow_->setOnActivate([this] { edit(); });
    box->addView(inputRow_);
    if (hasModes(tool_)) {
      modeRow_ = new Row("settings", "", "", nullptr, 70);
      modeRow_->setOnActivate([this] {
        ++mode_;
        update();
      });
      box->addView(modeRow_);
    }
    auto* h = new Text(tr("app.toolbox.output"), size::body, col::amber(), Face::ExtraBold);
    h->setMarginTop(12);
    box->addView(h);
    output_ = new Text("", size::body, col::cream(), Face::Mono);
    output_->setMarginTop(6);
    box->addView(output_);
    copyRow_ = new Row("report", tr("app.toolbox.copy_row"), tr("app.toolbox.copy_row_sub"), new KeyCap("X"), 70);
    copyRow_->setMarginTop(16);
    copyRow_->setOnActivate([this] { copy(); });
    box->addView(copyRow_);
    body_->addView(scroller(box));
    action(brls::BUTTON_A, "A", tr("app.nav.edit"), nullptr);
    action(brls::BUTTON_X, "X", tr("app.nav.copy"), [this] { copy(); });
    action(brls::BUTTON_B, "B", tr("app.nav.back"), [this] { back(); });
    update();
  }

 private:
  void edit() {
    brls::Application::getImeManager()->openForText(
        [this](std::string text) {
          input_ = text;
          update();
        },
        tr("app.toolbox.input"), tr("app.toolbox.tool." + tool_ + "_sub"), 4096, input_);
  }

  void copy() {
    if (out_.copies.empty()) {
      message(tr("app.toolbox.nothing_to_copy"));
      return;
    }
    if (out_.copies.size() == 1) {
      copyValue(out_.copies.front().second);
      return;
    }
    std::vector<std::pair<std::string, std::function<void()>>> options;
    for (const auto& c : out_.copies) {
      std::string v = c.second;
      std::string shown = v.size() > 48 ? v.substr(0, 45) + "..." : v;
      options.push_back({c.first + ": " + shown, [v] { copyValue(v); }});
    }
    choose(tr("app.toolbox.copy_which"), std::move(options));
  }

  void update() {
    inputRow_->setSubtitle(input_.empty() ? tr("app.toolbox.empty") : sanitizeForDisplay(input_, 160));
    if (modeRow_) modeRow_->setTitle(tool_ == "hash" ? tr("app.toolbox.algorithm", {{"name", modeName(tool_, mode_)}})
                                                     : tr("app.toolbox.mode", {{"mode", modeName(tool_, mode_)}}));
    out_ = run(tool_, input_, mode_);
    output_->setText(out_.text);
    copyRow_->setVisibility(out_.copies.empty() ? brls::Visibility::GONE : brls::Visibility::VISIBLE);
  }

  std::string tool_, input_;
  std::size_t mode_ = 0;
  Row *inputRow_ = nullptr, *modeRow_ = nullptr;
  Text* output_ = nullptr;
  Row* copyRow_ = nullptr;
  ToolOutput out_;
};

// ---- challenges -------------------------------------------------------------------------

std::vector<app::Challenge>& challenges() {
  static std::vector<app::Challenge> list;
  if (list.empty()) {
    auto r = app::loadChallenges(ctx().res + "challenges");
    if (r) list = r.value();
  }
  return list;
}

const app::Challenge* findChallenge(const std::string& id) {
  for (const auto& c : challenges())
    if (c.id == id) return &c;
  return nullptr;
}

std::string challengeStatus(const std::string& id) {
  return tr(ctx().progress.challengesSolved.count(id) ? "app.challenges.solved" : "app.challenges.open") + "  ·  " +
         tr("app.challenges.tool", {{"tool", tr("app.toolbox.tool." + findChallenge(id)->tool)}});
}

class ChallengesScreen : public Screen {
 public:
  ChallengesScreen() : Screen("ctf", tr("app.challenges.title")) {}
  void willAppear(bool reset) override {
    Screen::willAppear(reset);
    refresh();
  }

 protected:
  void build() override {
    auto* main = new brls::Box(brls::Axis::ROW);
    main->setGrow(1);
    auto* list = new brls::Box(brls::Axis::COLUMN);
    list->setGrow(1);
    list->setPadding(8, 24, 8, size::gutter);
    for (const auto& c : challenges()) {
      auto* r = new Row("ctf", tr("challenge." + c.id + ".title"), challengeStatus(c.id), nullptr, 80);
      r->setOnActivate([id = c.id] { pushChallenge(id); });
      list->addView(r);
      rows_.push_back({c.id, r});
    }
    main->addView(scroller(list));
    auto* side = new brls::Box(brls::Axis::COLUMN);
    side->setWidth(360);
    side->setAlignItems(brls::AlignItems::CENTER);
    side->setPadding(8, size::gutter, 0, 0);
    side->addView(bubble(mascotLine("challenge"), 320));
    auto* m = new Sprite(mascotAtlas(), "smirk", 4);
    m->setMarginTop(24);
    side->addView(m);
    main->addView(side);
    body_->addView(main);
    action(brls::BUTTON_A, "A", tr("app.nav.open"), nullptr);
    action(brls::BUTTON_B, "B", tr("app.nav.back"), [this] { back(); });
    refresh();
  }
  void resumed() override { refresh(); }  // "Solved" as soon as you come back

 private:
  void refresh() {
    std::size_t solved = 0;
    for (auto& r : rows_) {
      r.second->setSubtitle(challengeStatus(r.first));
      r.second->setRight(ctx().progress.challengesSolved.count(r.first) ? toneChip("ok", true) : nullptr);
      solved += ctx().progress.challengesSolved.count(r.first);
    }
    if (hints_)
      hints_->setNote(tr("app.challenges.progress", {{"solved", std::to_string(solved)}, {"total", std::to_string(rows_.size())}}));
  }
  std::vector<std::pair<std::string, Row*>> rows_;
};

class ChallengeScreen : public Screen {
 public:
  explicit ChallengeScreen(app::Challenge c) : Screen("ctf", tr("challenge." + c.id + ".title")), c_(std::move(c)) {}

 protected:
  void build() override {
    auto* main = new brls::Box(brls::Axis::ROW);
    main->setGrow(1);
    main->setShrink(1);
    auto* box = new brls::Box(brls::Axis::COLUMN);
    box->setPadding(8, 24, 16, size::gutter);
    auto* story = new Text(tr("challenge." + c_.id + ".story"), size::body, col::cream());
    story->setFocusable(true);
    story->setHideHighlight(true);
    box->addView(story);
    auto* h = new Text(tr("app.challenges.inputs"), size::body, col::amber(), Face::ExtraBold);
    h->setMarginTop(14);
    box->addView(h);
    for (const auto& i : c_.inputs) {
      auto* t = new Text(sanitizeForDisplay(i, 1024), size::small + 2, col::cream(), Face::Mono);
      t->setMarginTop(4);
      box->addView(t);
    }
    auto* hh = new Text(tr("app.challenges.hint"), size::body, col::amber(), Face::ExtraBold);
    hh->setMarginTop(14);
    box->addView(hh);
    box->addView(new Text(tr("challenge." + c_.id + ".hint"), size::body, col::muted()));
    main->addView(scroller(box));

    auto* side = new brls::Box(brls::Axis::COLUMN);
    side->setWidth(400);
    side->setPadding(8, size::gutter, 0, 0);
    auto* tool = new Row(toolIcon(c_.tool), tr("app.nav.use_tool"), tr("app.toolbox.tool." + c_.tool), nullptr, 76);
    tool->setOnActivate([this] { pushTool(c_.tool, c_.inputs.empty() ? std::string() : c_.inputs.front()); });
    side->addView(tool);
    answer_ = new Row("ctf", tr("app.nav.enter_answer"), "", nullptr, 76);
    answer_->setOnActivate([this] { ask(); });
    side->addView(answer_);
    showClipboard();
    result_ = new brls::Box(brls::Axis::COLUMN);
    result_->setMarginTop(12);
    side->addView(result_);
    if (ctx().progress.challengesSolved.count(c_.id)) result_->addView(toneChip("ok", true));
    main->addView(side);
    body_->addView(main);
    action(brls::BUTTON_X, "X", tr("app.nav.use_tool"), [this] { pushTool(c_.tool, c_.inputs.empty() ? std::string() : c_.inputs.front()); });
    action(brls::BUTTON_Y, "Y", tr("app.nav.enter_answer"), [this] { ask(); });
    action(brls::BUTTON_B, "B", tr("app.nav.back"), [this] { back(); });
  }

 private:
  void resumed() override { showClipboard(); }  // back from the tool, maybe with a copied value

  // The answer keyboard opens with what was copied in a tool, ready to confirm or edit.
  void showClipboard() {
    const std::string& c = ctx().clipboard;
    answer_->setSubtitle(c.empty() ? tr("app.challenges.copy_hint")
                                   : tr("app.challenges.pasted", {{"value", c.size() > 24 ? c.substr(0, 21) + "..." : c}}));
  }
  void ask() {
    brls::Application::getImeManager()->openForText([this](std::string text) { check(text); }, tr("app.challenges.answer_header"),
                                                     tr("challenge." + c_.id + ".title"), 128,
                                                     ctx().clipboard.size() <= 128 ? ctx().clipboard : std::string());
  }
  void check(const std::string& text) {
    bool ok = app::checkAnswer(c_, text);
    result_->clearViews();
    auto* t = new Text(tr(ok ? "app.challenges.right" : "app.challenges.wrong"), size::body, ok ? col::mint() : col::coral(),
                       Face::ExtraBold);
    result_->addView(t);
    if (ok && ctx().progress.challengesSolved.insert(c_.id).second) persistProgress();
  }
  app::Challenge c_;
  brls::Box* result_ = nullptr;
  Row* answer_ = nullptr;
};

}  // namespace

void pushToolbox() { brls::Application::pushActivity(new ToolboxScreen()); }
void pushTool(const std::string& tool, const std::string& input) { brls::Application::pushActivity(new ToolScreen(tool, input)); }
void pushChallenges() { brls::Application::pushActivity(new ChallengesScreen()); }
void pushChallenge(const std::string& id) {
  if (const app::Challenge* c = findChallenge(id)) brls::Application::pushActivity(new ChallengeScreen(*c));
}

}  // namespace faina::ui
