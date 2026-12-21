// Times parsing of generated documents and prints an output fingerprint, so a
// change can be checked for both speed and unchanged behaviour.
//
//   events : Parser with a handler that does nothing (scanner + parser only)
//   load   : YAML::Load (scanner + parser + building the node tree)

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <new>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "yaml-cpp/eventhandler.h"
#include "yaml-cpp/parser.h"
#include "yaml-cpp/yaml.h"

namespace {
std::size_t allocation_count = 0;
std::size_t allocated_bytes = 0;

void* Allocate(std::size_t size) {
  void* result = std::malloc(size ? size : 1);
  if (!result)
    throw std::bad_alloc();
  ++allocation_count;
  allocated_bytes += size;
  return result;
}

class NullEventHandler : public YAML::EventHandler {
 public:
  void OnDocumentStart(const YAML::Mark&) override {}
  void OnDocumentEnd() override {}
  void OnNull(const YAML::Mark&, YAML::anchor_t) override {}
  void OnAlias(const YAML::Mark&, YAML::anchor_t) override {}
  void OnScalar(const YAML::Mark&, const std::string&, YAML::anchor_t,
                const std::string&) override {}
  void OnSequenceStart(const YAML::Mark&, const std::string&, YAML::anchor_t,
                       YAML::EmitterStyle::value) override {}
  void OnSequenceEnd() override {}
  void OnMapStart(const YAML::Mark&, const std::string&, YAML::anchor_t,
                  YAML::EmitterStyle::value) override {}
  void OnMapEnd() override {}
};

// A list of small maps, like a typical list of configured items.
std::string MakeRecords(std::size_t target_bytes) {
  std::string out("items:\n");
  for (std::size_t i = 0; out.size() < target_bytes; ++i) {
    const std::string n = std::to_string(i);
    out += "  - id: " + n + "\n    name: item-" + n +
           "\n    enabled: true\n    ratio: 0.75\n    tags: [alpha, beta]\n";
  }
  return out;
}

// Quoted strings with escapes, long plain strings and block scalars.
std::string MakeStrings(std::size_t target_bytes) {
  std::string out("texts:\n");
  for (std::size_t i = 0; out.size() < target_bytes; ++i) {
    const std::string n = std::to_string(i);
    out += "  k" + n + "a: \"quoted value with \\t escape and \\\"quotes\\\" " +
           n + "\"\n";
    out += "  k" + n + "b: 'single quoted it''s value " + n + "'\n";
    out += "  k" + n +
           "c: a longer plain scalar that runs on for a while to exercise the "
           "scanner " +
           n + "\n";
    out += "  k" + n + "d: |\n    first line of a block\n    second line\n";
  }
  return out;
}

// Many maps nested eight levels deep.
std::string MakeNested(std::size_t target_bytes) {
  std::string out;
  for (std::size_t i = 0; out.size() < target_bytes; ++i) {
    out += "block" + std::to_string(i) + ":\n";
    std::string indent("  ");
    for (int depth = 0; depth < 8; ++depth) {
      out += indent + "level" + std::to_string(depth) + ":\n";
      indent += "  ";
    }
    out += indent + "value: " + std::to_string(i) + "\n";
  }
  return out;
}

std::uint64_t Fingerprint(const std::string& text) {
  std::uint64_t hash = 14695981039346656037ull;  // FNV-1a
  for (const char c : text) {
    hash ^= static_cast<unsigned char>(c);
    hash *= 1099511628211ull;
  }
  return hash;
}

struct Result {
  double median_ms;
  double spread_percent;  // interquartile range relative to the median
  std::size_t allocations;
  std::size_t bytes;
};

double MillisecondsSince(std::chrono::steady_clock::time_point start) {
  return std::chrono::duration<double, std::milli>(
             std::chrono::steady_clock::now() - start)
      .count();
}

Result Summarize(std::vector<double> times, std::size_t allocations,
                 std::size_t bytes) {
  std::sort(times.begin(), times.end());
  const std::size_t n = times.size();
  const double median = (times[(n - 1) / 2] + times[n / 2]) / 2.0;
  const double iqr = times[(n * 3) / 4] - times[n / 4];
  return Result{median, 100.0 * iqr / median, allocations, bytes};
}

// Small inputs are parsed several times per sample so that each sample is long
// enough to time.
template <typename Function>
Result Measure(std::size_t runs, std::size_t repeats, Function parse) {
  parse();  // warm up
  std::vector<double> times;
  std::size_t allocations = 0;
  std::size_t bytes = 0;
  for (std::size_t run = 0; run < runs; ++run) {
    double total = 0;
    for (std::size_t r = 0; r < repeats; ++r) {
      allocation_count = 0;
      allocated_bytes = 0;
      total += parse();
      allocations = allocation_count;
      bytes = allocated_bytes;
    }
    times.push_back(total / static_cast<double>(repeats));
  }
  return Summarize(times, allocations, bytes);
}

double TimeEvents(const std::string& payload) {
  std::istringstream input(payload);
  NullEventHandler handler;
  const auto start = std::chrono::steady_clock::now();
  YAML::Parser parser(input);
  if (!parser.HandleNextDocument(handler))
    throw std::runtime_error("no document parsed");
  return MillisecondsSince(start);
}

// Destroying the node tree is not included in the time.
double TimeLoad(const std::string& payload) {
  const auto start = std::chrono::steady_clock::now();
  const YAML::Node node = YAML::Load(payload);
  const double elapsed = MillisecondsSince(start);
  if (!node.IsMap())
    throw std::runtime_error("unexpected document");
  return elapsed;
}

void Print(const std::string& name, const char* mode, std::size_t size,
           const Result& r) {
  std::cout << std::left << std::setw(16) << name << std::setw(8) << mode
            << std::right << std::fixed << std::setprecision(3) << std::setw(12)
            << r.median_ms << std::setprecision(1) << std::setw(9)
            << r.spread_percent << std::setw(9)
            << static_cast<double>(size) / 1000.0 / r.median_ms << std::setw(12)
            << r.allocations << std::setw(10)
            << static_cast<double>(r.bytes) / 1e6 << std::endl;
}

std::size_t PositiveInteger(const char* value) {
  char* end = nullptr;
  const unsigned long parsed = std::strtoul(value, &end, 10);
  if (end == value || *end != '\0' || parsed == 0)
    throw std::invalid_argument("expected a positive integer");
  return static_cast<std::size_t>(parsed);
}
}  // namespace

