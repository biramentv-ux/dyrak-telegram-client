// P6: Message sending/receiving improvements — offline regression test.
//
// Covers the three acceptance pillars without TDLib or network:
//   1. Real-time receive: updateNewMessage JSON (the exact shape TDLib
//      pushes) parses into a Receive event with chat id, message id and
//      body (formattedText.text string with optional entities array);
//      irrelevant/malformed updates are ignored, never fatal.
//   2. Status tracking: updateMessageSendSucceeded / updateMessageSendFailed
//      parse into StatusChange{Sent|Failed}; unknown @type is ignored.
//   3. Offline queue: send() while offline enqueues (FIFO); reconnect
//      flushes in order; a failed delivery re-queues at the head and stops
//      the flush; success while online bypasses the queue entirely.
#include "messages/message_inbox.hpp"

#include <iostream>
#include <string>
#include <vector>

using namespace tc;

static int g_failures = 0;
static void check(bool ok, const char* what) {
    if (!ok) {
        ++g_failures;
        std::cout << "FAIL " << what << '\n';
    }
}

int main() {
    std::cout << "=== P6 Message Inbox/Outbox Test ===\n\n";

    // ---- 1. Real-time receive parsing (TDLib update shapes) ----
    {
        const std::string update = R"json({
            "@type": "updateNewMessage",
            "message": {
                "@type": "message", "id": 42, "chat_id": 777,
                "sender_id": {"@type": "messageSenderUser", "user_id": 5},
                "content": {
                    "@type": "messageText",
                    "text": {"@type": "formattedText", "text": "hello there", "entities": []}
                }
            }
        })json";
        const auto e = parse_td_update(update);
        check(e.has_value(), "updateNewMessage parses");
        if (e) {
            check(e->kind == TdEvent::Kind::Receive, "kind is Receive");
            check(e->chat_id == 777, "chat_id extracted");
            check(e->message_id == 42, "message_id extracted");
            check(e->body == "hello there", "body extracted");
        }
    }
    {
        // A formattedText payload uses string text plus an entities array.
        const auto e = parse_td_update(R"({
            "@type": "updateNewMessage",
            "message": {
                "id": 7,
                "chat_id": 8,
                "content": {"@type": "messageText", "text": {"@type": "formattedText",
                    "text": "hello",
                    "entities": [{"offset": 0, "length": 3,
                                  "type": {"@type": "textEntityTypeBold"}}]}}
            }
        })");
        check(e.has_value() && e->message_id == 7 && e->body == "hello",
              "formattedText with entities extracted");
    }
    {
        // Irrelevant update types are ignored, not errors.
        check(!parse_td_update(R"({"@type": "updateChatLastMessage", "chat_id": 1})").has_value(),
              "updateChatLastMessage ignored");
        check(!parse_td_update(R"({"@type": "ok"})").has_value(), "ok ignored");
        check(!parse_td_update("not json at all").has_value(), "garbage ignored");
        check(!parse_td_update("{}").has_value(), "no @type ignored");
        check(!parse_td_update(R"({"@type": "updateNewMessage"})").has_value(),
              "updateNewMessage without message ignored");
    }

    {
        check(!parse_td_update(R"({"@type":"updateNewMessage",
            "message":{"message_id":42,"chat_id":8}})").has_value(),
              "legacy message_id without TDLib id is ignored");
        check(!parse_td_update(R"({"@type":"updateNewMessage",
            "message":{"id":"2","chat_id":8}})").has_value(),
              "message id encoded as a string is ignored");
    }

    // ---- 2. Status tracking ----
    {
        const auto ok = parse_td_update(R"({
            "@type": "updateMessageSendSucceeded",
            "old_message_id": 10, "message": {"id": 12, "chat_id": 99}
        })");
        check(ok.has_value() && ok->kind == TdEvent::Kind::StatusChange &&
              ok->status == TdEvent::Status::Sent && ok->chat_id == 99 && ok->message_id == 12,
              "SendSucceeded -> StatusChange Sent");
        const auto fail = parse_td_update(R"({
            "@type": "updateMessageSendFailed",
            "old_message_id": 11, "message": {"id": 13, "chat_id": 99}
        })");
        check(fail.has_value() && fail->status == TdEvent::Status::Failed &&
              fail->message_id == 13,
              "SendFailed -> StatusChange Failed");
    }

    // ---- Inbox idempotency ----
    {
        Inbox inbox;
        check(inbox.empty(), "inbox starts empty");
        check(inbox.receive({777, 42, "a", 1}) == true, "first delivery inserted");
        check(inbox.receive({777, 42, "a", 2}) == false, "duplicate (chat,message) rejected");
        check(inbox.receive({777, 43, "b", 3}) == true, "different id accepted");
        check(inbox.receive({778, 42, "c", 4}) == true, "different chat same id accepted");
        check(inbox.size() == 3, "inbox has 3 messages");
        check(inbox.chat(777).size() == 2, "per-chat filter works");
        check(inbox.latest().message_id == 42 && inbox.latest().chat_id == 778,
              "latest reflects last insertion");
        inbox.clear();
        check(inbox.empty(), "clear empties inbox");
    }

    // ---- 3. Offline queue ----
    {
        Outbox outbox;
        std::vector<std::string> delivered_order;
        bool allow_delivery = true;
        outbox.deliver = [&](int64_t, int64_t, const std::string& body) {
            if (!allow_delivery) return false;
            delivered_order.push_back(body);
            return true;
        };

        // Offline: send enqueues, returns false.
        check(!outbox.send({1, 100, "one"}) && outbox.queued() == 1, "offline send queues");
        check(!outbox.send({1, 101, "two"}) && outbox.queued() == 2, "second offline send queues");
        check(outbox.front() && outbox.front()->body == "one", "FIFO: front is first sent");
        check(delivered_order.empty(), "nothing delivered while offline");

        // Reconnect flushes in order.
        check(outbox.set_connected(true) == 2, "reconnect flushes both");
        check(outbox.empty(), "queue empty after flush");
        check(delivered_order.size() == 2 && delivered_order[0] == "one" &&
              delivered_order[1] == "two", "flush preserves FIFO order");

        // Online success bypasses the queue.
        check(outbox.send({1, 102, "three"}) && outbox.empty(), "online send delivers immediately");

        // Offline again: failed sends still queue.
        allow_delivery = false;
        check(outbox.set_connected(false) == 0, "going offline delivers nothing");
        check(!outbox.send({1, 103, "four"}) && outbox.queued() == 1, "offline send queues even if delivery would fail");
        allow_delivery = true;
        check(outbox.set_connected(true) == 1, "reconnect flushes the queued item");
        check(outbox.empty(), "queue empty after flush");
    }
    {
        // Failed delivery stays at the head; next flush retries it first.
        Outbox outbox;
        int calls = 0;
        bool fail_first = true;
        outbox.deliver = [&](int64_t, int64_t, const std::string&) {
            ++calls;
            if (fail_first) { fail_first = false; return false; }
            return true;
        };
        outbox.set_connected(true);
        outbox.send({1, 200, "retry-me"});  // online, fails once -> queued
        check(outbox.queued() == 1, "failed delivery queued");
        check(outbox.set_connected(true) == 1, "next flush retries and succeeds");
        check(outbox.empty() && calls == 2, "retry happened exactly once");
        check(outbox.front() == nullptr, "front null when empty");
    }

    std::cout << (g_failures == 0 ? "RESULT: PASS (0 failures)\n"
                                  : "RESULT: FAIL (" + std::to_string(g_failures) + " failures)\n");
    return g_failures == 0 ? 0 : 1;
}
