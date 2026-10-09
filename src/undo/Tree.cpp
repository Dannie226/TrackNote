#include "Tree.hpp"
#include <algorithm>
#include <stdexcept>

UndoTree::UndoTree() : root(nullptr), current(nullptr), nextItemId(1) {}

UndoTree::~UndoTree() {
    std::vector<Node*> children;

    if (root == nullptr) {
        return;
    }

    children.push_back(root);

    while (!children.empty()) {
        Node* c = children.back();
        children.pop_back();

        for (auto ch : c->children) {
            children.push_back(ch);
        }

        delete c;
    }
}

void UndoTree::AddAction(Action a) {
    if (current == nullptr) {
        root = new Node(std::move(a), nullptr);
        current = root;
        return;
    } else {
        size_t childIndex = current->children.size();
        Node* newNode = new Node(std::move(a), current);
        current->children.emplace_back(newNode);

        current->nextAction = childIndex;
        current->redoIndex = childIndex + 1;
        current = current->children[childIndex];
    }
}

size_t UndoTree::GetItemID() { return nextItemId++; }

bool UndoTree::CanUndo() const { return current == nullptr; }
bool UndoTree::CanRedo() const {
    if (current == nullptr) {
        return false;
    }

    return current->redoIndex != current->children.size();
}

const Action& UndoTree::Undo() {
    if (current == nullptr) {
        throw std::logic_error("Undo tree is empty");
    }

    Node* undone = current;

    current = current->parentRef;
    current->redoIndex = current->nextAction;
    current->nextAction = current->children.size();

    return undone->action;
}

const Action& UndoTree::Redo() {
    if (current == nullptr) {
        throw std::logic_error("Undo tree is empty");
    }

    size_t redoIndex = current->redoIndex;
    size_t childSize = current->children.size();

    if (redoIndex == childSize) {
        throw std::logic_error("No redo action exists");
    }

    Node* next = current->children[redoIndex];
    current->nextAction = redoIndex;
    current->redoIndex = childSize;

    current = next;

    return next->action;
}

void UndoTree::GotoNode(Node* node, std::vector<const Action*>& undos,
                        std::vector<const Action*>& redos) {
    undos.clear();
    redos.clear();

    if (node == nullptr) {
        throw std::invalid_argument("Node cannot be null");
    }

    // Loop up through the tree to get a lowest common
    // ancestor between the node and current
    Node* tail = node;

    while (tail != nullptr) {
        redos.push_back(&tail->action);
        tail = tail->parentRef;
    }

    // Put root at start so that I can more easily
    // remove the common ancestors
    std::reverse(redos.begin(), redos.end());

    if (redos[0] != &root->action) {
        throw std::invalid_argument("Node is not in this tree");
    }

    tail = current;

    while (tail != nullptr) {
        undos.push_back(&tail->action);
        tail = tail->parentRef;
    }

    std::reverse(undos.begin(), undos.end());

    size_t maxIter = std::min(redos.size(), undos.size());
    size_t sameDepth = 1;

    // Find out how many ancestors are the same
    for (; sameDepth < maxIter && undos[sameDepth] == redos[sameDepth];
         sameDepth++) {
    }

    // Get a pointer to the last common ancestor
    Node* lca = (Node*)(((char*)redos[sameDepth - 1]) - offsetof(Node, action));

    // Remove undos and redos that will be common between the two
    undos.erase(undos.begin(), undos.begin() + sameDepth);
    redos.erase(redos.begin(), redos.begin() + sameDepth);

    // Update tree redos to point to the current
    // node
    // This can help with optimizing redos later
    // in the process
    for (size_t i = 0; i < undos.size(); i++) {
        Node* p = current->parentRef;
        p->redoIndex = p->nextAction;
        p->nextAction = p->children.size();
    }

    // Update the node ancestors to set actions
    // down to the set node
    // The previous tree resetting can help
    // here because if the redo index already points
    // at the right action, I don't have to find the
    // right action.
    for (auto p : redos) {
        size_t s = lca->children.size();

        if (lca->redoIndex != s) {
            if (&lca->children[lca->redoIndex]->action == p) {
                lca->nextAction = lca->redoIndex;
                lca->redoIndex = s;
            }
        }

        for (size_t i = 0; i < s; i++) {
            Node* c = lca->children[i];

            if (p == &c->action) {
                lca->nextAction = i;
                lca->redoIndex = s;
                lca = c;
                break;
            }
        }
    }

    // Reverse undos so you can just iterate over
    // the undos in order, then iterate over the
    // redos in order
    std::reverse(undos.begin(), undos.end());

    // Finally, update the current node
    // to be the set node
    current = node;
}
