#include "sco/history.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <thread>
#include <string_view>

namespace {
using namespace sco;

void check(bool condition, const char * line) {
    if (!condition) { std::cerr << line << '\n'; std::exit(1); }
}
#define CHECK(condition) check((condition), #condition)

MessageView msg(std::uint64_t id, std::string_view text, Role role = Role::user) {
    return {id, role, text, MessageKind::plain_text};
}

void append() {
    History h;
    std::string source = "first";
    const std::array a{msg(1, source, Role::system), msg(3, "again")};
    CHECK(h.append(a).ok());
    source[0] = 'F';
    const std::array b{msg(8, "again", Role::assistant)};
    CHECK(h.append(b).ok());
    CHECK(h.messages().size() == 3 && h.text_bytes() == 15 && h.revision() == 2);
    CHECK(h.find_source(1)->text == "first" && h.find_source(1)->role == Role::system);
    CHECK(h.find_source(2) == nullptr && h.find_source(8)->role == Role::assistant);
}

void empty() {
    History h;
    CHECK(h.append({}).ok() && h.annotate({}).ok() && h.revision() == 0);
    const std::array a{msg(1, "")};
    CHECK(h.append(a).ok());
    CHECK(h.messages().size() == 1 && h.text_bytes() == 0 && h.revision() == 1);
    CHECK(!h.record_text(1));
}

void invalid_configuration() {
    History a({Limits{0, 1, 1}, 1});
    History b({Limits{}, max_supported_records + 1});
    History c({Limits{}, 0});
    for (auto * h : {&a, &b, &c}) {
        CHECK(!h->valid_configuration());
        CHECK(h->append({}).error == StateError::invalid_limits);
        CHECK(h->annotate({}).error == StateError::invalid_limits);
    }
}

void cumulative_limits() {
    History h({Limits{3, 4, 5}, 2});
    CHECK(h.append(std::array{msg(1, "abc")}).ok());
    CHECK(h.append(std::array{msg(2, "de")}).ok());
    CHECK(h.append(std::array{msg(3, "f")}).input_error == Error::total_too_large);
    CHECK(h.append(std::array{msg(3, "")}).ok());
    CHECK(h.append(std::array{msg(4, "")}).input_error == Error::too_many_messages);
    CHECK(h.text_bytes() == 5 && h.revision() == 3);
    History x({Limits{4, 2, 5}, 2});
    CHECK(x.append(std::array{msg(1, "abc")}).input_error == Error::message_too_large);
}

void atomic_append() {
    History h;
    CHECK(h.append(std::array{msg(1, "base")}).ok());
    auto bad = msg(3, "bad", Role::tool);
    auto r = h.append(std::array{msg(2, "good"), bad});
    CHECK(r.error == StateError::invalid_input && r.input_error == Error::unsupported_message && r.error_index == 1);
    CHECK(h.messages().size() == 1 && h.revision() == 1 && h.text_bytes() == 4);
    CHECK(h.append(std::array{msg(2, "good")}).ok());
    r = h.append(std::array{msg(3, "a"), msg(4, "\xFF")});
    CHECK(r.input_error == Error::invalid_text && r.error_index == 1 && h.revision() == 2);
}

void cross_batch_id() {
    History h;
    CHECK(h.append(std::array{msg(10, "a")}).ok());
    CHECK(h.append(std::array{msg(10, "b")}).input_error == Error::invalid_source_id);
    CHECK(h.append(std::array{msg(9, "b")}).input_error == Error::invalid_source_id);
    CHECK(h.append(std::array{msg(11, "b"), msg(11, "c")}).error_index == 1);
    CHECK(h.messages().size() == 1);
}

void aliases() {
    History h;
    CHECK(h.append(std::array{msg(1, "short")}).ok());
    CHECK(h.append(std::array{msg(2, h.find_source(1)->text)}).ok());
    CHECK(h.find_source(2)->text == "short");
}

void provenance() {
    History h;
    CHECK(h.append(std::array{msg(1, "Use Python", Role::user), msg(2, "Use Python", Role::assistant)}).ok());
    const std::array records{SemanticRecord{1, 1, 4, 10, RecordKind::constraint},
                             SemanticRecord{2, 2, 4, 10, RecordKind::constraint}};
    CHECK(h.annotate(records).ok());
    CHECK(h.records().size() == 2 && h.messages().size() == 2 && h.revision() == 2);
    CHECK(h.record_text(1) == "Python" && h.record_text(2) == "Python");
    CHECK(h.find_source(h.records()[1].source_id)->role == Role::assistant);
    CHECK(!h.record_text(3));
}

void invalid_span() {
    History h;
    CHECK(h.append(std::array{msg(1, "a\xE2\x82\xACz")}).ok());
    for (auto r : {SemanticRecord{1, 1, 2, 4}, SemanticRecord{1, 1, 1, 3},
                   SemanticRecord{1, 1, 4, 4}, SemanticRecord{1, 1, 5, 6},
                   SemanticRecord{1, 1, 4, 1}}) {
        CHECK(h.annotate(std::array{r}).error == StateError::invalid_span);
    }
    CHECK(h.annotate(std::array{SemanticRecord{1, 1, 1, 4}}).ok());
    CHECK(h.record_text(1) == "\xE2\x82\xAC");
}

void invalid_record() {
    History h;
    CHECK(h.append(std::array{msg(1, "a")}).ok());
    CHECK(h.annotate(std::array{SemanticRecord{0, 1, 0, 1}}).error == StateError::invalid_record_id);
    CHECK(h.annotate(std::array{SemanticRecord{1, 2, 0, 1}}).error == StateError::unknown_source);
    CHECK(h.annotate(std::array{SemanticRecord{1, 1, 0, 1, static_cast<RecordKind>(255)}}).error == StateError::invalid_record_kind);
    CHECK(h.annotate(std::array{SemanticRecord{1, 1, 0, 1}}).ok());
    CHECK(h.annotate(h.records()).error == StateError::invalid_record_id);
}

void atomic_annotation() {
    History h;
    CHECK(h.append(std::array{msg(1, "abc")}).ok());
    const auto r = h.annotate(std::array{SemanticRecord{1, 1, 0, 1}, SemanticRecord{2, 99, 0, 1}});
    CHECK(r.error == StateError::unknown_source && r.error_index == 1);
    CHECK(h.records().empty() && h.revision() == 1);
    CHECK(h.annotate(std::array{SemanticRecord{1, 1, 0, 1}}).ok());
}

void record_limits() {
    History h({Limits{}, 2});
    CHECK(h.append(std::array{msg(1, "ab")}).ok());
    CHECK(h.annotate(std::array{SemanticRecord{1, 1, 0, 1}}).ok());
    CHECK(h.annotate(std::array{SemanticRecord{2, 1, 1, 2}}).ok());
    CHECK(h.annotate(std::array{SemanticRecord{3, 1, 0, 1}}).error == StateError::too_many_records);
    CHECK(h.records().size() == 2 && h.revision() == 3);
}

void repeatability() {
    History a, b;
    for (auto * h : {&a, &b}) {
        CHECK(h->append(std::array{msg(1, "Do not delete"), msg(3, "Do not delete")}).ok());
        CHECK(h->annotate(std::array{SemanticRecord{1, 1, 0, 13}, SemanticRecord{2, 3, 0, 13}}).ok());
    }
    CHECK(a.messages()[0] == b.messages()[0] && a.messages()[1] == b.messages()[1]);
    CHECK(a.records()[0] == b.records()[0] && a.records()[1] == b.records()[1]);
    CHECK(a.revision() == b.revision() && a.text_bytes() == b.text_bytes());
}

void growth() {
    History h;
    for (std::uint64_t i = 1; i <= 4096; ++i) {
        CHECK(h.append(std::array{msg(i, "x")}).ok());
        CHECK(h.annotate(std::array{SemanticRecord{i, i, 0, 1}}).ok());
    }
    CHECK(h.revision() == 8192 && h.text_bytes() == 4096);
    for (std::uint64_t i = 1; i <= 4096; ++i) CHECK(h.record_text(i) == "x");
    CHECK(h.append(std::array{msg(4097, "x")}).input_error == Error::too_many_messages);
}

void independent() {
    std::array<std::thread, 8> threads;
    for (auto & t : threads) t = std::thread([] { growth(); });
    for (auto & t : threads) t.join();
}
} // namespace

int main(int argc, char ** argv) {
    if (argc != 2) return 2;
    const std::string_view name(argv[1]);
    #define CASE(n) if (name == #n) { n(); return 0; }
    CASE(append) CASE(empty) CASE(invalid_configuration) CASE(cumulative_limits)
    CASE(atomic_append) CASE(cross_batch_id) CASE(aliases) CASE(provenance)
    CASE(invalid_span) CASE(invalid_record) CASE(atomic_annotation) CASE(record_limits)
    CASE(repeatability) CASE(growth) CASE(independent)
    #undef CASE
    return 2;
}
