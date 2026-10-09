#pragma once

#include "./Action.hpp"

class UndoTree {
  public:
    struct Node {
      public:
        Action action;
        size_t redoIndex;
        size_t nextAction;
        Node* parentRef;
        std::vector<Node*> children;

        Node() : redoIndex(0), nextAction(0), parentRef(nullptr) {}
        Node(Action a, Node* parent)
            : action(std::move(a)), redoIndex(0), nextAction(0),
              parentRef(parent) {}
    };

    UndoTree();
    ~UndoTree();
    UndoTree(const UndoTree&) = delete;
    UndoTree(UndoTree&&) = delete;

    UndoTree& operator=(const UndoTree&) = delete;
    UndoTree& operator=(UndoTree&&) = delete;

    /*
     * Adds an action to the tree
     */
    void AddAction(Action a);

    /*
     * Get's an item ID for creating an action.
     * The intention is that you get an item id
     * for a new item. This is when you create
     * something like a box, ellipse, or stroke.
     * Moves should include the item id of the thing
     * being moved
     */
    size_t GetItemID();

    /*
     * Undoes an action, and returns the action that was undone
     * The reference to the action remains valid until a call to
     * AddAction
     */
    const Action& Undo();

    /*
     * Redoes an action, and returns the action that was redone
     * The reference to the action remains valid until a call to
     * AddAction
     */
    const Action& Redo();

    Node* GetRoot() { return root; }

    /*
     * Goes to a specific node in the tree, putting actions for
     * undoing and redoing in the provided vectors.
     * This function will clear the vectors before inserting.
     * To perform the action, perform the undos first, then
     * the redos
     * The pointers to the actions remain valid until a call to
     * AddAction
     */
    void GotoNode(Node* node, std::vector<const Action*>& undos,
                  std::vector<const Action*>& redos);

    bool CanUndo() const;
    bool CanRedo() const;

  private:
    Node* root;
    Node* current;

    uint64_t nextItemId;
};
