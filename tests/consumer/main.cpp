#include <sco/redundancy.hpp>
#include <array>
int main() {
    const std::array input{sco::MessageView{1, sco::Role::user, "Preserve this.", sco::MessageKind::plain_text}};
    auto r = sco::prepare_context(input);
    sco::History history;
    const std::array records{sco::SemanticRecord{1, 1, 0, 8, sco::RecordKind::request}};
    return r.ok() && r.messages.size() == 1 && r.messages[0].text == input[0].text &&
        history.append(input).ok() && history.annotate(records).ok() &&
        history.record_text(1) == "Preserve" &&
        sco::detect_repetition(history).ok() ? 0 : 1;
}
