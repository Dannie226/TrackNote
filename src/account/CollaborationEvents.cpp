#include "account/CollaborationEvents.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <nlohmann/json.hpp>
#include <stdexcept>

using nlohmann::json;
namespace {
json Vec(Vector2 p) { return json::array({p.x, p.y}); }
json Col(Color c) { return json::array({c.r, c.g, c.b, c.a}); }
json PersonData(const Person& p) { return {{"id", p.id}, {"name", p.name}}; }
json Box(const TextBoxState& b) {
    return {{"position", Vec(b.position)},
            {"width", b.width},
            {"size", b.size},
            {"fixed_width", b.fixedWidth},
            {"text", b.text}};
}
json ActionDataJson(const Action& a, const Canvas* canvas = nullptr) {
    json result = {{"id", a.itemId},
                   {"page", a.pageNumber},
                   {"layer", a.layerNumber},
                   {"type", a.data.index()}};
    uint64_t pageId = a.collaborationPage;
    uint64_t layerId = a.collaborationLayer;
    if (canvas && !pageId &&
        a.pageNumber < static_cast<uint32_t>(canvas->pageCount())) {
        const auto& page = canvas->page(a.pageNumber);
        pageId = page.collaborationId;
        if (a.layerNumber < page.layers.size())
            layerId = page.layers[a.layerNumber].collaborationId;
    }
    if (canvas && pageId) {
        result["page_id"] = pageId;
        result["layer_id"] = layerId;
    }
    switch (a.data.index()) {
    case 1: {
        const auto& d = std::get<StrokeData>(a.data);
        json points = json::array();
        for (auto p : d.points)
            points.push_back(Vec(p));
        result["data"] = {{"width", d.strokeWidth},
                          {"points", points},
                          {"color", Col(d.strokeColor)},
                          {"tool", static_cast<int>(d.strokeType)}};
        break;
    }
    case 2: {
        const auto& d = std::get<BoxData>(a.data);
        result["data"] = {{"position", Vec(d.position)}, {"size", Vec(d.size)}};
        break;
    }
    case 3: {
        const auto& d = std::get<EllipseData>(a.data);
        result["data"] = {{"position", Vec(d.position)}, {"size", Vec(d.size)}};
        break;
    }
    case 4:
        result["data"] = Vec(std::get<MoveData>(a.data).positionDelta);
        break;
    case 5:
        result["data"] = Vec(std::get<ResizeData>(a.data).sizeDelta);
        break;
    case 6: {
        const auto& d = std::get<RecolorData>(a.data);
        result["data"] = {{"before", Col(d.previous)},
                          {"after", Col(d.current)}};
        break;
    }
    case 8: {
        result["data"] = json::array();
        for (const auto& child : std::get<GroupData>(a.data).actions)
            result["data"].push_back(ActionDataJson(child, canvas));
        break;
    }
    case 9: {
        const auto& p = std::get<ShapeData>(a.data).params;
        result["data"] = {{"kind", static_cast<int>(p.kind)},
                          {"x", p.x},
                          {"y", p.y},
                          {"width", p.width},
                          {"height", p.height},
                          {"rotation", p.rotation},
                          {"points", p.points},
                          {"inner_ratio", p.innerRatio},
                          {"direction", static_cast<int>(p.direction)},
                          {"border_color", Col(p.borderColor)},
                          {"border_width", p.borderWidth},
                          {"filled", p.filled},
                          {"fill_color", Col(p.fillColor)}};
        break;
    }
    case 10: {
        const auto& d = std::get<TextBoxData>(a.data);
        result["data"] = {{"before", Box(d.before)}, {"after", Box(d.after)}};
        break;
    }
    }
    return result;
}
json Thread(const Comment& c) {
    json replies = json::array();
    for (const auto& r : c.replies)
        replies.push_back({{"id", r.id},
                           {"author", PersonData(r.author)},
                           {"created_at", r.createdAt},
                           {"edited_at", r.editedAt},
                           {"text", r.text}});
    return {{"id", c.id},
            {"page", c.page},
            {"x", c.x},
            {"y", c.y},
            {"author", PersonData(c.author)},
            {"created_at", c.createdAt},
            {"edited_at", c.editedAt},
            {"text", c.text},
            {"resolved", c.resolved},
            {"resolved_at", c.resolvedAt},
            {"resolved_by", PersonData(c.resolvedBy)},
            {"replies", replies}};
}
} // namespace

