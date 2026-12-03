#include "auth/CollaborationSession.hpp"
#include "account/CollaborationEvents.hpp"
#include "Check.hpp"
#include <nlohmann/json.hpp>

class FakeStream : public CollaborationStream {
public:
    bool connected = true;
    bool finished = false;
    bool cancelled = false;
    std::string error;
    std::vector<std::string> received, sent;
    bool Send(const std::string& line) override {
        if (finished || cancelled) return false;
        sent.push_back(line);
        return true;
    }
    std::vector<std::string> TakeLines() override {
        std::vector<std::string> result;
        result.swap(received);
        return result;
    }
    bool Connected() const override { return connected; }
    bool Finished() const override { return finished; }
    std::string Error() const override { return error; }
    void Cancel() override { cancelled = true; }
};

int main() {
    auto fake = std::make_unique<FakeStream>();
    auto* transport = fake.get();
    CollaborationSession session(std::move(fake));
    CHECK(session.Connected());
    CHECK(session.Submit("local"));
    auto outgoing = nlohmann::json::parse(transport->sent.at(0));
    CHECK(outgoing["update_id"] == 0);
    auto firstChunk = nlohmann::json::parse(outgoing["update"].get<std::string>());
    CHECK(firstChunk["index"] == 0 && firstChunk["count"] == 1);
    CHECK(firstChunk["data"] == "6c6f63616c");
    transport->received = {
        R"({"type":"update","serial_id":0,"update_data":"remote"})",
        R"({"type":"reserialize","serial_id":1,"update_id":0})",
        R"({"type":"reset","serial_id":2})",
        R"({"type":"update","serial_id":0,"update_data":"next"})"};
    bool reset = false;
    CHECK(session.Poll(reset) && !reset);
    CHECK(session.Poll(reset) && !reset);
    CHECK(session.HasThrough(2));
    CHECK(session.Poll(reset) && reset);
    CHECK((session.Ordered() == std::vector<std::string>{"remote", outgoing["update"].get<std::string>()}));
    CHECK(session.Poll(reset) && !reset);
    CHECK(session.Ordered().size() == 3 && session.Ordered().back() == "next");
    CHECK(!session.Poll(reset));
    transport->received = {"invalid"};
    CHECK(!session.Poll(reset));
    CHECK(transport->cancelled);
    CHECK(!session.Error().empty());
    CHECK(!session.Submit("ignored"));

    auto largeStream = std::make_unique<FakeStream>();
    auto* largeTransport = largeStream.get();
    CollaborationSession large(std::move(largeStream));
    CHECK(large.Submit(std::string(7000, 'x')));
    CHECK(largeTransport->sent.size() == 3);
    for (size_t i = 0; i < largeTransport->sent.size(); ++i) {
        auto frame = nlohmann::json::parse(largeTransport->sent[i]);
        CHECK(frame["update_id"] == i);
        auto chunk = nlohmann::json::parse(frame["update"].get<std::string>());
        CHECK(chunk["index"] == i && chunk["count"] == 3);
        CHECK(largeTransport->sent[i].size() < 8192);
    }
    std::vector<std::string> chunks;
    for (const auto& frame : largeTransport->sent)
        chunks.push_back(nlohmann::json::parse(frame)["update"].get<std::string>());
    std::vector<std::string> events;
    CHECK(ReassembleCollaborationEvents({chunks[0]}, events));
    CHECK(events.empty());
    CHECK(ReassembleCollaborationEvents(chunks, events));
    CHECK(events.size() == 1 && events[0] == std::string(7000, 'x'));
    auto malformed = chunks;
    malformed.push_back(chunks[0]);
    CHECK(!ReassembleCollaborationEvents(malformed, events));

    Canvas::StructureChange structure{Canvas::StructureChange::Kind::SetLayerVisibility, 2, 3, 0, false};
    auto structureJson = nlohmann::json::parse(EncodeStructureChange(structure));
    CHECK(structureJson["category"] == "structure");
    CHECK(structureJson["page"] == 2 && structureJson["index"] == 3 && structureJson["visible"] == false);
    DecodedCollaborationEvent decoded;
    CHECK(DecodeCollaborationEvent(EncodeStructureChange(structure), decoded));
    CHECK(decoded.structure.kind == Canvas::StructureChange::Kind::SetLayerVisibility);
    CHECK(decoded.structure.page == 2 && !decoded.structure.visible);
    CommentBoard::Change comment;
    comment.kind = CommentBoard::Change::Kind::AddThread;
    comment.threadId = 4;
    comment.messageId = 4;
    comment.thread.text = "hello";
    auto commentJson = nlohmann::json::parse(EncodeCommentChange(comment));
    CHECK(commentJson["thread_id"] == 4 && commentJson["thread"]["text"] == "hello");
    CHECK(DecodeCollaborationEvent(EncodeCommentChange(comment), decoded));
    CHECK(decoded.comment.threadId == 4 && decoded.comment.thread.text == "hello");
    CHECK(!DecodeCollaborationEvent("{}", decoded));

    auto editsStream = std::make_unique<FakeStream>();
    auto* editsTransport = editsStream.get();
    CollaborationSession edits(std::move(editsStream));
    Canvas canvas;
    canvas.GetTree().SetChangeObserver([&](UndoTree::ChangeKind kind, const Action& action) {
        CHECK(edits.Submit(EncodeHistoryChange(kind, action)));
    });
    canvas.Comments().SetChangeObserver([&](const CommentBoard::Change& change) {
        CHECK(edits.Submit(EncodeCommentChange(change)));
    });
    canvas.SetStructureObserver([&](const Canvas::StructureChange& change) {
        CHECK(edits.Submit(EncodeStructureChange(change)));
    });
    CHECK(canvas.AddStroke(Tool::Pen, Color(0x123456), 2, {{0, 0}, {10, 10}}));
    const Action& strokeAction = *canvas.GetTree().GetCurrent()->action;
    CHECK(DecodeCollaborationEvent(EncodeHistoryChange(UndoTree::ChangeKind::Add, strokeAction), decoded));
    CHECK(decoded.action.itemId == strokeAction.itemId);
    CHECK(std::get<StrokeData>(decoded.action.data).points.size() == 2);
    canvas.Undo();
    canvas.Comments().Add(0, 0, 0, {"user", "User"}, "hello", 1);
    canvas.addLayer();
    CHECK(editsTransport->sent.size() == 4);
    for (size_t i = 0; i < editsTransport->sent.size(); ++i)
        CHECK(nlohmann::json::parse(editsTransport->sent[i])["update_id"] == i);

    auto failed = std::make_unique<FakeStream>();
    failed->finished = true;
    failed->connected = false;
    failed->error = "connection refused";
    CollaborationSession disconnected(std::move(failed));
    CHECK(disconnected.Finished());
    CHECK(!disconnected.Connected());
    CHECK(disconnected.Error() == "connection refused");
    // Two editors append at the same index. Subsequent strokes follow
    // the page's identity when the server orders the two inserts.
    Canvas base, alice, bob, merged;
    base.InitializeCollaborationLayout();
    alice.CopyDocumentFrom(base);
    bob.CopyDocumentFrom(base);
    alice.UseCollaborationIds(true);
    bob.UseCollaborationIds(true);
    std::vector<std::string> aliceFrames, bobFrames;
    auto capture = [](Canvas& canvas, std::vector<std::string>& frames) {
        canvas.SetStructureObserver([&](const Canvas::StructureChange& c) {
            frames.push_back(EncodeStructureChange(c));
        });
        canvas.GetTree().SetChangeObserver([&](UndoTree::ChangeKind kind, const Action& action) {
            frames.push_back(EncodeHistoryChange(kind, action, &canvas));
        });
        canvas.Comments().SetChangeObserver([&](const CommentBoard::Change& c) {
            frames.push_back(EncodeCommentChange(c, &canvas));
        });
    };
    capture(alice, aliceFrames);
    capture(bob, bobFrames);
    alice.newPage();
    bob.newPage();
    alice.addLayer();
    alice.setLayerVisible(0, false);
    CHECK(alice.AddStroke(Tool::Pen, Color(0x112233), 2, {{0, 0}, {3, 3}}));
    CHECK(bob.AddStroke(Tool::Pen, Color(0x446688), 2, {{5, 5}, {9, 9}}));
    bob.Comments().Add(1, 1, 1, {"bob", "Bob"}, "On Bob's page", 1);
    alice.Undo();
    auto replayStream = std::make_unique<FakeStream>();
    auto* replayTransport = replayStream.get();
    CollaborationSession replay(std::move(replayStream));
    auto otherStream = std::make_unique<FakeStream>();
    auto* otherTransport = otherStream.get();
    CollaborationSession other(std::move(otherStream));
    for (const auto& event : aliceFrames) CHECK(replay.Submit(event));
    for (const auto& event : bobFrames) CHECK(other.Submit(event));
    CHECK(ReplayCollaboration(base, replay.Ordered(), merged));
    CHECK(merged.pageCount() == 2); // optimistic local page
    CHECK(merged.page(1).layers[1].strokes.empty()); // optimistic local undo

    // Bob's concurrent stroke lands between Alice's stroke and Alice's undo.
    const std::vector<std::pair<bool, size_t>> deliveries = {
        {false, 0}, {true, 0}, {true, 1}, {true, 2},
        {true, 3}, {false, 1}, {false, 2}, {true, 4},
    };
    for (size_t serial = 0; serial < deliveries.size(); ++serial) {
        auto [fromAlice, predicted] = deliveries[serial];
        auto* sender = fromAlice ? replayTransport : otherTransport;
        auto* recipient = fromAlice ? otherTransport : replayTransport;
        auto frame = nlohmann::json::parse(sender->sent[predicted]);
        sender->received.push_back(nlohmann::json{
            {"type", serial == predicted ? "acknowledge" : "reserialize"},
            {"update_id", predicted}, {"serial_id", serial}}.dump());
        recipient->received.push_back(nlohmann::json{
            {"type", "update"}, {"serial_id", serial}, {"update_data", frame["update"]}}.dump());
    }
    while (replay.Poll(reset)) {}
    while (other.Poll(reset)) {}
    CHECK(replay.HasThrough(deliveries.size()) && !replay.HasPending());
    CHECK(other.HasThrough(deliveries.size()) && !other.HasPending());
    CHECK(replay.Ordered() == other.Ordered());
    CHECK(ReplayCollaboration(base, replay.Ordered(), merged));
    CHECK(merged.pageCount() == 3);
    if (merged.pageCount() == 3) {
        CHECK(merged.page(1).layers[0].strokes.size() == 1);
        CHECK(merged.page(2).layers.size() == 2 && !merged.page(2).layers[0].visible);
        CHECK(merged.page(2).layers[1].strokes.empty());
        CHECK(merged.Comments().All().size() == 1 && merged.Comments().All()[0].page == 1);
    }
    return CheckResult("CollaborationSessionTests");
}
