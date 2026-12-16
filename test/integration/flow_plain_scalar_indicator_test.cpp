#include "yaml-cpp/yaml.h"  // IWYU pragma: keep

#include <string>

#include "gtest/gtest.h"

namespace YAML {
namespace {

// "?" is only an indicator when followed by whitespace, so inside flow
// collections it may start or appear in a plain scalar.
// yaml-test-suite: HM87, 652Z, JR7V
TEST(FlowPlainScalarIndicatorTest, QuestionMarkStartsPlainScalar) {
  Node node = Load("[?x]");
  ASSERT_TRUE(node.IsSequence());
  EXPECT_EQ("?x", node[0].as<std::string>());

  node = Load("{ ?foo: bar,\nbar: 42\n}");
  ASSERT_TRUE(node.IsMap());
  EXPECT_EQ("bar", node["?foo"].as<std::string>());
  EXPECT_EQ(42, node["bar"].as<int>());
}

TEST(FlowPlainScalarIndicatorTest, QuestionMarkInsidePlainScalar) {
  Node node = Load(
      "- a?string\n"
      "- another ? string\n"
      "- key: value?\n"
      "- [a?string]\n"
      "- [another ? string]\n"
      "- {key: value? }\n"
      "- {key: value?}\n"
      "- {key?: value }\n");
  ASSERT_TRUE(node.IsSequence());
  ASSERT_EQ(8u, node.size());
  EXPECT_EQ("a?string", node[0].as<std::string>());
  EXPECT_EQ("another ? string", node[1].as<std::string>());
  EXPECT_EQ("value?", node[2]["key"].as<std::string>());
  EXPECT_EQ("a?string", node[3][0].as<std::string>());
  EXPECT_EQ("another ? string", node[4][0].as<std::string>());
  EXPECT_EQ("value?", node[5]["key"].as<std::string>());
  EXPECT_EQ("value?", node[6]["key"].as<std::string>());
  EXPECT_EQ("value", node[7]["key?"].as<std::string>());
}

// A "-" followed by a flow indicator cannot start a plain scalar.
// yaml-test-suite: YJV2, G5U8
TEST(FlowPlainScalarIndicatorTest, LoneDashInFlowSequenceThrows) {
  EXPECT_THROW(Load("[-]"), ParserException);
  EXPECT_THROW(Load("---\n- [-, -]\n"), ParserException);
}

TEST(FlowPlainScalarIndicatorTest, DashFollowedBySafeCharIsPlainScalar) {
  Node node = Load("[-a, -1, a-b]");
  ASSERT_TRUE(node.IsSequence());
  EXPECT_EQ("-a", node[0].as<std::string>());
  EXPECT_EQ(-1, node[1].as<int>());
  EXPECT_EQ("a-b", node[2].as<std::string>());
}

TEST(FlowPlainScalarIndicatorTest, EmitterRoundTrip) {
  Emitter out;
  out << Flow << BeginSeq << "?x" << "a?b" << "-" << EndSeq;
  Node node = Load(out.c_str());
  ASSERT_TRUE(node.IsSequence());
  EXPECT_EQ("?x", node[0].as<std::string>());
  EXPECT_EQ("a?b", node[1].as<std::string>());
  EXPECT_EQ("-", node[2].as<std::string>());
}

}  // namespace
}  // namespace YAML