void* operator new(std::size_t size) { return Allocate(size); }
void* operator new[](std::size_t size) { return Allocate(size); }
void operator delete(void* pointer) noexcept { std::free(pointer); }
void operator delete[](void* pointer) noexcept { std::free(pointer); }

int main(int argc, char** argv) {
  try {
    std::size_t runs = 10;
    std::size_t max_mb = 50;
    for (int i = 1; i < argc; i += 2) {
      const std::string option = argv[i];
      if (i + 1 < argc && option == "--runs")
        runs = PositiveInteger(argv[i + 1]);
      else if (i + 1 < argc && option == "--max-mb")
        max_mb = PositiveInteger(argv[i + 1]);
      else
        throw std::invalid_argument(
            "usage: load_benchmark [--runs N] [--max-mb N]");
    }

    struct Shape {
      const char* name;
      std::string (*make)(std::size_t);
    };
    const Shape shapes[] = {{"records", MakeRecords},
                            {"strings", MakeStrings},
                            {"nested", MakeNested}};
    struct Size {
      const char* name;
      std::size_t bytes;
      std::size_t repeats;
    };
    const Size sizes[] = {
        {"100KB", 100000, 20}, {"5MB", 5000000, 1}, {"50MB", 50000000, 1}};

    std::cout << "case            mode       median_ms  spread%     MB/s "
                 "allocations  alloc_MB\n";
    std::vector<std::string> fingerprints;
    for (const Shape& shape : shapes) {
      for (const Size& size : sizes) {
        if (size.bytes > max_mb * 1000000)
          continue;
        const std::string payload = shape.make(size.bytes);
        const std::string name = std::string(shape.name) + "-" + size.name;
        Print(
            name, "events", payload.size(),
            Measure(runs, size.repeats, [&]() { return TimeEvents(payload); }));
        Print(name, "load", payload.size(),
              Measure(runs, size.repeats, [&]() { return TimeLoad(payload); }));

        std::ostringstream line;
        line << std::left << std::setw(16) << name << std::hex
             << Fingerprint(YAML::Dump(YAML::Load(payload)));
        fingerprints.push_back(line.str());
      }
    }

    std::cout << "\nfingerprint of Dump(Load(input)), must not change:\n";
    for (const std::string& line : fingerprints)
      std::cout << line << "\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "load_benchmark: " << error.what() << "\n";
    return 1;
  }
}
