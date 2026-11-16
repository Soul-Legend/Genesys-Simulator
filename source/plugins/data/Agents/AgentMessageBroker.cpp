#include "AgentMessageBroker.h"
#include <algorithm>
namespace {
bool utf8(const std::string &text) {
    for (size_t i = 0; i < text.size();) {
        unsigned c = static_cast<unsigned char>(text[i++]);
        if (c < 128)
            continue;
        unsigned count = 0, value = 0, minimum = 0;
        if (c >= 0xc2 && c <= 0xdf) {
            count = 1;
            value = c & 31;
            minimum = 0x80;
        } else if (c >= 0xe0 && c <= 0xef) {
            count = 2;
            value = c & 15;
            minimum = 0x800;
        } else if (c >= 0xf0 && c <= 0xf4) {
            count = 3;
            value = c & 7;
            minimum = 0x10000;
        } else
            return false;
        if (i + count > text.size())
            return false;
        while (count--) {
            unsigned b = static_cast<unsigned char>(text[i++]);
            if ((b & 0xc0) != 0x80)
                return false;
            value = (value << 6) | (b & 63);
        }
        if (value < minimum || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff))
            return false;
    }
    return true;
}
} // namespace
namespace agents {
Result<std::vector<Message>>
MessageBroker::prepare(uint64_t round, const std::map<std::string, Decision> &decisions,
                       const Routes &routes, const Limits &limits) {
    std::vector<Message> out;
    size_t bytes = 0;
    for (auto &[sender, decision] : decisions) {
        uint64_t seq = 0;
        for (auto &send : decision.sends) {
            if (!decisions.contains(send.recipient) || !routes.contains({sender, send.recipient}))
                return std::unexpected(Error{"ROUTE", sender, send.recipient});
            if (send.payload.empty() || send.payload.size() > limits.payloadBytes ||
                !utf8(send.payload))
                return std::unexpected(Error{"PAYLOAD", sender, send.recipient});
            if (out.size() >= limits.messagesPerRound ||
                send.payload.size() > limits.pendingBytes - bytes)
                return std::unexpected(Error{"MESSAGE_LIMIT", sender, send.recipient});
            bytes += send.payload.size();
            out.push_back({sender, send.recipient, send.payload, round, round + 1, seq++});
        }
    }
    return out;
}
} // namespace agents
