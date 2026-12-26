#include <gtest/gtest.h>

#include "tmetaimage.h"

#include <memory>

// Whoever remembers an image by its address may meet another one there; the
// number is never another image's (known issue 169).
TEST(MetaImage, HasANumberOfItsOwn) {
  auto first                  = std::make_unique<TMetaImage>();
  const unsigned long long id = first->getId();
  const std::unique_ptr<TImage> clone(first->cloneImage());
  EXPECT_NE(static_cast<TMetaImage *>(clone.get())->getId(), id);
  first.reset();
  for (int i = 0; i < 20; ++i) EXPECT_NE(TMetaImage().getId(), id);
}