std::string EncodeHistoryChange(UndoTree::ChangeKind kind, const Action& action,
                                const Canvas* canvas) {
    return json{{"version", 1},
                {"category", "history"},
                {"operation", static_cast<int>(kind)},
                {"action", ActionDataJson(action, canvas)}}
        .dump();
}
std::string EncodeCommentChange(const CommentBoard::Change& c,
                                const Canvas* canvas) {
    auto pageId = canvas && c.page >= 0 && c.page < canvas->pageCount()
                      ? canvas->page(c.page).collaborationId
                      : 0;
    return json{{"version", 1},
                {"category", "comment"},
                {"operation", static_cast<int>(c.kind)},
                {"thread_id", c.threadId},
                {"message_id", c.messageId},
                {"page", c.page},
                {"page_id", pageId},
                {"thread", Thread(c.thread)}}
        .dump();
}
std::string EncodeStructureChange(const Canvas::StructureChange& c) {
    return json{{"version", 1},
                {"category", "structure"},
                {"operation", static_cast<int>(c.kind)},
                {"page", c.page},
                {"index", c.index},
                {"destination", c.destination},
                {"visible", c.visible},
                {"page_id", c.pageId},
                {"layer_id", c.layerId},
                {"destination_id", c.destinationId}}
        .dump();
}

bool ReassembleCollaborationEvents(const std::vector<std::string>& chunks,
                                   std::vector<std::string>& events,
                                   bool requireComplete) {
    struct Assembly {
        std::map<size_t, std::string> parts;
        size_t expected = 0;
        size_t bytes = 0;
    };
    std::map<std::string, Assembly> assemblies;
    std::vector<std::string> result;
    constexpr size_t maxEventBytes = 16 * 1024 * 1024;
    try {
        for (const auto& raw : chunks) {
            auto chunk = json::parse(raw);
            if (!chunk.is_object() || chunk.at("version") != 1 ||
                !chunk.at("chunk_id").is_string() ||
                !chunk.at("index").is_number_unsigned() ||
                !chunk.at("count").is_number_unsigned() ||
                !chunk.at("data").is_string())
                return false;
            std::string id = chunk.at("chunk_id").get<std::string>();
            uint64_t count = chunk.at("count").get<uint64_t>();
            uint64_t index = chunk.at("index").get<uint64_t>();
            std::string hex = chunk.at("data").get<std::string>();
            if (id.empty() || id.size() > 128 || count == 0 || count > 6000 ||
                index >= count || hex.size() > 6000 || hex.size() % 2)
                return false;
            std::string part;
            part.reserve(hex.size() / 2);
            auto nibble = [](char c) -> int {
                if (c >= '0' && c <= '9')
                    return c - '0';
                if (c >= 'a' && c <= 'f')
                    return c - 'a' + 10;
                return -1;
            };
            for (size_t i = 0; i < hex.size(); i += 2) {
                int high = nibble(hex[i]), low = nibble(hex[i + 1]);
                if (high < 0 || low < 0)
                    return false;
                part.push_back(static_cast<char>((high << 4) | low));
            }
            auto [it, inserted] = assemblies.try_emplace(id);
            auto& assembly = it->second;
            if (inserted)
                assembly.expected = static_cast<size_t>(count);
            if (assembly.expected != count || assembly.parts.count(index) ||
                assembly.bytes > maxEventBytes - part.size())
                return false;
            assembly.bytes += part.size();
            assembly.parts.emplace(index, std::move(part));
            if (assembly.parts.size() == count) {
                std::string event;
                event.reserve(assembly.bytes);
                for (const auto& entry : assembly.parts)
                    event += entry.second;
                result.push_back(std::move(event));
            }
        }
    } catch (const std::exception&) {
        return false;
    }
    if (requireComplete)
        for (const auto& entry : assemblies)
            if (entry.second.expected != entry.second.parts.size())
                return false;
    events = std::move(result);
    return true;
}

