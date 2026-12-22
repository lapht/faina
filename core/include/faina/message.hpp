// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Language-neutral results. The core never produces user-facing sentences:
// it returns identifiers plus named parameters, translated by the CLI/app.

#include <string>
#include <utility>
#include <vector>

namespace faina {

using Params = std::vector<std::pair<std::string, std::string>>;

// Returns the value of a named parameter, or an empty string.
std::string paramValue(const Params& params, const std::string& key);

// An identifier with parameters, e.g. {"error.invalid_cidr", {{"input", "10.0.0.0/33"}}}.
struct Message {
  std::string id;
  Params params;
};

enum class Severity { Info, Low, Medium, High };
const char* severityId(Severity s);  // "info", "low", "medium", "high"

struct Finding {
  std::string id;        // e.g. "telnet_open"; translated as finding.<id>.title / .explain / .fix / .quip
  Severity severity = Severity::Info;
  Params params;         // named placeholders for the translated strings
  std::string lesson;    // lesson identifier in content/lessons/<locale>/<lesson>.md
  std::string target;    // "192.0.2.10:23"
  std::string evidence;  // sanitized proof collected from the network (may be empty)
};

// Minimal expected-like type: either a value or an error message.
template <class T>
class Result {
 public:
  Result(T value) : value_(std::move(value)), ok_(true) {}  // NOLINT(google-explicit-constructor)
  Result(Message error) : error_(std::move(error)), ok_(false) {}  // NOLINT(google-explicit-constructor)
  static Result fail(std::string id, Params params = {}) { return Result(Message{std::move(id), std::move(params)}); }

  bool ok() const { return ok_; }
  explicit operator bool() const { return ok_; }
  const T& value() const& { return value_; }
  T& value() & { return value_; }
  T&& value() && { return std::move(value_); }
  const T& operator*() const { return value_; }
  const T* operator->() const { return &value_; }
  const Message& error() const { return error_; }

 private:
  T value_{};
  Message error_{};
  bool ok_ = false;
};

}  // namespace faina
