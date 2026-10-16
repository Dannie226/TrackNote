#include "Tree.hpp"
#include <algorithm>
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
}

size_t UndoTree::GetItemID() { return nextItemId++; }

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

    // Update tree redos to point to the current
    // node
    // This can help with optimizing redos later
    // in the process
    for (size_t i = 0; i < currentParents.size(); i++) {
        SharedRef<Node> p = current->parentRef.Lock();
        p->redoIndex = p->nextAction;
        p->nextAction = p->children.size();
    }

    // Update the node ancestors to set actions
    // down to the set node
    // The previous tree resetting can help
    // here because if the redo index already points
    // at the right action, I don't have to find the
    // right action.
    for (auto& p : nodeParents) {
        size_t s = lca->children.size();

        if (lca->redoIndex != s) {
            if (lca->children[lca->redoIndex]->action == p->action) {
                lca->nextAction = lca->redoIndex;
                lca->redoIndex = s;
                continue;
            }
        }

        for (size_t i = 0; i < s; i++) {
            SharedRef<Node> c = lca->children[i];

            if (p->action == c->action) {
                lca->nextAction = i;
                lca->redoIndex = s;
                lca = c;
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
}