namespace {
double Number(const json& value) {
    double result = value.get<double>();
    if (!std::isfinite(result) || std::abs(result) > 1000000000.0)
        throw std::invalid_argument("number out of range");
    return result;
}
Vector2 ReadVec(const json& value) {
    if (!value.is_array() || value.size() != 2)
        throw std::invalid_argument("vector");
    return Vector2(Number(value[0]), Number(value[1]));
}
Color ReadColor(const json& value) {
    if (!value.is_array() || value.size() != 4)
        throw std::invalid_argument("color");
    int channel[4];
    for (int i = 0; i < 4; ++i) {
        channel[i] = value[i].get<int>();
        if (channel[i] < 0 || channel[i] > 255)
            throw std::invalid_argument("color");
    }
    return Color(channel[0], channel[1], channel[2], channel[3]);
}
TextBoxState ReadBox(const json& value) {
    TextBoxState box;
    box.position = ReadVec(value.at("position"));
    box.width = Number(value.at("width"));
    box.size = Number(value.at("size"));
    box.fixedWidth = value.at("fixed_width").get<bool>();
    box.text = value.at("text").get<std::string>();
    return box;
}
Action ReadAction(const json& value, unsigned depth = 0);
Action ReadActionData(const json& value, unsigned depth) {
    if (depth > 16)
        throw std::invalid_argument("group nesting");
    uint64_t id = value.at("id").get<uint64_t>();
    uint32_t page = value.at("page").get<uint32_t>();
    uint32_t layer = value.at("layer").get<uint32_t>();
    if (page > 10000 || layer > 1000)
        throw std::invalid_argument("location");
    int type = value.at("type").get<int>();
    switch (type) {
    case 0:
        return Action(id, std::monostate{}, page, layer);
    case 1: {
        const auto& d = value.at("data");
        StrokeData stroke;
        stroke.strokeWidth = Number(d.at("width"));
        stroke.strokeColor = ReadColor(d.at("color"));
        int tool = d.at("tool").get<int>();
        if (tool < 0 || tool >= kToolCount)
            throw std::invalid_argument("tool");
        stroke.strokeType = static_cast<Tool>(tool);
        const auto& points = d.at("points");
        if (!points.is_array() || points.size() > 1000000)
            throw std::invalid_argument("points");
        for (const auto& point : points)
            stroke.points.push_back(ReadVec(point));
        return Action(id, std::move(stroke), page, layer);
    }
    case 2: {
        BoxData d;
        d.position = ReadVec(value.at("data").at("position"));
        d.size = ReadVec(value.at("data").at("size"));
        return Action(id, d, page, layer);
    }
    case 3: {
        EllipseData d;
        d.position = ReadVec(value.at("data").at("position"));
        d.size = ReadVec(value.at("data").at("size"));
        return Action(id, d, page, layer);
    }
    case 4:
        return Action(id, MoveData{ReadVec(value.at("data"))}, page, layer);
    case 5:
        return Action(id, ResizeData{ReadVec(value.at("data"))}, page, layer);
    case 6:
        return Action(id,
                      RecolorData{ReadColor(value.at("data").at("before")),
                                  ReadColor(value.at("data").at("after"))},
                      page, layer);
    case 7:
        return Action(id, DeleteData{}, page, layer);
    case 8: {
        const auto& list = value.at("data");
        if (!list.is_array() || list.size() > 100000)
            throw std::invalid_argument("group");
        GroupData group;
        for (const auto& child : list)
            group.actions.push_back(ReadAction(child, depth + 1));
        return Action(id, std::move(group), page, layer);
    }
    case 9: {
        const auto& d = value.at("data");
        ShapeParams p;
        int kind = d.at("kind").get<int>(), dir = d.at("direction").get<int>();
        if (kind < 0 || kind >= kShapeKindCount || dir < 0 || dir > 3)
            throw std::invalid_argument("shape");
        p.kind = static_cast<ShapeKind>(kind);
        p.direction = static_cast<ArrowDirection>(dir);
        p.x = Number(d.at("x"));
        p.y = Number(d.at("y"));
        p.width = Number(d.at("width"));
        p.height = Number(d.at("height"));
        p.rotation = Number(d.at("rotation"));
        p.points = d.at("points").get<int>();
        if (p.points < 0 || p.points > 256)
            throw std::invalid_argument("shape points");
        p.innerRatio = Number(d.at("inner_ratio"));
        p.borderColor = ReadColor(d.at("border_color"));
        p.borderWidth = Number(d.at("border_width"));
        p.filled = d.at("filled").get<bool>();
        p.fillColor = ReadColor(d.at("fill_color"));
        return Action(id, ShapeData{p}, page, layer);
    }
    case 10: {
        const auto& d = value.at("data");
        return Action(
            id, TextBoxData{ReadBox(d.at("before")), ReadBox(d.at("after"))},
            page, layer);
    }
    default:
        throw std::invalid_argument("action type");
    }
}
Action ReadAction(const json& value, unsigned depth) {
    auto action = ReadActionData(value, depth);
    action.collaborationPage = value.value("page_id", uint64_t{0});
    action.collaborationLayer = value.value("layer_id", uint64_t{0});
    return action;
}

bool RemapLocation(Action& action, const Canvas& canvas) {
    if (auto* group = std::get_if<GroupData>(&action.data)) {
        auto& children = group->actions;
        children.erase(std::remove_if(children.begin(), children.end(),
                                      [&](Action& child) {
                                          return !RemapLocation(child, canvas);
                                      }),
                       children.end());
        return !children.empty();
    }
    if (std::holds_alternative<DeleteData>(action.data) ||
        std::holds_alternative<MoveData>(action.data))
        return true;
    int page = action.collaborationPage
                   ? canvas.FindPage(action.collaborationPage)
                   : static_cast<int>(action.pageNumber);
    if (page < 0 || page >= canvas.pageCount())
        return false;
    action.pageNumber = page;
    if (action.collaborationLayer &&
        !std::holds_alternative<TextBoxData>(action.data)) {
        int layer = canvas.FindLayer(page, action.collaborationLayer);
        if (layer < 0)
            return false;
        action.layerNumber = layer;
    }
    return std::holds_alternative<TextBoxData>(action.data) ||
           action.layerNumber < canvas.page(page).layers.size();
}

Person ReadPerson(const json& value) {
    return {value.at("id").get<std::string>(),
            value.at("name").get<std::string>()};
}
Comment ReadThread(const json& value) {
    Comment c;
    c.id = value.at("id").get<uint64_t>();
    c.page = value.at("page").get<int>();
    c.x = Number(value.at("x"));
    c.y = Number(value.at("y"));
    c.author = ReadPerson(value.at("author"));
    c.createdAt = value.at("created_at").get<int64_t>();
    c.editedAt = value.at("edited_at").get<int64_t>();
    c.text = value.at("text").get<std::string>();
    c.resolved = value.at("resolved").get<bool>();
    c.resolvedAt = value.at("resolved_at").get<int64_t>();
    c.resolvedBy = ReadPerson(value.at("resolved_by"));
    const auto& replies = value.at("replies");
    if (!replies.is_array() || replies.size() > 100000)
        throw std::invalid_argument("replies");
    for (const auto& v : replies) {
        CommentReply r;
        r.id = v.at("id").get<uint64_t>();
        r.author = ReadPerson(v.at("author"));
        r.createdAt = v.at("created_at").get<int64_t>();
        r.editedAt = v.at("edited_at").get<int64_t>();
        r.text = v.at("text").get<std::string>();
        c.replies.push_back(std::move(r));
    }
    return c;
}
} // namespace

