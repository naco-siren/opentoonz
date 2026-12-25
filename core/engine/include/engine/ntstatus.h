#pragma once

#include "engine/ntexport.h"

namespace nt {

// What went wrong. The values are the exit codes of the nexttoonz command
// line (doc/nexttoonz_cli.md, section 2), so a tool can return code() as
// its exit code.
enum class Code : int {
  ok              = 0,
  invalidArgument = 2,  // the caller's mistake: a null pointer, a bad value
  badInput        = 3,  // the input: no such file, not in a project, ...
  environment     = 4,  // the machine: no stuff directory, no window system
  internal        = 5,  // a bug, or an exception caught at the boundary
};

// A code and a message (UTF-8). Copyable; the default one is ok.
class NT_ENGINE_API Status final {
public:
  Status() noexcept;
  Status(Code code, const char *message) noexcept;
  Status(const Status &other) noexcept;
  Status &operator=(const Status &other) noexcept;
  ~Status();

  Code code() const noexcept { return m_code; }
  bool ok() const noexcept { return m_code == Code::ok; }
  // never null; empty when ok
  const char *message() const noexcept;

private:
  Code m_code;
  char *m_message;  // owned, null when empty
};

}  // namespace nt
