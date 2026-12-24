#include <sco/context.hpp>
#include <array>
int main() {
    const std::array input{sco::MessageView{1, sco::Role::user, "Preserve this.", sco::MessageKind::plain_text}};
    auto r = sco::prepare_context(input);
    return r.ok() && r.messages.size() == 1 && r.messages[0].text == input[0].text ? 0 : 1;
}