bool DecodeCollaborationEvent(const std::string& encoded,
                              DecodedCollaborationEvent& out) {
    try {
        auto v = json::parse(encoded);
        if (v.at("version") != 1)
            return false;
        auto category = v.at("category").get<std::string>();
        int operation = v.at("operation").get<int>();
        DecodedCollaborationEvent event;
        if (category == "history") {
            if (operation < 0 || operation > 2)
                return false;
            event.category = DecodedCollaborationEvent::Category::History;
            event.historyKind = static_cast<UndoTree::ChangeKind>(operation);
            event.action = ReadAction(v.at("action"));
        } else if (category == "comment") {
            if (operation < 0 || operation > 7)
                return false;
            event.category = DecodedCollaborationEvent::Category::Comment;
            event.comment.kind =
                static_cast<CommentBoard::Change::Kind>(operation);
            event.comment.threadId = v.at("thread_id").get<uint64_t>();
            event.comment.messageId = v.at("message_id").get<uint64_t>();
            event.comment.page = v.at("page").get<int>();
            event.comment.thread = ReadThread(v.at("thread"));
            event.commentPageId = v.value("page_id", uint64_t{0});
        } else if (category == "structure") {
            if (operation < 0 || operation > 5)
                return false;
            event.category = DecodedCollaborationEvent::Category::Structure;
            event.structure.kind =
                static_cast<Canvas::StructureChange::Kind>(operation);
            event.structure.page = v.at("page").get<int>();
            event.structure.index = v.at("index").get<int>();
            event.structure.destination = v.at("destination").get<int>();
            event.structure.visible = v.at("visible").get<bool>();
            event.structure.pageId = v.value("page_id", uint64_t{0});
            event.structure.layerId = v.value("layer_id", uint64_t{0});
            event.structure.destinationId =
                v.value("destination_id", uint64_t{0});
            if (event.structure.page < 0 || event.structure.page > 10000 ||
                event.structure.index < 0 || event.structure.index > 1000 ||
                event.structure.destination < 0 ||
                event.structure.destination > 1000)
                return false;
        } else
            return false;
        out = std::move(event);
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

bool ReplayCollaboration(const Canvas& baseline,
                         const std::vector<std::string>& chunks, Canvas& result,
                         size_t savedEvents) {
    std::vector<std::string> events;
    if (!ReassembleCollaborationEvents(chunks, events))
        return false;
    result.CopyDocumentFrom(baseline);
    for (size_t i = 0; i < events.size(); ++i) {
        DecodedCollaborationEvent event;
        if (!DecodeCollaborationEvent(events[i], event))
            return false;
        switch (event.category) {
        case DecodedCollaborationEvent::Category::History: {
            if (!RemapLocation(event.action, result))
                break;
            auto& tree = result.GetTree();
            auto current = tree.GetCurrent();
            auto actionKey = ActionDataJson(event.action);
            if (event.historyKind == UndoTree::ChangeKind::Undo &&
                tree.CanUndo() &&
                ActionDataJson(*current->action) == actionKey) {
                result.Undo();
            } else if (event.historyKind == UndoTree::ChangeKind::Redo &&
                       tree.CanRedo() &&
                       ActionDataJson(
                           *current->children[current->redoIndex]->action) ==
                           actionKey) {
                result.Redo();
            } else {
                result.ApplyRemoteHistory(event.historyKind,
                                          std::move(event.action));
            }
            break;
        }
        case DecodedCollaborationEvent::Category::Comment:
            // A concurrent delete can remove the target of a later edit.
            if (event.commentPageId &&
                event.comment.kind == CommentBoard::Change::Kind::AddThread) {
                int page = result.FindPage(event.commentPageId);
                if (page < 0)
                    break;
                event.comment.thread.page = page;
            }
            result.Comments().ApplyRemote(event.comment);
            break;
        case DecodedCollaborationEvent::Category::Structure:
            result.ApplyRemoteStructure(event.structure);
            break;
        }
        if (i + 1 == savedEvents)
            result.MarkSaved();
    }
    return true;
}
