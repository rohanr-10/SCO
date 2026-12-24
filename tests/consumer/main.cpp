#include <sco/resolution.hpp>
#include <array>
int main() {
    const std::array input{sco::MessageView{1, sco::Role::user, "Preserve this.", sco::MessageKind::plain_text},
                           sco::MessageView{2, sco::Role::user, "Python", sco::MessageKind::plain_text},
                           sco::MessageView{3, sco::Role::user, "C++", sco::MessageKind::plain_text}};
    auto r = sco::prepare_context(input);
    sco::History history;
    const std::array records{sco::SemanticRecord{1, 1, 0, 8, sco::RecordKind::request},
                             sco::SemanticRecord{2, 2, 0, 6, sco::RecordKind::constraint},
                             sco::SemanticRecord{3, 3, 0, 3, sco::RecordKind::constraint}};
    if (!r.ok() || r.messages.size() != input.size() || r.messages[0].text != input[0].text ||
        !history.append(input).ok() || !history.annotate(records).ok() ||
        history.record_text(1) != "Preserve" || !sco::detect_repetition(history).ok()) return 1;
    const std::array declarations{sco::SlotDeclaration{2, {1,1}, sco::UpdateKind::assertion, 0},
                                  sco::SlotDeclaration{3, {1,1}, sco::UpdateKind::replacement, 2}};
    const auto state = sco::resolve_slots(history, history.revision(), declarations);
    return state.ok() && state.slots.size() == 1 && !state.slots[0].multiple_values &&
        state.slots[0].active_records == std::vector<std::uint64_t>{3} &&
        state.slots[0].replacements == std::vector<sco::ReplacementEdge>{{2,3}} &&
        history.messages().size() == 3 ? 0 : 1;
}
