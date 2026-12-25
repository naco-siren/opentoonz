#include "engine/ntstatus.h"

#include <cstdlib>
#include <cstring>

namespace nt {

namespace {

char *copyOf(const char *s) noexcept {
  if (!s || !*s) return nullptr;
  std::size_t n = std::strlen(s) + 1;
  char *copy    = static_cast<char *>(std::malloc(n));
  if (copy) std::memcpy(copy, s, n);
  return copy;
}

}  // namespace

Status::Status() noexcept : m_code(Code::ok), m_message(nullptr) {}

Status::Status(Code code, const char *message) noexcept
    : m_code(code), m_message(copyOf(message)) {}

Status::Status(const Status &other) noexcept
    : m_code(other.m_code), m_message(copyOf(other.m_message)) {}

Status &Status::operator=(const Status &other) noexcept {
  if (this != &other) {
    char *message = copyOf(other.m_message);
    std::free(m_message);
    m_message = message;
    m_code    = other.m_code;
  }
  return *this;
}

Status::~Status() { std::free(m_message); }

const char *Status::message() const noexcept {
  return m_message ? m_message : "";
}

}  // namespace nt
