#include "yaml-cpp/yaml.h"  // IWYU pragma: keep

#include <sstream>
#include <string>

#include "gtest/gtest.h"

namespace YAML {
namespace {
class FailingStreamBuf : public std::stringbuf {
 public:
  explicit FailingStreamBuf(const std::string& input)
      : std::stringbuf(input), first_read_(true) {}

 protected:
  std::streamsize xsgetn(char* output, std::streamsize count) override {
    if (first_read_) {
      first_read_ = false;
      return std::stringbuf::xsgetn(output, count > 32 ? 32 : count);
    }
    throw std::ios_base::failure("simulated read failure");
  }

 private:
  bool first_read_;
};

// Fails on the very first read, which the buffer above cannot do: it serves 32
// bytes before throwing, so Stream's constructor completes and the failure is
// raised later, during scanning.  Stream's constructor ends in ReadAheadTo(0),
// so a buffer that throws immediately makes the failure escape the constructor
// itself - a different path, and the one that used to leak the prefetch buffer
// because ~Stream cannot run for an object that was never constructed.
class ImmediatelyFailingStreamBuf : public std::stringbuf {
 public:
  ImmediatelyFailingStreamBuf() : std::stringbuf(std::string()) {}

 protected:
  std::streamsize xsgetn(char*, std::streamsize) override {
    throw std::ios_base::failure("simulated read failure");
  }
};

TEST(LoadNodeTest, Reassign) {
  Node node = Load("foo");
  node = Node();
  EXPECT_TRUE(node.IsNull());
}

TEST(LoadNodeTest, RejectsFailedInputStream) {
  std::istringstream stream("key: value");
  stream.setstate(std::ios_base::failbit);
  EXPECT_THROW(Load(stream), BadStream);
}

TEST(LoadNodeTest, RejectsBadInputStream) {
  std::istringstream stream("key: value");
  stream.setstate(std::ios_base::badbit);
  EXPECT_THROW(Load(stream), BadStream);
}

TEST(LoadNodeTest, LoadAllRejectsFailedInputStream) {
  std::istringstream stream("---\nfirst\n---\nsecond\n");
  stream.setstate(std::ios_base::failbit);
  EXPECT_THROW(LoadAll(stream), BadStream);
}

TEST(LoadNodeTest, RejectsInputStreamFailureWhileReading) {
  FailingStreamBuf buffer("value: " + std::string(128, 'a'));
  std::istream stream(&buffer);
  EXPECT_THROW(Load(stream), BadStream);
}

TEST(LoadNodeTest, RejectsInputStreamFailureOnFirstRead) {
  ImmediatelyFailingStreamBuf buffer;
  std::istream stream(&buffer);
  EXPECT_THROW(Load(stream), BadStream);
}

TEST(LoadNodeTest, EmptyInputStreamRemainsNull) {
  std::istringstream stream;
  EXPECT_TRUE(Load(stream).IsNull());
}

TEST(LoadNodeTest, EofInputStreamRemainsNull) {
  std::istringstream stream;
  stream.setstate(std::ios_base::eofbit);
  EXPECT_TRUE(Load(stream).IsNull());
}

TEST(LoadNodeTest, FallbackValues) {
  Node node = Load("foo: bar\nx: 2");
  EXPECT_EQ("bar", node["foo"].as<std::string>());
  EXPECT_EQ("bar", node["foo"].as<std::string>("hello"));
  EXPECT_EQ("hello", node["baz"].as<std::string>("hello"));
  EXPECT_EQ(2, node["x"].as<int>());
  EXPECT_EQ(2, node["x"].as<int>(5));
  EXPECT_EQ(5, node["y"].as<int>(5));
}

TEST(LoadNodeTest, NumericConversion) {
  EXPECT_EQ(1.5f, Load("1.5").as<float>());
  EXPECT_EQ(1.5, Load("1.5").as<double>());
  EXPECT_THROW(Load("1.5").as<int>(), TypedBadConversion<int>);
  EXPECT_EQ(1, Load("1").as<int>());
  EXPECT_EQ(1.0f, Load("1").as<float>());
  EXPECT_NE(Load(".nan").as<float>(), Load(".nan").as<float>());
  EXPECT_EQ(std::numeric_limits<float>::infinity(), Load(".inf").as<float>());
  EXPECT_EQ(-std::numeric_limits<float>::infinity(), Load("-.inf").as<float>());
  EXPECT_EQ(21, Load("0x15").as<int>());
  EXPECT_EQ(13, Load("015").as<int>());
  EXPECT_EQ(-128, +Load("-128").as<int8_t>());
  EXPECT_EQ(127, +Load("127").as<int8_t>());
  EXPECT_THROW(Load("128").as<int8_t>(), TypedBadConversion<signed char>);
  EXPECT_EQ(255, +Load("255").as<uint8_t>());
  EXPECT_THROW(Load("256").as<uint8_t>(), TypedBadConversion<unsigned char>);
  // test as<char>/as<uint8_t> with ‘a’,"ab",'1',"127"
  EXPECT_EQ('a', Load("a").as<char>());
  EXPECT_THROW(Load("ab").as<char>(), TypedBadConversion<char>);
  EXPECT_EQ('1', Load("1").as<char>());
  EXPECT_THROW(Load("127").as<char>(), TypedBadConversion<char>);
  EXPECT_THROW(Load("a").as<uint8_t>(), TypedBadConversion<unsigned char>);
  EXPECT_THROW(Load("ab").as<uint8_t>(), TypedBadConversion<unsigned char>);
  EXPECT_EQ(1, +Load("1").as<uint8_t>());
  // Throw exception: convert a negative number to an unsigned number.
  EXPECT_THROW(Load("-128").as<unsigned>(), TypedBadConversion<unsigned int>);
  EXPECT_THROW(Load("-128").as<unsigned short>(), TypedBadConversion<unsigned short>);
  EXPECT_THROW(Load("-128").as<unsigned long>(), TypedBadConversion<unsigned long>);
  EXPECT_THROW(Load("-128").as<unsigned long long>(), TypedBadConversion<unsigned long long>);
  EXPECT_THROW(Load("-128").as<uint8_t>(), TypedBadConversion<unsigned char>);
}

TEST(LoadNodeTest, Binary) {
  Node node = Load(
      "[!!binary \"SGVsbG8sIFdvcmxkIQ==\", !!binary "
      "\"TWFuIGlzIGRpc3Rpbmd1aXNoZWQsIG5vdCBvbmx5IGJ5IGhpcyByZWFzb24sIGJ1dCBieS"
      "B0aGlzIHNpbmd1bGFyIHBhc3Npb24gZnJvbSBvdGhlciBhbmltYWxzLCB3aGljaCBpcyBhIG"
      "x1c3Qgb2YgdGhlIG1pbmQsIHRoYXQgYnkgYSBwZXJzZXZlcmFuY2Ugb2YgZGVsaWdodCBpbi"
      "B0aGUgY29udGludWVkIGFuZCBpbmRlZmF0aWdhYmxlIGdlbmVyYXRpb24gb2Yga25vd2xlZG"
      "dlLCBleGNlZWRzIHRoZSBzaG9ydCB2ZWhlbWVuY2Ugb2YgYW55IGNhcm5hbCBwbGVhc3VyZS"
      "4K\"]");
  EXPECT_EQ(Binary(reinterpret_cast<const unsigned char*>("Hello, World!"), 13),
            node[0].as<Binary>());
  EXPECT_EQ(Binary(reinterpret_cast<const unsigned char*>(
                       "Man is distinguished, not only by his reason, "
                       "but by this singular passion from other "
                       "animals, which is a lust of the mind, that by "
                       "a perseverance of delight in the continued and "
                       "indefatigable generation of knowledge, exceeds "
                       "the short vehemence of any carnal pleasure.\n"),
                   270),
            node[1].as<Binary>());
}

TEST(LoadNodeTest, BinaryWithWhitespaces) {
  Node node = Load(
      "binaryText: !binary |-\n"
      "  TWFuIGlzIGRpc3Rpbmd1aXNoZWQsIG5vdCBvbmx5IGJ5IGhpcyByZWFzb24sIGJ1dCBieS\n"
      "  B0aGlzIHNpbmd1bGFyIHBhc3Npb24gZnJvbSBvdGhlciBhbmltYWxzLCB3aGljaCBpcyBhIG\n"
      "  x1c3Qgb2YgdGhlIG1pbmQsIHRoYXQgYnkgYSBwZXJzZXZlcmFuY2Ugb2YgZGVsaWdodCBpbi\n"
      "  B0aGUgY29udGludWVkIGFuZCBpbmRlZmF0aWdhYmxlIGdlbmVyYXRpb24gb2Yga25vd2xlZG\n"
      "  dlLCBleGNlZWRzIHRoZSBzaG9ydCB2ZWhlbWVuY2Ugb2YgYW55IGNhcm5hbCBwbGVhc3VyZS\n"
      "  4K");
  EXPECT_EQ(Binary(reinterpret_cast<const unsigned char*>(
                       "Man is distinguished, not only by his reason, "
                       "but by this singular passion from other "
                       "animals, which is a lust of the mind, that by "
                       "a perseverance of delight in the continued and "
                       "indefatigable generation of knowledge, exceeds "
                       "the short vehemence of any carnal pleasure.\n"),
                   270),
            node["binaryText"].as<Binary>());
}

TEST(LoadNodeTest, IterateSequence) {
  Node node = Load("[1, 3, 5, 7]");
  int seq[] = {1, 3, 5, 7};
  int i = 0;
  for (const_iterator it = node.begin(); it != node.end(); ++it) {
    EXPECT_TRUE(i < 4);
    int x = seq[i++];
    EXPECT_EQ(x, it->as<int>());
  }
  EXPECT_EQ(4, i);
}

TEST(LoadNodeTest, IterateMap) {
  Node node = Load("{a: A, b: B, c: C}");
  int i = 0;
  for (const_iterator it = node.begin(); it != node.end(); ++it) {
    EXPECT_TRUE(i < 3);
    i++;
    EXPECT_EQ(it->second.as<char>(), it->first.as<char>() + 'A' - 'a');
  }
  EXPECT_EQ(3, i);
}

#ifdef BOOST_FOREACH
TEST(LoadNodeTest, ForEach) {
  Node node = Load("[1, 3, 5, 7]");
  int seq[] = {1, 3, 5, 7};
  int i = 0;
  BOOST_FOREACH (const Node& item, node) {
    int x = seq[i++];
    EXPECT_EQ(x, item.as<int>());
  }
}

TEST(LoadNodeTest, ForEachMap) {
  Node node = Load("{a: A, b: B, c: C}");
  BOOST_FOREACH (const const_iterator::value_type& p, node) {
    EXPECT_EQ(p.second.as<char>(), p.first.as<char>() + 'A' - 'a');
  }
}
#endif

TEST(LoadNodeTest, CloneScalar) {
  Node node = Load("!foo monkey");
  Node clone = Clone(node);
  EXPECT_FALSE(clone == node);
  EXPECT_EQ(clone.as<std::string>(), node.as<std::string>());
  EXPECT_EQ(clone.Tag(), node.Tag());
}

TEST(LoadNodeTest, CloneSeq) {
  Node node = Load("[1, 3, 5, 7]");
  Node clone = Clone(node);
  EXPECT_FALSE(clone == node);
  EXPECT_EQ(NodeType::Sequence, clone.Type());
  EXPECT_EQ(clone.size(), node.size());
  for (std::size_t i = 0; i < node.size(); i++) {
    EXPECT_EQ(clone[i].as<int>(), node[i].as<int>());
  }
}

TEST(LoadNodeTest, CloneMap) {
  Node node = Load("{foo: bar}");
  Node clone = Clone(node);
  EXPECT_FALSE(clone == node);
  EXPECT_EQ(NodeType::Map, clone.Type());
  EXPECT_EQ(clone.size(), node.size());
  EXPECT_EQ(clone["foo"].as<std::string>(), node["foo"].as<std::string>());
}

TEST(LoadNodeTest, CloneAlias) {
  Node node = Load("&foo [*foo]");
  Node clone = Clone(node);
  EXPECT_FALSE(clone == node);
  EXPECT_EQ(NodeType::Sequence, clone.Type());
  EXPECT_EQ(clone.size(), node.size());
  EXPECT_EQ(clone[0], clone);
}

TEST(LoadNodeTest, ForceInsertIntoMap) {
  Node node;
  node["a"] = "b";
  node.force_insert("x", "y");
  node.force_insert("a", 5);
  EXPECT_EQ(3, node.size());
  EXPECT_EQ(NodeType::Map, node.Type());
  bool ab = false;
  bool a5 = false;
  bool xy = false;
  for (const_iterator it = node.begin(); it != node.end(); ++it) {
    if (it->first.as<std::string>() == "a") {
      if (it->second.as<std::string>() == "b")
        ab = true;
      else if (it->second.as<std::string>() == "5")
        a5 = true;
    } else if (it->first.as<std::string>() == "x" &&
               it->second.as<std::string>() == "y")
      xy = true;
  }
  EXPECT_TRUE(ab);
  EXPECT_TRUE(a5);
  EXPECT_TRUE(xy);
}

TEST(LoadNodeTest, ResetNode) {
  Node node = Load("[1, 2, 3]");
  EXPECT_TRUE(!node.IsNull());
  Node other = node;
  node.reset();
  EXPECT_TRUE(node.IsNull());
  EXPECT_TRUE(!other.IsNull());
  node.reset(other);
  EXPECT_TRUE(!node.IsNull());
  EXPECT_EQ(node, other);
}

TEST(LoadNodeTest, EmptyString) {
  Node node = Load("\"\"");
  EXPECT_TRUE(!node.IsNull());
}

TEST(LoadNodeTest, DereferenceIteratorError) {
  Node node = Load("[{a: b}, 1, 2]");
  EXPECT_THROW(node.begin()->first.as<int>(), InvalidNode);
  EXPECT_EQ(true, (*node.begin()).IsMap());
  EXPECT_EQ(true, node.begin()->IsMap());
  EXPECT_THROW((*node.begin()->begin()).Type(), InvalidNode);
  EXPECT_THROW(node.begin()->begin()->Type(), InvalidNode);
}

TEST(NodeTest, ParseNodeStyle) {
  EXPECT_EQ(EmitterStyle::Flow, Load("[1, 2, 3]").Style());
  EXPECT_EQ(EmitterStyle::Flow, Load("{foo: bar}").Style());
  EXPECT_EQ(EmitterStyle::Block, Load("- foo\n- bar").Style());
  EXPECT_EQ(EmitterStyle::Block, Load("foo: bar").Style());
}

struct ParserExceptionTestCase {
  std::string name;
  std::string input;
  std::string expected_exception;
};

TEST(NodeTest, IncompleteJson) {
  std::vector<ParserExceptionTestCase> tests = {
      {"JSON map without value", "{\"access\"", ErrorMsg::END_OF_MAP_FLOW},
      {"JSON map with colon but no value", "{\"access\":",
       ErrorMsg::END_OF_MAP_FLOW},
      {"JSON map with unclosed value quote", "{\"access\":\"",
       ErrorMsg::END_OF_MAP_FLOW},
      {"JSON map without end brace", "{\"access\":\"abc\"",
       ErrorMsg::END_OF_MAP_FLOW},
  };
  for (const ParserExceptionTestCase& test : tests) {
    try {
      Load(test.input);
      FAIL() << "Expected exception " << test.expected_exception << " for "
             << test.name << ", input: " << test.input;
    } catch (const ParserException& e) {
      EXPECT_EQ(test.expected_exception, e.msg);
    }
  }
}

struct SingleNodeTestCase {
  std::string input;
  NodeType::value nodeType;
  int nodeSize;
  std::string expected_content;
};

TEST(NodeTest, SpecialFlow) {
  std::vector<SingleNodeTestCase> tests = {
      {"[:]", NodeType::Sequence, 1, "[{~: ~}]"},
      {"[a:]", NodeType::Sequence, 1, "[{a: ~}]"},
      {"[:a]", NodeType::Sequence, 1, "[:a]"},
      {"[,]", NodeType::Sequence, 1, "[~]"},
      {"[a:,]", NodeType::Sequence, 1, "[{a: ~}]"},
      {"{:}", NodeType::Map, 1, "{~: ~}"},
      {"{a:}", NodeType::Map, 1, "{a: ~}"},
      {"{:a}", NodeType::Map, 1, "{:a: ~}"},
      {"{,}", NodeType::Map, 1, "{~: ~}"},
      {"{a:,}", NodeType::Map, 1, "{a: ~}"},
      //testcase for the trailing TAB of scalar
      {"key\t: value\t", NodeType::Map, 1, "key: value"},
      {"key\t: value\t #comment", NodeType::Map, 1, "key: value"},
      {"{key\t: value\t}", NodeType::Map, 1, "{key: value}"},
      {"{key\t: value\t #comment\n}", NodeType::Map, 1, "{key: value}"},
  };
  for (const SingleNodeTestCase& test : tests) {
    Node node = Load(test.input);
    Emitter emitter;
    emitter << node;
    EXPECT_EQ(test.nodeType, node.Type());
    EXPECT_EQ(test.nodeSize, node.size());
    EXPECT_EQ(test.expected_content, std::string(emitter.c_str()));
  }
}

TEST(NodeTest, IncorrectFlow) {
  std::vector<ParserExceptionTestCase> tests = {
    {"Incorrect yaml: \"{:]\"", "{:]", ErrorMsg::FLOW_END},
    {"Incorrect yaml: \"[:}\"", "[:}", ErrorMsg::FLOW_END},
  };
  for (const ParserExceptionTestCase test : tests) {
    try {
      Load(test.input);
      FAIL() << "Expected exception " << test.expected_exception << " for "
             << test.name << ", input: " << test.input;
    } catch (const ParserException& e) {
      EXPECT_EQ(test.expected_exception, e.msg);
    }
  }
}

TEST(NodeTest, LoadTildeAsNull) {
  Node node = Load("~");
  ASSERT_TRUE(node.IsNull());
  EXPECT_EQ(node.as<std::string>(), "null");
  EXPECT_EQ(node.as<std::string>("~"), "null");
}

TEST(NodeTest, LoadNullWithStrTag) {
  Node node = Load("!!str null");
  EXPECT_EQ(node.Tag(), "tag:yaml.org,2002:str");
  EXPECT_EQ(node.as<std::string>(), "null");
}

TEST(NodeTest, LoadQuotedNull) {
  Node node = Load("\"null\"");
  EXPECT_EQ(node.as<std::string>(), "null");
}

TEST(NodeTest, LoadNullWithNullTag) {
  Node doc = Load("---\ntest: !!null \nfoo: bar");
  EXPECT_TRUE(doc["test"].IsNull());
  EXPECT_FALSE(doc["test"].IsScalar());
  EXPECT_EQ(doc["foo"].as<std::string>(), "bar");
}

TEST(NodeTest, LoadNonClosedQuotedString) {
  EXPECT_THROW(Load(R"("foo)"), ParserException);
}

TEST(NodeTest, LoadWrongQuotedString) {
  EXPECT_THROW(Load(R"("foo" [)"), ParserException);
  EXPECT_THROW(Load(R"("foo", [)"), ParserException);
}

TEST(NodeTest, LoadUnquotedQuotedStrings) {
  Node node = Load(R"(foo,"bar")");
  EXPECT_EQ(node.as<std::string>(), "foo,\"bar\"");

  node = Load(R"(foo,bar)");
  EXPECT_EQ(node.as<std::string>(), "foo,bar");

  node = Load(R"(foo,)");
  EXPECT_EQ(node.as<std::string>(), "foo,");

  node = Load(R"(foo "bar")");
  EXPECT_EQ(node.as<std::string>(), "foo \"bar\"");
}

TEST(NodeTest, LoadCommaSeparatedStrings) {
  EXPECT_THROW(Load(R"("foo","bar")"), ParserException);
  EXPECT_THROW(Load(R"("foo",bar)"), ParserException);
  EXPECT_THROW(Load(R"(,)"), ParserException);
  EXPECT_THROW(Load(R"("foo",)"), ParserException);
  EXPECT_THROW(Load(R"("foo","")"), ParserException);
  EXPECT_THROW(Load(R"("foo",)"), ParserException);
  EXPECT_THROW(Load(R"(,"foo")"), ParserException);
  EXPECT_THROW(Load(R"(,foo)"), ParserException);
}

TEST(NodeTest, InfiniteLoopNodes) {
  // Until yaml-cpp <= 0.8.0 this caused an infinite loop;
  // After, it triggers an exception (but LoadAll is smart enough to avoid
  // the infinite loop in any case).
  EXPECT_THROW(LoadAll(R"(,)"), ParserException);
}

TEST(NodeTest, MultipleDocumentsBeginning) {
  std::vector<Node> docs = LoadAll("\n---\n---\nA\n");
  EXPECT_EQ(docs.size(), 2);
}

TEST(NodeTest, MultipleDocumentsEnds) {
  std::vector<Node> docs = LoadAll("\n...\nA\n...\n");
  EXPECT_EQ(docs.size(), 2);
}

TEST(NodeTest, MultipleDocumentsEndsWithEmptyDocs) {
  std::vector<Node> docs = LoadAll("\n...\nA\n...\n...\nB\n...");
  EXPECT_EQ(docs.size(), 4);
}

struct NewLineStringsTestCase {
  std::string input;
  std::string expected_content;
  bool should_throw;
};
TEST(NodeTest, LoadNewLineStrings) {
  std::vector<NewLineStringsTestCase> tests = {
      {"foo\n, bar", "foo , bar", false},
      {"foo\n, \"bar\"", "foo , \"bar\"", false},
      {"\"foo\"\n, \"bar\"", "", true},
      {"\"foo\"\n, bar", "", true},
  };
  for (const NewLineStringsTestCase& test : tests) {
    if (test.should_throw) {
      EXPECT_THROW(Load(test.input), ParserException);
    } else {
      Node node = Load(test.input);
      Emitter emitter;
      emitter << node;
      EXPECT_EQ(NodeType::Scalar, node.Type());
      EXPECT_EQ(test.expected_content, std::string(emitter.c_str()));
    }
  }
}

TEST(NodeTest, LoadSameLineStrings) {
  EXPECT_THROW(Load(R"("foo" "bar")"), ParserException);
  EXPECT_THROW(Load(R"("foo" bar)"), ParserException);
}

TEST(NodeTest, LoadTagWithParenthesis) {
    Node node = Load("!Complex(Tag) foo");
    EXPECT_EQ(node.Tag(), "!Complex(Tag)");
    EXPECT_EQ(node.as<std::string>(), "foo");
}

TEST(NodeTest, LoadTagWithNullScalar) {
  Node node = Load("!2");
  EXPECT_TRUE(node.IsNull());
}

TEST(LoadNodeTest, BlockMapValueRejectsUnindentedSecondProperty) {
  EXPECT_THROW(Load("key: &x\n!!map\n  a: b"), ParserException);
  EXPECT_THROW(Load("key: &x\n!!map\n  a: b\n"), ParserException);
  EXPECT_THROW(Load("outer:\n  key: !!str\n  &x value"), ParserException);
}

TEST(LoadNodeTest, BlockMapValueRejectsUnindentedPropertyAtDocumentEnd) {
  EXPECT_THROW(Load("key:\n!!str value\n---\nnext"), ParserException);
  EXPECT_THROW(Load("key:\n&x value\n...\n"), ParserException);
}

TEST(LoadNodeTest, BlockMapValueRejectsUnindentedAnchor) {
  EXPECT_THROW(Load("key:\n&x value"), ParserException);
  EXPECT_THROW(Load("key:\n&x value\n"), ParserException);
}

TEST(LoadNodeTest, NestedBlockMapValueRejectsUnindentedTag) {
  EXPECT_THROW(Load("outer:\n  key:\n  !!str value"), ParserException);
  EXPECT_THROW(Load("outer:\n  key:\n  !!str value\n"), ParserException);
}

TEST(LoadNodeTest, BlockMapValueWithIndentedSecondProperty) {
  const Node node = Load("key: &x\n  !!map\n  a: b\nref: *x\n");
  EXPECT_EQ("tag:yaml.org,2002:map", node["key"].Tag());
  EXPECT_EQ("b", node["key"]["a"].as<std::string>());
  EXPECT_EQ(node["key"], node["ref"]);
}

TEST(LoadNodeTest, BlockMapValueWithTag) {
  EXPECT_THROW(Load("key:\n!!str value"), ParserException);
  EXPECT_THROW(Load("key:\n!!str value\n"), ParserException);

  for (const char* input : {"key:\n  !!str value", "key:\n  !!str value\n",
                            "key: !!str value", "key: !!str value\n"}) {
    SCOPED_TRACE(input);
    const Node node = Load(input);
    ASSERT_EQ(1u, node.size());
    EXPECT_EQ("tag:yaml.org,2002:str", node["key"].Tag());
    EXPECT_EQ("value", node["key"].as<std::string>());
  }
}

TEST(LoadNodeTest, BlockMapValueWithIndentlessSequence) {
  for (const char* input : {"key:\n- a", "key:\n- a\n"}) {
    SCOPED_TRACE(input);
    const Node node = Load(input);
    ASSERT_TRUE(node["key"].IsSequence());
    ASSERT_EQ(1u, node["key"].size());
    EXPECT_EQ("a", node["key"][0].as<std::string>());
  }
}

TEST(LoadNodeTest, BlockMapValueFollowedByTaggedKey) {
  const Node node = Load("key:\n!!str other: value\n");
  EXPECT_TRUE(node["key"].IsNull());
  EXPECT_EQ("value", node["other"].as<std::string>());
}

TEST(LoadNodeTest, TagAfterColonWithoutSpaceIsPlainText) {
  EXPECT_EQ("key:!!str value", Load("key:!!str value").as<std::string>());
}

TEST(LoadNodeTest, BlockCRNLEncoded) {
  Node node = Load(
      "blockText: |\r\n"
      "  some arbitrary text \r\n"
      "  spanning some \r\n"
      "  lines, that are split \r\n"
      "  by CR and NL\r\n"
      "followup: 1");
  EXPECT_EQ(
      "some arbitrary text \nspanning some \nlines, that are split \nby CR and "
      "NL\n",
      node["blockText"].as<std::string>());
  EXPECT_EQ(1, node["followup"].as<int>());
}

TEST(LoadNodeTest, BlockCREncoded) {
  Node node = Load(
      "blockText: |\r"
      "  some arbitrary text \r"
      "  spanning some \r"
      "  lines, that are split \r"
      "  by CR and NL\r"
      "followup: 1");
  EXPECT_EQ(
      "some arbitrary text \nspanning some \nlines, that are split \nby CR and "
      "NL\n",
      node["blockText"].as<std::string>());
  EXPECT_EQ(1, node["followup"].as<int>());
}

TEST(LoadNodeTest, IncorrectSeqEnd) {
  EXPECT_THROW(Load("[foo]_bar"), ParserException);
}

TEST(LoadNodeTest, NonUniqueMapKey) {
  EXPECT_THROW(Load("{a: A, b: B, a: A}"), NonUniqueMapKey);
}

namespace {
  std::string BlockMapWithKeys(int size, const std::string& indent = "") {
    std::string yaml;
    for (int i = 0; i < size; i++)
      yaml += indent + "k" + std::to_string(i) + ": " + std::to_string(i) + "\n";
    return yaml;
  }

  std::string FlowMapWithKeys(int size) {
    std::string yaml = "{";
    for (int i = 0; i < size; i++)
      yaml += (i ? ", k" : "k") + std::to_string(i) + ": " + std::to_string(i);
    return yaml + "}";
  }
}

TEST(LoadNodeTest, NonUniqueMapKeyInLargeMap) {
  for (int size : {1, 15, 16, 17, 40, 1000}) {
    const std::string map = BlockMapWithKeys(size);
    const std::string last = "k" + std::to_string(size - 1);
    EXPECT_NO_THROW(Load(map));
    EXPECT_THROW(Load(map + "k0: x\n"), NonUniqueMapKey);
    EXPECT_THROW(Load(map + last + ": x\n"), NonUniqueMapKey);
    EXPECT_THROW(Load(map + "new: x\n" + last + ": x\n"), NonUniqueMapKey);
  }
}

TEST(LoadNodeTest, LargeMapKeepsKeyOrder) {
  Node node = Load(BlockMapWithKeys(1000));
  ASSERT_EQ(1000u, node.size());
  int i = 0;
  for (const auto& kv : node) {
    EXPECT_EQ("k" + std::to_string(i), kv.first.as<std::string>());
    EXPECT_EQ(i, kv.second.as<int>());
    i++;
  }
}

TEST(LoadNodeTest, NonUniqueMapKeyIsCheckedPerMap) {
  const std::string big = FlowMapWithKeys(40);
  EXPECT_NO_THROW(Load("[" + big + ", " + big + ", {k0: a, k39: b}]"));
  EXPECT_NO_THROW(Load("{k0: " + big + ", k1: " + big + "}"));
  EXPECT_THROW(Load("{k0: " + big + ", k1: 1, k0: 2}"), NonUniqueMapKey);
  EXPECT_THROW(Load("[{k0: {k0: 1, k0: 2}}]"), NonUniqueMapKey);
  EXPECT_THROW(Load("{a: " + big.substr(0, big.size() - 1) + ", k7: x}}"),
               NonUniqueMapKey);
}

TEST(LoadNodeTest, NonUniqueMapKeyThroughAlias) {
  EXPECT_THROW(Load("[&x a, {*x : 1, a: 2}]"), NonUniqueMapKey);
  EXPECT_THROW(Load("[&x a, {a: 1, *x : 2}]"), NonUniqueMapKey);
}

TEST(LoadNodeTest, NonUniqueMapKeyReportsMapMark) {
  const std::string yaml = "a: 1\nb:\n" + BlockMapWithKeys(20, "  ");
  const Mark mark = Load(yaml)["b"].Mark();
  try {
    Load(yaml + "  k3: x\n");
    FAIL() << "expected NonUniqueMapKey";
  } catch (const NonUniqueMapKey& e) {
    EXPECT_EQ(mark.pos, e.mark.pos);
    EXPECT_EQ(mark.line, e.mark.line);
    EXPECT_EQ(mark.column, e.mark.column);
    EXPECT_EQ(ErrorMsg::NON_UNIQUE_MAP_KEY, e.msg);
  }
}

TEST(LoadNodeTest, RootBlockScalarColumnZero) {
  EXPECT_EQ("foo\nbar\n", Load("|\nfoo\nbar\n").as<std::string>());
  EXPECT_EQ("foo bar\n", Load(">\nfoo\nbar\n").as<std::string>());
  EXPECT_EQ("line1 line2 line3\n",
            Load("--- >\nline1\nline2\nline3\n").as<std::string>());
  EXPECT_EQ("line1\nline2\nline3\n",
            Load("--- |\nline1\nline2\nline3\n").as<std::string>());
  EXPECT_EQ("line1 # no comment line3\n",
            Load("--- >\nline1\n# no comment\nline3\n").as<std::string>());
  EXPECT_EQ("line1\nline2\n\n",
            Load("--- |+\nline1\nline2\n\n").as<std::string>());
  EXPECT_EQ("%!PS-Adobe-2.0 # Not the first line\n",
            Load("|\n%!PS-Adobe-2.0 # Not the first line\n").as<std::string>());
}

TEST(LoadNodeTest, RootBlockScalarColumnZeroChompingAndWhitespace) {
  EXPECT_EQ("foo\nbar", Load("|-\nfoo\nbar\n").as<std::string>());
  EXPECT_EQ("foo\nbar\n\n", Load("|+\nfoo\nbar\n\n").as<std::string>());
  EXPECT_EQ("foo bar", Load(">-\nfoo\nbar\n").as<std::string>());
  EXPECT_EQ("foo bar\n\n", Load(">+\nfoo\nbar\n\n").as<std::string>());
  EXPECT_EQ("foo\n\n\n", Load(">+\nfoo\n\n\n").as<std::string>());
  EXPECT_EQ("\n", Load("|+\n\n").as<std::string>());
  EXPECT_EQ("\n", Load(">+\n\n").as<std::string>());
  EXPECT_EQ("\n\n", Load(">+\n\n\n").as<std::string>());
  EXPECT_EQ("", Load("|\n\n").as<std::string>());
  EXPECT_EQ("", Load(">\n\n").as<std::string>());
  EXPECT_EQ("foo\nbar", Load("|\nfoo\nbar").as<std::string>());
  EXPECT_EQ("foo bar", Load(">\nfoo\nbar").as<std::string>());
  EXPECT_EQ("\nfoo\n", Load("|\n\nfoo\n").as<std::string>());
  EXPECT_EQ("\nfoo bar\n", Load(">\n\nfoo\nbar\n").as<std::string>());
  EXPECT_EQ("line1\n  more indented\nline2\n",
            Load(">\nline1\n  more indented\nline2\n").as<std::string>());
  EXPECT_EQ("line1\n\n  more\n\nline2\n",
            Load(">\nline1\n\n  more\n\nline2\n").as<std::string>());
  EXPECT_EQ("\ttabbed\n", Load("|\n\ttabbed\n").as<std::string>());
  EXPECT_EQ("foo\nbar\n", Load("!!str |\nfoo\nbar\n").as<std::string>());
  EXPECT_EQ("foo\nbar\n", Load("--- !!str |\nfoo\nbar\n").as<std::string>());
  EXPECT_EQ("foo\nbar\n",
            Load("--- |\r\nfoo\r\nbar\r\n...\r\n").as<std::string>());
  EXPECT_EQ("foo bar\n",
            Load("--- >\r\nfoo\r\nbar\r\n...\r\n").as<std::string>());
  EXPECT_THROW(Load("|\n  \nfoo\n"), ParserException);
  EXPECT_THROW(Load(">\n  foo\nbar\n"), ParserException);
}

TEST(LoadNodeTest, RootBlockScalarColumnZeroDocumentMarkers) {
  EXPECT_EQ("foo\n", Load("---\n|\nfoo\n...\n").as<std::string>());
  EXPECT_EQ("foo bar\n", Load("---\n>\nfoo\nbar\n...\n").as<std::string>());
  EXPECT_EQ("foo\n", Load("--- |\nfoo\n...").as<std::string>());
  EXPECT_EQ("foo\n", Load("--- >\nfoo\n...").as<std::string>());
  EXPECT_EQ("foo\n\n", Load("--- >+\nfoo\n\n...\n").as<std::string>());
  EXPECT_EQ("\n", Load(">+\n\n...\n").as<std::string>());
  EXPECT_EQ("", Load("|\n...\n").as<std::string>());
  EXPECT_EQ("", Load(">\n...\n").as<std::string>());
  EXPECT_EQ("---\n...\n", Load("|\n ---\n ...\n").as<std::string>());
  EXPECT_EQ("--- ...\n", Load(">\n ---\n ...\n").as<std::string>());
  EXPECT_EQ("---not-a-marker\n...also-not\n",
            Load("|\n---not-a-marker\n...also-not\n").as<std::string>());

  std::vector<Node> docs = LoadAll(
      "%YAML 1.2\n"
      "--- |\n"
      "%!PS-Adobe-2.0\n"
      "...\n"
      "%YAML 1.2\n"
      "---\n"
      "# Empty\n"
      "...\n");
  ASSERT_EQ(2, docs.size());
  EXPECT_EQ("%!PS-Adobe-2.0\n", docs[0].as<std::string>());
  EXPECT_TRUE(docs[1].IsNull());

  docs = LoadAll("--- |\nfirst\n--- |\nsecond\n");
  ASSERT_EQ(2, docs.size());
  EXPECT_EQ("first\n", docs[0].as<std::string>());
  EXPECT_EQ("second\n", docs[1].as<std::string>());

  docs = LoadAll("--- >\nfirst\nline\n--- >\nsecond\nline\n");
  ASSERT_EQ(2, docs.size());
  EXPECT_EQ("first line\n", docs[0].as<std::string>());
  EXPECT_EQ("second line\n", docs[1].as<std::string>());
}

TEST(LoadNodeTest, RootBlockScalarExplicitIndentAndNestedUnaffected) {
  EXPECT_EQ("foo\nbar\n", Load("|2\n  foo\n  bar\n").as<std::string>());
  EXPECT_EQ(" foo\n", Load("|1\n  foo\n").as<std::string>());
  EXPECT_THROW(Load("|2\n foo\n"), ParserException);
  EXPECT_THROW(Load("|1\nfoo\n"), ParserException);

  EXPECT_THROW(Load("  key: |\nfoo\n"), ParserException);
  Node map = Load("key: |\nother: val\n");
  EXPECT_EQ("", map["key"].as<std::string>());
  EXPECT_EQ("val", map["other"].as<std::string>());

  EXPECT_THROW(Load("- |\nfoo\n"), ParserException);
  Node seq = Load("- |\n  foo\n");
  ASSERT_EQ(1, seq.size());
  EXPECT_EQ("foo\n", seq[0].as<std::string>());
}

TEST(LoadNodeTest, PreserveTrailingNewlinesInQuotedScalars) {
  for (char quote : {'\'', '"'}) {
    for (std::size_t trailing = 0; trailing <= 4; ++trailing) {
      SCOPED_TRACE(::testing::Message()
                   << "quote=" << quote << ", trailing=" << trailing);
      std::string input = "value: ";
      input += quote;
      input += "a\n\n  b";
      if (trailing > 0) {
        input += std::string(trailing + 1, '\n');
        input += "  ";
      }
      input += quote;
      input += '\n';

      EXPECT_EQ("a\nb" + std::string(trailing, '\n'),
                Load(input)["value"].as<std::string>());
    }
  }
}

}  // namespace
}  // namespace YAML
