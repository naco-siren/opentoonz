// TSha256 (tnzcore, step 11d of doc/nexttoonz_core_noqt.md) against the
// examples of FIPS 180-4 (NIST's "SHA-256" example values): the empty
// message, one block, the 448- and 896-bit messages (two blocks each), and
// a million 'a's; and the same digest whatever the pieces it is fed in.

#include <gtest/gtest.h>

#include "tsha256.h"

#include <string>

namespace {

std::string sha(const std::string &message) {
  TSha256 h;
  h.update(message.data(), message.size());
  return h.finishAsString();
}

}  // namespace

TEST(TSha256, FipsExamples) {
  EXPECT_EQ(sha(""),
            "sha256:e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  EXPECT_EQ(sha("abc"),
            "sha256:ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  EXPECT_EQ(sha("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"),
            "sha256:248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
  EXPECT_EQ(sha("abcdefghbcdefghicdefghijdefghijkefghijklfghijklmghijklmnhijklmno"
                "ijklmnopjklmnopqklmnopqrlmnopqrsmnopqrstnopqrstu"),
            "sha256:cf5b16a778af8380036ce59e7b0492370b249b11e8f07a51afac45037afee9d1");
  EXPECT_EQ(sha(std::string(1000000, 'a')),
            "sha256:cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
}

TEST(TSha256, PiecesDoNotMatter) {
  std::string message;
  for (int i = 0; i < 1000; ++i) message += char('a' + i % 26);
  std::string whole = sha(message);
  for (size_t piece : {1u, 3u, 63u, 64u, 65u, 200u}) {
    TSha256 h;
    for (size_t i = 0; i < message.size(); i += piece)
      h.update(message.data() + i, std::min(piece, message.size() - i));
    EXPECT_EQ(h.finishAsString(), whole) << piece;
  }
}
