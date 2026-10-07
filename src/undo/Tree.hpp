#pragma once

#include "./Action.hpp"

class UndoTree {
  public:
    struct Node {
      public:
        Action action;
        size_t redo_index;
        size_t next_action;
        Node* parent_ref;
        std::vector<Node> children;

        Node() : redo_index(0), next_action(0), parent_ref(nullptr) {}
    };

    UndoTree();
    UndoTree(const UndoTree&) = delete;
    UndoTree(UndoTree&&) = delete;

    UndoTree& operator=(const UndoTree&) = delete;
    UndoTree& operator=(UndoTree&&) = delete;

    /*
     * Adds an action to the tree
     */
    void AddAction(Action a);

    /*
     * Undoes an action, and returns the action that was undone
     */
    const Action& Undo();

    /*
     * Redoes an action, and returns the action that was redone
     */
    const Action& Redo();

  private:
    Node root;
    Node* current;

    uint64_t next_item_id;
};
