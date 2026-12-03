#include "Tree.hpp"
#include <algorithm>
#include <random>
#include <stdexcept>
#include <variant>

UndoTree::UndoTree()
    : root(MakeShared<Node>(std::move(Action(0, std::monostate{}, 0, 0)),
                            nullptr)),
      current(), nextItemId(1) {
    current = root;
}

void UndoTree::AddAction(Action a) {
    size_t childIndex = current->children.size();
    SharedRef<Node> newNode = MakeShared<Node>(std::move(a), current);
    current->children.emplace_back(std::move(newNode));

    current->nextAction = childIndex;
    current->redoIndex = childIndex + 1;
    current = current->children[childIndex];
    if (changeObserver)
        changeObserver(ChangeKind::Add, *current->action);
}

uint64_t UndoTree::GetItemID() {
    if (!collaborationIds)
        return nextItemId++;
    static thread_local std::mt19937_64 random(std::random_device{}());
    return (random() & ((uint64_t{1} << 62) - 1)) | (uint64_t{1} << 62);
}

SharedRef<UndoTree::Node> UndoTree::CopyFrom(const UndoTree& source,
                                             const SharedRef<Node>& saved) {
    SharedRef<Node> newSaved;
    root = MakeShared<Node>();
    std::vector<std::pair<SharedRef<Node>, SharedRef<Node>>> work{
        {source.root, root}};
    while (!work.empty()) {
        auto [original, copy] = std::move(work.back());
        work.pop_back();
        copy->action = original->action;
        copy->nextAction = original->nextAction;
        copy->redoIndex = original->redoIndex;
        if (original == saved)
            newSaved = copy;
        if (original == source.current)
            current = copy;
        for (const auto& child : original->children) {
            auto node = MakeShared<Node>();
            node->parentRef = WeakRef<Node>(copy);
            copy->children.push_back(node);
            work.emplace_back(child, node);
        }
    }
    nextItemId = source.nextItemId;
    layout = source.layout;
    layoutLocations = source.layoutLocations;
    return newSaved;
}

bool UndoTree::CanUndo() const { return current.Data() != root.Data(); }
bool UndoTree::CanRedo() const {
    return current->redoIndex != current->children.size();
}

SharedRef<Action> UndoTree::Undo() {
    if (current == root) {
        throw std::logic_error("Undo tree is empty");
    }

    SharedRef<Node> undone = current;

    current = current->parentRef.Lock();
    current->redoIndex = current->nextAction;
    current->nextAction = current->children.size();

    if (changeObserver)
        changeObserver(ChangeKind::Undo, *undone->action);
    return undone->action;
}

SharedRef<Action> UndoTree::Redo() {
    size_t redoIndex = current->redoIndex;
    size_t childSize = current->children.size();

    if (redoIndex == childSize) {
        throw std::logic_error("No redo action exists");
    }

    SharedRef<Node> next = current->children[redoIndex];
    current->nextAction = redoIndex;
    current->redoIndex = childSize;

    current = next;

    if (changeObserver)
        changeObserver(ChangeKind::Redo, *next->action);
    return next->action;
}

void UndoTree::GotoNode(SharedRef<Node> node,
                        std::vector<SharedRef<Action>>& undos,
                        std::vector<SharedRef<Action>>& redos) {
    undos.clear();
    redos.clear();

    if (!node) {
        throw std::invalid_argument("Node cannot be empty");
    }

    std::vector<SharedRef<Node>> nodeParents;

    // Loop up through the tree to get a lowest common
    // ancestor between the node and current
    SharedRef<Node> tail = node;

    while (tail) {
        nodeParents.push_back(tail);
        tail = tail->parentRef.Lock();
    }

    // Put root at start so that I can more easily
    // remove the common ancestors
    std::reverse(nodeParents.begin(), nodeParents.end());

    if (nodeParents[0] != root) {
        throw std::invalid_argument("Node is not in this tree");
    }

    std::vector<SharedRef<Node>> currentParents;
    tail = current;

    while (tail) {
        currentParents.push_back(tail);
        tail = tail->parentRef.Lock();
    }

    std::reverse(currentParents.begin(), currentParents.end());

    size_t maxIter = std::min(nodeParents.size(), currentParents.size());
    size_t sameDepth = 1;

    // Find out how many ancestors are the same
    for (; sameDepth < maxIter &&
           currentParents[sameDepth] == nodeParents[sameDepth];
         sameDepth++) {
    }

    // Get a pointer to the last common ancestor
    SharedRef<Node> lca = nodeParents[sameDepth - 1];

    // Remove undos and redos that will be common between the two
    currentParents.erase(currentParents.begin(),
                         currentParents.begin() + sameDepth);
    nodeParents.erase(nodeParents.begin(), nodeParents.begin() + sameDepth);

    // Leave the current branch the way Undo does, deepest first
    for (size_t i = currentParents.size(); i > 0; i--) {
        SharedRef<Node> p = currentParents[i - 1]->parentRef.Lock();
        p->redoIndex = p->nextAction;
        p->nextAction = p->children.size();
    }

    // Then follow the new branch down the way Redo does
    for (auto& n : nodeParents) {
        SharedRef<Node> p = n->parentRef.Lock();
        for (size_t i = 0; i < p->children.size(); i++) {
            if (p->children[i] == n) {
                p->nextAction = i;
                p->redoIndex = p->children.size();
                break;
            }
        }
    }

    undos.reserve(currentParents.size());

    // Need to reverse undos because it is from the LCA down to current,
    // but undos work in the reverse direction
    std::reverse(currentParents.begin(), currentParents.end());

    for (auto& n : currentParents) {
        undos.push_back(n->action);
    }

    redos.reserve(nodeParents.size());

    for (auto& n : nodeParents) {
        redos.push_back(n->action);
    }

    // Finally, update the current node
    // to be the set node
    current = node;
    if (changeObserver) {
        for (const auto& action : undos)
            changeObserver(ChangeKind::Undo, *action);
        for (const auto& action : redos)
            changeObserver(ChangeKind::Redo, *action);
    }
}
