#include "sco/context.hpp"

#include <array>
#include <atomic>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace {
using namespace sco;

void check(bool condition, const char * description) {
    if (!condition) throw std::runtime_error(description);
}

void rejected(const Result & r, Error e, std::size_t index = no_message_index) {
    check(!r.ok() && r.status == Status::rejected, "expected rejection");
    check(r.error == e && r.error_index == index, "wrong diagnostic");
    check(r.messages.empty() && r.text_bytes == 0, "partial output escaped");
}

void same(const Result & r, std::span<const MessageView> input) {
    check(r.ok() && r.status == Status::passthrough, "expected passthrough");
    check(r.error_index == no_message_index && r.messages.size() == input.size(), "wrong shape");
    std::size_t bytes = 0;
    for (std::size_t i = 0; i < input.size(); ++i) {
        check(r.messages[i].source_id == input[i].source_id, "source id changed");
        check(r.messages[i].role == input[i].role, "role changed");
        check(r.messages[i].text == input[i].text, "text changed");
        bytes += input[i].text.size();
    }
    check(r.text_bytes == bytes, "wrong byte count");
}

MessageView plain(std::uint64_t id, Role role, std::string_view text) {
    return {id, role, text, MessageKind::plain_text};
}

void run(std::string_view name) {
    const std::array base{plain(1, Role::system, "Preserve all instructions."),
                          plain(2, Role::developer, "Do not change roles."),
                          plain(4, Role::user, "Use Python."),
                          plain(5, Role::assistant, "Acknowledged."),
                          plain(6, Role::user, "Use Python."),
                          plain(7, Role::user, "Actually use C++.\r\n")};
    if (name == "identity") {
        same(prepare_context(base), base);
    } else if (name == "empty") {
        same(prepare_context({}), {});
        const std::array in{plain(1, Role::user, {})};
        same(prepare_context(in), in);
    } else if (name == "unicode") {
        const std::array in{plain(1, Role::user, "\xC2\x80\xDF\xBF\xE0\xA0\x80\xED\x9F\xBF\xEE\x80\x80\xF0\x90\x80\x80\xF4\x8F\xBF\xBF"),
                            plain(2, Role::assistant, "e\xCC\x81  \xC3\xA9\n\t")};
        same(prepare_context(in), in);
    } else if (name == "nul") {
        const std::array in{plain(1, Role::user, std::string_view("a\0b", 3))};
        rejected(prepare_context(in), Error::invalid_text, 0);
    } else if (name == "invalid_utf8") {
        for (const std::string_view s : {"\x80", "\xC0\x80", "\xC1\xBF", "\xC2", "\xC2\x7F", "\xE0\x9F\xBF", "\xED\xA0\x80", "\xE1\x80", "\xE1\x80\x41", "\xF0\x8F\xBF\xBF", "\xF4\x90\x80\x80", "\xF5\x80\x80\x80", "\xFF"}) {
            const std::array in{plain(1, Role::user, s)};
            rejected(prepare_context(in), Error::invalid_text, 0);
        }
    } else if (name == "invalid_role") {
        const std::array in{plain(1, static_cast<Role>(255), "x")};
        rejected(prepare_context(in), Error::invalid_role, 0);
    } else if (name == "structured") {
        const std::array in{MessageView{1, Role::assistant, "x", MessageKind::structured}};
        rejected(prepare_context(in), Error::unsupported_message, 0);
        const std::array omitted{MessageView{1, Role::user, "x"}};
        rejected(prepare_context(omitted), Error::unsupported_message, 0);
        const std::array other{MessageView{1, Role::user, "x", static_cast<MessageKind>(255)}};
        rejected(prepare_context(other), Error::unsupported_message, 0);
    } else if (name == "tool") {
        const std::array in{plain(1, Role::tool, "x")};
        rejected(prepare_context(in), Error::unsupported_message, 0);
    } else if (name == "zero_id") {
        const std::array in{plain(0, Role::user, "x")};
        rejected(prepare_context(in), Error::invalid_source_id, 0);
    } else if (name == "duplicate_id" || name == "decreasing_id") {
        const std::array in{plain(2, Role::user, "x"), plain(name == "duplicate_id" ? 2U : 1U, Role::user, "y")};
        rejected(prepare_context(in), Error::invalid_source_id, 1);
    } else if (name == "limits") {
        for (const Limits l : {Limits{0, 1, 1}, Limits{1, 0, 1}, Limits{1, 1, 0}, Limits{1, 2, 1}, Limits{max_supported_messages + 1, 1, 1}, Limits{1, max_supported_message_bytes + 1, max_supported_total_bytes}, Limits{1, 1, max_supported_total_bytes + 1}}) {
            rejected(prepare_context(base, l), Error::invalid_limits);
        }
    } else if (name == "count_limit") {
        rejected(prepare_context(base, Limits{1, 100, 100}), Error::too_many_messages);
    } else if (name == "message_limit") {
        rejected(prepare_context(base, Limits{10, 1, 100}), Error::message_too_large, 0);
    } else if (name == "total_limit" || name == "exact_limits") {
        const std::array in{plain(1, Role::user, "abc"), plain(2, Role::assistant, "def")};
        if (name == "total_limit") rejected(prepare_context(in, Limits{2, 3, 5}), Error::total_too_large, 1);
        else same(prepare_context(in, Limits{2, 3, 6}), in);
    } else if (name == "no_partial") {
        auto in = base;
        in.back().kind = MessageKind::structured;
        rejected(prepare_context(in), Error::unsupported_message, in.size() - 1);
    } else if (name == "ownership") {
        Result result;
        {
            std::string source = "original";
            const std::array in{plain(1, Role::user, source)};
            result = prepare_context(in);
            source.assign("changed!");
        }
        check(result.ok() && result.messages.size() == 1 && result.messages.front().text == "original", "output does not own bytes");
    } else if (name == "repeatability") {
        const auto expected = prepare_context(base);
        for (int i = 0; i < 1000; ++i) {
            const auto r = prepare_context(base);
            check(r.ok() && r.messages == expected.messages && r.text_bytes == expected.text_bytes, "non-deterministic result");
        }
    } else if (name == "concurrent") {
        const auto expected = prepare_context(base);
        check(expected.ok(), "baseline failed");
        std::atomic<bool> failed{false};
        std::array<std::jthread, 8> threads;
        for (auto & thread : threads) {
            thread = std::jthread([&] {
                for (int i = 0; i < 200; ++i) {
                    const auto r = prepare_context(base);
                    if (!r.ok() || r.messages != expected.messages || r.text_bytes != expected.text_bytes) failed.store(true);
                }
            });
        }
        for (auto & thread : threads) thread.join();
        check(!failed.load(), "concurrent results differed");
    } else {
        throw std::runtime_error("unknown case");
    }
}
} // namespace

int main(int argc, char ** argv) {
    if (argc != 2) return 2;
    try {
        run(argv[1]);
        return 0;
    } catch (const std::exception & e) {
        std::cerr << argv[1] << ": " << e.what() << '\n';
        return 1;
    }
}
