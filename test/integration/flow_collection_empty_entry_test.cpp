#include "yaml-cpp/yaml.h"  // IWYU pragma: keep

#include <string>

#include "gtest/gtest.h"

namespace YAML {
namespace {

// Entries of a flow collection cannot be empty; only a single trailing comma
// is allowed.
// yaml-test-suite: 9MAG, CTN5
TEST(FlowCollectionEmptyEntryTest, EmptySequenceEntryThrows) {
  EXPECT_THROW(Load("---\n[ , a, b, c ]\n"), ParserException);
  EXPECT_THROW(Load("---\n[ a, b, c, , ]\n"), ParserException);
  EXPECT_THROW(Load("[a, , b]"), ParserException);
  EXPECT_THROW(Load("[,]"), ParserException);
}

TEST(FlowCollectionEmptyEntryTest, EmptyMapEntryThrows) {
  EXPECT_THROW(Load("{ , a: b }"), ParserException);
  EXPECT_THROW(Load("{ a: b, , }"), ParserException);
  EXPECT_THROW(Load("{,}"), ParserException);
}

TEST(FlowCollectionEmptyEntryTest, TrailingCommaIsAllowed) {
  Node node = Load("[ a, b, c, ]");
  ASSERT_TRUE(node.IsSequence());
  EXPECT_EQ(3u, node.size());

  node = Load("{ a: b, c: d, }");
  ASSERT_TRUE(node.IsMap());
  EXPECT_EQ(2u, node.size());

  EXPECT_EQ(0u, Load("[]").size());
  EXPECT_EQ(0u, Load("{}").size());
}

}  // namespace
}  // namespace YAML
