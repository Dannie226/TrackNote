#pragma once

#include "../ref/SharedRef.hpp"
#include "./Action.hpp"

#include <functional>

class FileParser;

class UndoTree {
public:
    enum class ChangeKind { Add, Undo, Redo };
    using ChangeObserver = std::function<void(ChangeKind, const Action&)>;
    struct Node {
    public:
        SharedRef<Action> action;
        size_t redoIndex;
        size_t nextAction;
        WeakRef<Node> parentRef;
        std::vector<SharedRef<Node>> children;

        Node() : redoIndex(0), nextAction(0), parentRef() {}
        Node(Action a, const SharedRef<Node>& parent)
            : action(std::move(MakeShared<Action>(std::move(a)))), redoIndex(0),
              nextAction(0), parentRef(parent) {}
    };

    struct LayerLayout {
        std::string name;
        bool visible = true;
        std::vector<uint64_t> strokes;
        uint64_t id = 0;
    };
    struct PageLayout {
        std::vector<LayerLayout> layers;
        std::vector<uint64_t> textBoxes;
        uint64_t id = 0;
    };
    struct ItemLocation {
        uint64_t id;
        int page;
        int layer;
    };
    std::vector<PageLayout> layout;
    std::vector<ItemLocation> layoutLocations;

    UndoTree();
    UndoTree(SharedRef<Node> root, SharedRef<Node> current,
             uint64_t nextItemId);
    UndoTree(const UndoTree&) = delete;
    UndoTree(UndoTree&&) = delete;

    UndoTree& operator=(const UndoTree&) = delete;
    UndoTree& operator=(UndoTree&&) = delete;

    /*
     * Adds an action to the tree
     */
    void AddAction(Action a);

    // Invoked after a user-visible history operation. The action is only
    // borrowed for the duration of the call. Observers must not mutate the
    // tree reentrantly.
    void SetChangeObserver(ChangeObserver observer) {
        changeObserver = std::move(observer);
    }

    /*
     * Get's an item ID for creating an action.
     * The intention is that you get an item id
     * for a new item. This is when you create
     * something like a box, ellipse, or stroke.
     * Moves should include the item id of the thing
     * being moved
     */
    uint64_t GetItemID();
    void UseCollaborationIds(bool enabled) { collaborationIds = enabled; }
    SharedRef<Node> CopyFrom(const UndoTree& source,
                             const SharedRef<Node>& saved);

    /*
     * Undoes an action, and returns the action that was undone
     */
    SharedRef<Action> Undo();

    /*
     * Redoes an action, and returns the action that was redone
     */
    SharedRef<Action> Redo();

    SharedRef<Node> GetRoot() const { return root; }
    SharedRef<Node> GetCurrent() const { return current; }

    /*
     * Goes to a specific node in the tree, putting actions for
     * undoing and redoing in the provided vectors.
     * This function will clear the vectors before inserting.
     * To perform the action, perform the undos first, then
     * the redos
     * The pointers to the actions remain valid until a call to
     * AddAction
     */
    void GotoNode(SharedRef<Node> node, std::vector<SharedRef<Action>>& undos,
                  std::vector<SharedRef<Action>>& redos);

    bool CanUndo() const;
    bool CanRedo() const;

    /*
     * Does a preorder traversal of the tree
     * This traverses the full tree, including actions that are not
     * currently applied.
     * The template is a function template, it takes a shared reference
     * to the node that is being traversed over, it takes a depth
     * argument, saying how far down the tree you are, and it takes
     * an index argument telling you which child of the parent the
     * node currently is.
     * For the root node, depth is 0 and index is 0, and root is an
     * empty action
     */
    template <typename F>
    void TraverseFullTree(F traverseFunction) const {
        struct TraverseInfo {
            SharedRef<Node> n;
            size_t depth;
            size_t index;
        };

        // Create traversal stack
        // I just don't like using recursion when I can just not
        std::vector<TraverseInfo> children;

        // Reserve a bit of memory so it hopefully won't allocate
        // as many times.
        children.reserve(root->children.size());

        // Braces, since a struct can only take ( ) arguments in C++20
        children.push_back({root, 0, 0});

        while (!children.empty()) {
            TraverseInfo info = children.back();
            children.pop_back();

            traverseFunction(info.n, info.depth, info.index);

            for (size_t i = info.n->children.size(); i > 0; i--) {
                children.push_back(
                    {info.n->children[i - 1], info.depth + 1, i - 1});
            }
        }
    }

    /*
     * Traverses only the portion of the tree that is
     * currently active
     * Starts at the root node, and ends at the current node
     * The template is a function template, it takes a shared reference
     * to the node that is being traversed over and an index of how
     * far down the tree it is.
     * The root node is at index 0, and is an empty action
     */
    template <typename F>
    void TraverseCurrentTree(F traverseFunction) {
        SharedRef<Node> head = root;
        size_t i = 0;

        while (true) {
            traverseFunction(head, i);
            i++;

            if (head->nextAction == head->children.size()) {
                break;
            }

            head = head->children[head->nextAction];
        }
    }

    /*
     * Traverses only the portion of the tree that is
     * currently active
     * Starts at the current node, and ends at the root node
     * The template is a function template, it takes a node pointer
     * to the node that is being traversed over and an index of how
     * far up the tree it is.
     * The current node is at index 0
     */
    template <typename F>
    void TraverseCurrentTreeBackward(F traverseFunction) {
        SharedRef<Node> tail = current;

        if (!tail) {
            return;
        }

        size_t i = 0;

        while (tail) {
            traverseFunction(tail, i);
            i++;
            tail = tail->parentRef.Lock();
        }
    }

    friend class FileParser;

private:
    SharedRef<Node> root;
    SharedRef<Node> current;

    uint64_t nextItemId;
    ChangeObserver changeObserver;
    bool collaborationIds = false;
};
