// messages/message_inbox.cpp — see message_inbox.hpp.
#include "messages/message_inbox.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <stdexcept>

namespace tc {
namespace {



// ---- Minimal, allocation-safe JSON field readers ---------------------------
// Only the shapes TDLib update payloads need: string fields, integer
// fields, and one level of nested object/string extraction. Deliberately
// tolerant: any parse hiccup yields "not found" and the caller ignores
// the update rather than throwing.

struct JsonView {
    const std::string* text = nullptr;
    size_t pos = 0;

    bool valid() const { return text != nullptr; }
};

void skip_ws(const std::string& s, size_t& i) {
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) ++i;
}

bool expect(const std::string& s, size_t& i, char c) {
    skip_ws(s, i);
    if (i >= s.size() || s[i] != c) return false;
    ++i;
    return true;
}

// Reads one JSON string token at/after position i (a quoted string with
// backslash escapes), advancing i past the closing quote and returning the
// token text in out. Shared by value reads and object-key reads.
bool read_string_token(const std::string& s, size_t& i, std::string& out) {
    skip_ws(s, i);
    if (i >= s.size() || s[i] != '"') return false;
const size_t val_start = ++i;
while (i < s.size() && s[i] != '"') {
        if (s[i] == 0x5C && i + 1 < s.size()) i += 2;  // backslash escape
        else ++i;
    }
    if (i >= s.size()) return false;
    out = s.substr(val_start, i - val_start);
    ++i;  // closing quote
    return true;
}

// Reads a JSON string value at/after position i into out (no key involved;
// the key was already located by find_key_in_object and i points just past
// its colon).
bool read_string_at(const std::string& s, size_t& i, std::string& out) {
    return read_string_token(s, i, out);
}

// Skips one complete JSON value (object/array/string/number/bool/null)
// starting at i, so we can find fields that appear after nested values.
bool skip_value(const std::string& s, size_t& i) {
    skip_ws(s, i);
    if (i >= s.size()) return false;
    const char c = s[i];
    if (c == '"') {
++i;
while (i < s.size() && s[i] != '"') {
            if (s[i] == '\\' && i + 1 < s.size()) ++i;
            ++i;
        }
        return i < s.size() && (++i, true);
    }
    if (c == '{' || c == '[') {
        const char closing = (c == '{') ? '}' : ']';
        int depth = 0;
        while (i < s.size()) {
            if (s[i] == '"') {
++i;
while (i < s.size() && s[i] != '"') {
                    if (s[i] == '\\' && i + 1 < s.size()) ++i;
                    ++i;
                }
                if (i >= s.size()) return false;
            } else if (s[i] == c) {
                ++depth;
            } else if (s[i] == closing) {
                if (--depth == 0) { ++i; return true; }
            }
            ++i;
        }
        return false;
    }
    // number / true / false / null
    const size_t start = i;
    while (i < s.size() && s[i] != ',' && s[i] != '}' && s[i] != ']' &&
           s[i] != ' ' && s[i] != '\n' && s[i] != '\t')
        ++i;
    return i > start;
}

// Recursively looks for `key` inside a JSON object or array. `i` points at the
// opening '{' of an object (already positioned by the caller). When found,
// key_pos/colon_pos describe the pair and the function returns true; the
// search descends into nested objects too, so nested message fields like
// "message_id" inside an update are found. Arrays are searched element-wise
// as well (formattedText text arrays).
bool find_key_in_value(const std::string& s, size_t& i, const std::string& key,
                       size_t& key_pos, size_t& colon_pos) {
    skip_ws(s, i);
    if (i >= s.size()) return false;
    if (s[i] == '{') {
        ++i;
        skip_ws(s, i);
        if (i < s.size() && s[i] == '}') { ++i; return false; }  // empty object
        for (;;) {
            // A key is a string token immediately followed by ':'. Any other
            // string (a field value, e.g. "@type": "ok") is just skipped,
            // never fatal.
            std::string found;
            if (!read_string_token(s, i, found)) return false;
            skip_ws(s, i);
            if (i >= s.size() || s[i] != ':') {
                // A field value, not a key: skip it and keep scanning.
                if (!skip_value(s, i)) return false;
                skip_ws(s, i);
                if (i < s.size() && s[i] == ',') { ++i; continue; }
                if (i < s.size() && s[i] == '}') { ++i; return false; }
                return false;
            }
            ++i;  // colon
            if (found == key) { key_pos = i - found.size() - 2; colon_pos = i; return true; }
            const size_t before_value = i;
            if (find_key_in_value(s, i, key, key_pos, colon_pos)) return true;
            // The recursive call may have advanced i (e.g. skip_ws inside it)
            // even when the key was not found, so rewind and always skip the
            // value we just failed to match — never trust i to be unchanged.
            i = before_value;
            if (!skip_value(s, i)) return false;
            skip_ws(s, i);
            if (i < s.size() && s[i] == ',') { ++i; continue; }
            return false;  // '}' or EOF: this object has no more pairs
        }
    }
    if (s[i] == '[') {
        ++i;
        skip_ws(s, i);
        if (i < s.size() && s[i] == ']') { ++i; return false; }
        for (;;) {
            const size_t before_elem = i;
            if (find_key_in_value(s, i, key, key_pos, colon_pos)) return true;
            i = before_elem;  // rewind: the recursion may have moved i
            if (!skip_value(s, i)) return false;
            skip_ws(s, i);
            if (i < s.size() && s[i] == ',') { ++i; continue; }
            return i < s.size() && s[i] == ']' ? (++i, false) : false;
        }
    }
    return false;  // scalars never contain keys
}

bool find_key_in_object(const std::string& s, size_t& i, const std::string& key,
                        size_t& key_pos, size_t& colon_pos) {
    return find_key_in_value(s, i, key, key_pos, colon_pos);
}

// Reads a signed integer value at/after position i (no key involved).
bool read_int_at(const std::string& s, size_t& i, int64_t& out) {
    skip_ws(s, i);
    size_t start = i;
    if (i < s.size() && (s[i] == '-' || s[i] == '+')) ++i;
    while (i < s.size() && s[i] >= '0' && s[i] <= '9') ++i;
    if (i == start) return false;
    out = std::stoll(s.substr(start, i - start));
    return true;
}

// Extracts message_id and chat_id from an update containing a nested
// "message" object: message.message_id and message.chat_id (integer).
// Both must be present as integers; otherwise the update is ignored.
bool find_message_ids(const std::string& s, int64_t& message_id, int64_t& chat_id) {
    size_t zero1 = 0;
    size_t mkey = 0, mcolon = 0;
    if (!find_key_in_object(s, zero1, "message_id", mkey, mcolon)) return false;
    if (!read_int_at(s, mcolon, message_id)) return false;
    size_t zero2 = 0;
    size_t ckey = 0, ccolon = 0;
    if (!find_key_in_object(s, zero2, "chat_id", ckey, ccolon)) return false;
    skip_ws(s, ccolon);
    if (ccolon >= s.size()) return false;
    // chat_id must be an integer, not a string or wrapper object.
    if (!(s[ccolon] == '-' || s[ccolon] == '+' || (s[ccolon] >= '0' && s[ccolon] <= '9'))) return false;
    if (!read_int_at(s, ccolon, chat_id)) return false;
    return true;
}

int64_t now_ms() {
    return static_cast<int64_t>(std::time(nullptr)) * 1000;
}

}  // namespace

std::optional<TdEvent> parse_td_update(const std::string& update_json) {
    // @type must be present and be one of the three we handle.
    size_t at_zero = 0;
    size_t type_key = 0, type_colon = 0;
    if (!find_key_in_object(update_json, at_zero, "@type", type_key, type_colon))
        return std::nullopt;
    std::string type_value;
    size_t t = type_colon;
    if (!read_string_at(update_json, t, type_value)) return std::nullopt;

    TdEvent event;
    if (type_value == "updateNewMessage") {
        // message.message_id / message.chat_id / content.text.text (string
        // or array of formattedText parts — either way the first "text"
        // string wins, which matches TDLib's own formattedText layout).
        int64_t message_id = 0, chat_id = 0;
        if (!find_message_ids(update_json, message_id, chat_id)) return std::nullopt;
        std::string text;
        size_t text_key = 0, text_colon = 0;
        if (find_key_in_object(update_json, at_zero, "text", text_key, text_colon) &&
            read_string_at(update_json, text_colon, text)) {
            event.body = text;
        }
        event.kind = TdEvent::Kind::Receive;
        event.message_id = message_id;
        event.chat_id = chat_id;
        return event;
    }
    if (type_value == "updateMessageSendSucceeded" ||
        type_value == "updateMessageSendFailed") {
        int64_t message_id = 0, chat_id = 0;
        if (!find_message_ids(update_json, message_id, chat_id)) return std::nullopt;
        event.kind = TdEvent::Kind::StatusChange;
        event.message_id = message_id;
        event.chat_id = chat_id;
        event.status = (type_value == "updateMessageSendSucceeded") ? TdEvent::Status::Sent
                           : TdEvent::Status::Failed;
        return event;
    }
    return std::nullopt;
}

// ---- Inbox -------------------------------------------------------------------

bool Inbox::receive(const ReceivedMessage& message) {
    for (const auto& existing : messages_) {
        if (existing.chat_id == message.chat_id &&
            existing.message_id == message.message_id)
            return false;  // duplicate delivery — idempotent no-op
    }
    ReceivedMessage stored = message;
    if (stored.received_at_ms == 0) stored.received_at_ms = now_ms();
    messages_.push_back(stored);
    return true;
}

std::vector<ReceivedMessage> Inbox::chat(int64_t chat_id) const {
    std::vector<ReceivedMessage> out;
    for (const auto& m : messages_)
        if (m.chat_id == chat_id) out.push_back(m);
    return out;
}

const ReceivedMessage& Inbox::latest() const {
    return messages_.back();
}

void Inbox::clear() { messages_.clear(); }

// ---- Outbox ------------------------------------------------------------------

bool Outbox::send(QueuedMessage message) {
    if (online_ && deliver) {
        if (deliver(message.chat_id, message.message_id, message.body))
            return true;  // delivered immediately, nothing queued
        // fall through: delivery failed, queue it
    }
    if (message.enqueued_at_ms == 0) message.enqueued_at_ms = now_ms();
    queue_.push_back(std::move(message));
    return false;
}

size_t Outbox::set_connected(bool online) {
    online_ = online;
    if (!online || !deliver) return 0;
    size_t delivered = 0;
    while (!queue_.empty()) {
        const QueuedMessage item = queue_.front();
        if (deliver(item.chat_id, item.message_id, item.body)) {
            queue_.erase(queue_.begin());
            ++delivered;
        } else {
            break;  // failed: stays at the head, ordering preserved
        }
    }
    return delivered;
}

const QueuedMessage* Outbox::front() const {
    return queue_.empty() ? nullptr : &queue_.front();
}

}  // namespace tc
